// application/DebugViewpp/ThemedComboList.h
#pragma once
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <functional>
#include <commctrl.h>
#include <uxtheme.h>
#include "atleverything.h"
#include "Win32/Win32Lib.h"
#include "ComboAnimation.h"
#include "DarkDialogCore.h"
#include "ThemeManager.h"

namespace fusion {
namespace debugviewpp {

// How the list of every combo box of the application looks and opens, in the light theme and in the dark one.
//
// The list of a combo is a window of its own that the system draws with its own colors: the scroll bar was white, the first frames of the
// open animation showed a white strip, the shadow was seen before the list. This class takes the list over:
//  - the colors of the theme (background, scroll bar, shadow: the dark theme has none), read each time the list shows, so a change of
//    theme is followed by the lists that are already attached;
//  - the slide-down, done here instead of by the system (the system animation is turned off while a list is open, see ComboAnimation);
//  - optionally a grip on the bottom edge of the list that changes the number of rows (EnableGrip).
//
// The combo notifies its parent with CBN_DROPDOWN and CBN_CLOSEUP: the class listens to them on the parent window, so the parent does not
// have to forward anything. Attach it to a combo you own, or use Adopt for one that nobody keeps track of.
class ThemedComboList
{
public:
    // called while the grip is dragged (final = false) and when it is released (final = true)
    using RowsHandler = std::function<void(int rows, bool final)>;

    ThemedComboList() = default;
    ThemedComboList(const ThemedComboList&) = delete;
    ThemedComboList& operator=(const ThemedComboList&) = delete;
    ~ThemedComboList() { Detach(); }

    // The list of a combo that is used as it is: the object lives as long as the list does.
    static void Adopt(HWND combo)
    {
        auto* self = new ThemedComboList;
        self->m_selfOwned = true;
        if (!self->Attach(combo))
            delete self;
    }

    // false when the combo has no list or already has one that is taken over
    bool Attach(HWND combo)
    {
        COMBOBOXINFO info = {sizeof(info)};
        if (!::GetComboBoxInfo(combo, &info) || info.hwndList == nullptr)
            return false;
        DWORD_PTR other = 0;
        if (::GetWindowSubclass(info.hwndList, ListProc, kListSubclassId, &other))
            return false;
        static const bool recovered = (ComboAnimation::RecoverAfterAbnormalExit(), true); // once per run, before any list is opened
        (void)recovered;
        Detach();
        m_combo = combo;
        m_list = info.hwndList;
        m_parent = ::GetParent(combo);
        ::SetWindowSubclass(m_list, ListProc, kListSubclassId, reinterpret_cast<DWORD_PTR>(this));
        ::SetWindowSubclass(m_parent, ParentProc, reinterpret_cast<UINT_PTR>(m_combo), reinterpret_cast<DWORD_PTR>(this));
        ApplyTheme();
        return true;
    }

    void Detach()
    {
        if (m_list == nullptr)
            return;
        if (::IsWindow(m_list))
            ::RemoveWindowSubclass(m_list, ListProc, kListSubclassId);
        EndSlide();
        DestroyShadow();
        ReleaseParent();
        m_list = nullptr;
        ReleaseAnimation();
    }

    // The bottom edge of the list is a grip: it is dragged to change the number of rows shown (the width does not change).
    void EnableGrip(int maxRows, RowsHandler onRows)
    {
        m_maxRows = maxRows;
        m_onRows = std::move(onRows);
    }

private:
    static constexpr UINT_PTR kListSubclassId = 0x54434C42; // 'TCLB'
    static constexpr UINT_PTR kSlideTimerId = 1;
    static constexpr UINT kSlideFrameMs = 10;
    static constexpr int kSlideMs = 180;
    static constexpr int kShadowPx = 6;     // the reach of the shadow, at 96 dpi
    static constexpr int kShadowAlpha = 90; // its opacity at the edge of the list, out of 255

    struct SlideBitmap
    {
        HDC dc = nullptr;
        HBITMAP bitmap = nullptr;
        HGDIOBJ old = nullptr;
        uint32_t* bits = nullptr;
        int w = 0;
        int h = 0;

        void Create(HDC like, int width, int height)
        {
            w = width;
            h = height;
            BITMAPINFO info = {{sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB}};
            dc = ::CreateCompatibleDC(like);
            bitmap = ::CreateDIBSection(like, &info, DIB_RGB_COLORS, reinterpret_cast<void**>(&bits), nullptr, 0);
            old = ::SelectObject(dc, bitmap);
        }

        void Destroy()
        {
            if (dc == nullptr)
                return;
            ::SelectObject(dc, old);
            ::DeleteObject(bitmap);
            ::DeleteDC(dc);
            *this = SlideBitmap();
        }
    };

    // CBN_DROPDOWN. The slide-down animation of the system shows a white strip for a frame in the dark theme, whatever the list paints: it is
    // off while the list is open (the setting is the one of the system, see ComboAnimation) and the list slides down by itself instead.
    void OnDropDown() { m_slideByUs = ComboAnimation::Disable(); }
    void OnCloseUp() { ReleaseAnimation(); }

    // The shadow of the system (CS_DROPSHADOW) is a window the size of the whole list, made when the list shows: while the list slides down it
    // would be seen under the place the list is going to take. While the list slides in the light theme, the shadow is a layered window of
    // ours, as tall as the part of the list that is shown: it grows and moves with the list. The dark theme has no shadow.
    bool OwnShadow() const { return m_slideByUs && !Dark(); }

    // shownRows: the height of the part of the list that is shown (more than the list: all of it)
    void UpdateShadow(int shownRows)
    {
        RECT rc;
        ::GetWindowRect(m_list, &rc);
        const int w = rc.right - rc.left;
        const int h = rc.bottom - rc.top;
        const int shown = (std::max)(0, (std::min)(shownRows, h));
        const int s = ::MulDiv(kShadowPx, static_cast<int>(Win32::GetDpiForWindow(m_list)), 96);
        const int o = s / 3; // the shadow starts a little inside the left and the top edge, as the one of the system does
        if (m_shadow == nullptr)
        {
            m_shadow = ::CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT, L"STATIC", nullptr, WS_POPUP, 0, 0, 0, 0,
                nullptr, nullptr, nullptr, nullptr);
            if (m_shadow == nullptr)
                return;
        }
        if (m_shadowBitmap.w != w + s || m_shadowBitmap.h != h + s)
        {
            m_shadowBitmap.Destroy();
            HDC screen = ::GetDC(nullptr);
            m_shadowBitmap.Create(screen, w + s, h + s);
            ::ReleaseDC(nullptr, screen);
        }
        const int width = w + s;
        std::fill_n(m_shadowBitmap.bits, static_cast<size_t>(width) * (h + s), 0u);
        // premultiplied black, the opacity falls off with the distance from the edges of the list (which hides what is under it)
        for (int y = 0; y < shown + s; ++y)
        {
            const int dy = y < o ? o - y : (y > shown - 1 ? y - (shown - 1) : 0);
            for (int x = 0; x < width; ++x)
            {
                const int dx = x < o ? o - x : (x > w - 1 ? x - (w - 1) : 0);
                const double d = std::sqrt(static_cast<double>(dx * dx + dy * dy));
                if (d >= s)
                    continue;
                const double k = 1.0 - d / s;
                m_shadowBitmap.bits[static_cast<size_t>(y) * width + x] = static_cast<uint32_t>(kShadowAlpha * k * k) << 24;
            }
        }
        SIZE size = {width, shown + s};
        POINT position = {rc.left, rc.top};
        POINT origin = {0, 0};
        BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        ::UpdateLayeredWindow(m_shadow, nullptr, &position, &size, m_shadowBitmap.dc, &origin, 0, &blend, ULW_ALPHA);
        ::SetWindowPos(m_shadow, m_list, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW); // just under the list
    }

    void DestroyShadow()
    {
        if (m_shadow != nullptr)
            ::DestroyWindow(m_shadow);
        m_shadow = nullptr;
        m_shadowBitmap.Destroy();
    }

    void ReleaseAnimation()
    {
        m_slideByUs = false;
        ComboAnimation::Restore();
    }

    void ReleaseParent()
    {
        if (m_parent != nullptr && ::IsWindow(m_parent))
            ::RemoveWindowSubclass(m_parent, ParentProc, reinterpret_cast<UINT_PTR>(m_combo));
        m_parent = nullptr;
    }

    static bool Dark() { return ThemeManager::Get().IsDark(); }

    void ApplyTheme() const { ::SetWindowTheme(m_list, Dark() ? L"DarkMode_Explorer" : nullptr, nullptr); }

    // the background of the list in the colors of the theme (the same brush the list asks its parent for); false when the theme is light
    bool FillDark(HDC dc, const RECT& rc) const
    {
        if (!Dark())
            return false;
        bool handled = false;
        const LRESULT brush = DarkDialogCore::HandleCtlColor(WM_CTLCOLORLISTBOX, dc, m_list, COLOR_WINDOW, handled);
        if (handled)
            ::FillRect(dc, &rc, reinterpret_cast<HBRUSH>(brush));
        return handled;
    }

    bool IsGrip(int y) const
    {
        if (!m_onRows)
            return false;
        RECT rc;
        ::GetClientRect(m_list, &rc);
        const int grip = ::MulDiv(5, static_cast<int>(Win32::GetDpiForWindow(m_list)), 96);
        return y >= rc.bottom - grip && y <= rc.bottom + grip;
    }

    // When the list grows (the combo makes it one row taller for each entry added), the new rows are shown white until the next paint, which
    // comes a few frames later: they are filled in the colors of the theme at once.
    void PaintExposedRows()
    {
        RECT rc;
        ::GetClientRect(m_list, &rc);
        const int oldBottom = m_listBottom;
        m_listBottom = rc.bottom;
        if (rc.bottom <= oldBottom || !::IsWindowVisible(m_list))
            return;
        HDC dc = ::GetDC(m_list);
        const RECT strip = {0, oldBottom, rc.right, rc.bottom};
        FillDark(dc, strip);
        ::ReleaseDC(m_list, dc);
    }

    // The slide-down of the list: the list is a layered window that shows nothing until the first frame, and each frame is a bitmap built
    // with the list as WM_PRINT draws it (the system does the same, but it shows the part of the window it reveals before it has drawn there).
    void PrepareSlide() const
    {
        ::SetWindowLongPtrW(m_list, GWL_EXSTYLE, ::GetWindowLongPtrW(m_list, GWL_EXSTYLE) | WS_EX_LAYERED);
    }

    void StartSlide()
    {
        RECT rc;
        ::GetWindowRect(m_list, &rc);
        m_slideW = rc.right - rc.left;
        m_slideH = rc.bottom - rc.top;
        HDC screen = ::GetDC(nullptr);
        m_slideSource.Create(screen, m_slideW, m_slideH);
        m_slideFrame.Create(screen, m_slideW, m_slideH);
        ::ReleaseDC(nullptr, screen);
        const UINT printFlags = PRF_NONCLIENT | PRF_CLIENT | PRF_ERASEBKGND | PRF_CHILDREN;
        ::SendMessageW(m_list, WM_PRINT, reinterpret_cast<WPARAM>(m_slideSource.dc), printFlags);
        for (int i = 0; i < m_slideW * m_slideH; ++i)
            m_slideSource.bits[i] |= 0xFF000000; // GDI leaves the alpha at 0: the list is opaque
        m_slideStart = ::GetTickCount64();
        ::SetTimer(m_list, kSlideTimerId, kSlideFrameMs, nullptr);
        StepSlide();
    }

    // the revealed part grows from the top, with the bottom of the list at its lower edge: the text goes down while the list opens
    void StepSlide()
    {
        const double t = static_cast<double>(::GetTickCount64() - m_slideStart) / kSlideMs;
        if (t >= 1.0)
        {
            EndSlide();
            m_revealed = INT_MAX;
            if (m_shadow != nullptr)
                UpdateShadow(m_revealed); // the shadow stays while the list is shown
            return;
        }
        const int revealed = (std::max)(1, static_cast<int>(m_slideH * (1.0 - (1.0 - t) * (1.0 - t))));
        m_revealed = revealed;
        std::fill_n(m_slideFrame.bits, m_slideW * m_slideH, 0u);
        std::copy_n(m_slideSource.bits + static_cast<size_t>(m_slideH - revealed) * m_slideW, static_cast<size_t>(revealed) * m_slideW, m_slideFrame.bits);
        SIZE size = {m_slideW, m_slideH};
        POINT origin = {0, 0};
        BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        ::UpdateLayeredWindow(m_list, nullptr, nullptr, &size, m_slideFrame.dc, &origin, 0, &blend, ULW_ALPHA);
        if (OwnShadow())
            UpdateShadow(revealed);
    }

    void EndSlide()
    {
        if (m_list == nullptr || !::IsWindow(m_list))
        {
            m_slideSource.Destroy();
            m_slideFrame.Destroy();
            return;
        }
        ::KillTimer(m_list, kSlideTimerId);
        if (m_slideSource.dc == nullptr && (::GetWindowLongPtrW(m_list, GWL_EXSTYLE) & WS_EX_LAYERED) == 0)
            return;
        m_slideSource.Destroy();
        m_slideFrame.Destroy();
        ::SetWindowLongPtrW(m_list, GWL_EXSTYLE, ::GetWindowLongPtrW(m_list, GWL_EXSTYLE) & ~WS_EX_LAYERED);
        ::RedrawWindow(m_list, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME | RDW_UPDATENOW);
    }

    void StartDrag(int clientY)
    {
        m_dragging = true; // the combo holds the mouse capture for the list: SetCapture here would close the list
        const int itemHeight = (std::max)(1, static_cast<int>(::SendMessageW(m_list, LB_GETITEMHEIGHT, 0, 0)));
        const int maxRows = (std::max)(1, (std::min)(static_cast<int>(CComboBox(m_combo).GetCount()), m_maxRows));
        RECT client;
        ::GetClientRect(m_list, &client);
        POINT origin = {0, 0};
        ::ClientToScreen(m_list, &origin);
        // the pointer cannot go lower than the grip of the full-size list (it keeps its offset from the bottom edge)
        RECT clip = {::GetSystemMetrics(SM_XVIRTUALSCREEN), ::GetSystemMetrics(SM_YVIRTUALSCREEN), 0, origin.y + maxRows * itemHeight + (clientY - client.bottom) + 1};
        clip.right = clip.left + ::GetSystemMetrics(SM_CXVIRTUALSCREEN);
        ::ClipCursor(&clip);
    }

    void StopDrag()
    {
        if (!m_dragging)
            return;
        m_dragging = false;
        ::ClipCursor(nullptr);
        m_onRows(m_dragRows, true);
        POINT cursor;
        ::GetCursorPos(&cursor);
        ::ScreenToClient(m_list, &cursor);
        if (!IsGrip(cursor.y))
            ::SetCursor(::LoadCursor(nullptr, IDC_ARROW)); // the resize cursor does not outlive the drag
    }

    void ResizeList(int clientY)
    {
        CComboBox combo(m_combo);
        const int itemHeight = (std::max)(1, static_cast<int>(::SendMessageW(m_list, LB_GETITEMHEIGHT, 0, 0)));
        const int rows = (std::max)(1, (std::min)({(clientY + itemHeight / 2) / itemHeight, combo.GetCount(), m_maxRows}));
        RECT window, client;
        ::GetWindowRect(m_list, &window);
        ::GetClientRect(m_list, &client);
        const int frame = (window.bottom - window.top) - client.bottom; // the borders
        combo.SetMinVisible(rows); // the combo does not let the list get smaller than that
        ::SetWindowPos(m_list, nullptr, 0, 0, window.right - window.left, rows * itemHeight + frame, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        m_dragRows = rows;
        m_onRows(rows, false);
    }

    void OnListDestroyed()
    {
        ReleaseParent();
        m_list = nullptr;
        EndSlide();
        DestroyShadow();
        ReleaseAnimation();
        if (m_selfOwned)
            delete this;
    }

    static LRESULT CALLBACK ParentProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR data)
    {
        auto* self = reinterpret_cast<ThemedComboList*>(data);
        if (msg == WM_COMMAND && reinterpret_cast<HWND>(lParam) == self->m_combo)
        {
            if (HIWORD(wParam) == CBN_DROPDOWN)
                self->OnDropDown();
            else if (HIWORD(wParam) == CBN_CLOSEUP)
                self->OnCloseUp();
        }
        else if (msg == WM_NCDESTROY)
            ::RemoveWindowSubclass(hwnd, ParentProc, id);
        return ::DefSubclassProc(hwnd, msg, wParam, lParam);
    }

    static LRESULT CALLBACK ListProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR data)
    {
        auto* self = reinterpret_cast<ThemedComboList*>(data);
        const int y = static_cast<short>(HIWORD(lParam));
        switch (msg)
        {
        case WM_ERASEBKGND:
        {
            RECT rc;
            ::GetClientRect(hwnd, &rc);
            if (self->FillDark(reinterpret_cast<HDC>(wParam), rc))
                return 1;
            break;
        }
        case WM_WINDOWPOSCHANGING:
            if (reinterpret_cast<const WINDOWPOS*>(lParam)->flags & SWP_SHOWWINDOW)
            {
                // the shadow of the list is a window of its own, made when the list shows, the size of the whole list: in the dark theme it is
                // a dark line under the place where the list is going to be, seen before the list gets there
                const ULONG_PTR style = ::GetClassLongPtrW(hwnd, GCL_STYLE);
                ::SetClassLongPtrW(hwnd, GCL_STYLE, (Dark() || self->m_slideByUs) ? (style & ~static_cast<ULONG_PTR>(CS_DROPSHADOW)) : (style | CS_DROPSHADOW));
                self->m_revealed = 0;
                if (self->m_slideByUs)
                    self->PrepareSlide(); // before the list shows: nothing of it is seen until the first frame
            }
            break;
        case WM_WINDOWPOSCHANGED:
        {
            // the combo shows and hides its list with SetWindowPos: no WM_SHOWWINDOW comes
            const auto flags = reinterpret_cast<const WINDOWPOS*>(lParam)->flags;
            if (flags & SWP_SHOWWINDOW)
                self->ApplyTheme();
            else if (flags & SWP_HIDEWINDOW)
            {
                self->StopDrag(); // the list closes during the drag (Escape, focus lost): free the pointer
                self->EndSlide();
                self->DestroyShadow();
            }
            const LRESULT result = ::DefSubclassProc(hwnd, msg, wParam, lParam);
            self->PaintExposedRows();
            if (self->m_shadow != nullptr && !(flags & SWP_HIDEWINDOW))
                self->UpdateShadow(self->m_revealed); // the list moved or changed its size
            if ((flags & SWP_SHOWWINDOW) && (::GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_LAYERED))
                self->StartSlide();
            return result;
        }
        case WM_TIMER:
            if (wParam == kSlideTimerId)
            {
                self->StepSlide();
                return 0;
            }
            break;
        case WM_SETCURSOR:
        {
            POINT cursor;
            ::GetCursorPos(&cursor);
            ::ScreenToClient(hwnd, &cursor);
            if (self->m_dragging || self->IsGrip(cursor.y))
            {
                ::SetCursor(::LoadCursor(nullptr, IDC_SIZENS));
                return TRUE;
            }
            break;
        }
        case WM_LBUTTONDOWN:
            if (self->IsGrip(y))
            {
                self->StartDrag(y);
                return 0;
            }
            break;
        case WM_MOUSEMOVE:
            if (self->m_onRows)
            {
                // the combo holds the capture, so WM_SETCURSOR goes to it and not to the list: set the cursor here
                ::SetCursor(::LoadCursor(nullptr, (self->m_dragging || self->IsGrip(y)) ? IDC_SIZENS : IDC_ARROW));
                if (self->m_dragging)
                {
                    self->ResizeList(y);
                    return 0;
                }
            }
            break;
        case WM_LBUTTONUP:
            if (self->m_dragging)
            {
                self->StopDrag();
                return 0;
            }
            break;
        case WM_NCDESTROY:
            ::RemoveWindowSubclass(hwnd, ListProc, id);
            self->OnListDestroyed(); // may delete self: nothing of it is used below
            return ::DefSubclassProc(hwnd, msg, wParam, lParam);
        default: break;
        }
        return ::DefSubclassProc(hwnd, msg, wParam, lParam);
    }

    HWND m_combo = nullptr;
    HWND m_list = nullptr;
    HWND m_parent = nullptr;
    bool m_selfOwned = false;
    bool m_slideByUs = false; // the open animation of the system was turned off for this list: the list slides down by itself
    bool m_dragging = false;  // the grip of the list is dragged
    int m_maxRows = 30;
    int m_dragRows = 0;
    RowsHandler m_onRows; // empty: no grip
    SlideBitmap m_slideSource; // the list as it is drawn
    SlideBitmap m_slideFrame;  // what the layered window shows
    int m_slideW = 0;
    int m_slideH = 0;
    ULONGLONG m_slideStart = 0;
    int m_revealed = 0;        // the height of the part of the list that is shown (INT_MAX: all of it)
    HWND m_shadow = nullptr;   // the shadow of the list, while it slides in the light theme (see OwnShadow)
    SlideBitmap m_shadowBitmap;
    int m_listBottom = 0; // the height of the client area of the list the last time it was sized (see PaintExposedRows)
};

} // namespace debugviewpp
} // namespace fusion
