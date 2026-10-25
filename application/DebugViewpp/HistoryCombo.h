// application/DebugViewpp/HistoryCombo.h
#pragma once
#include <algorithm>
#include <cstdlib>
#include <exception>
#include <string>
#include <vector>
#include "CobaltFusion/AtlWinExt.h"
#include "Win32/Registry.h"
#include "Win32/Win32Lib.h"
#include <uxtheme.h>
#include "DarkDialogCore.h"
#include "ThemeManager.h"

namespace fusion {
namespace debugviewpp {

// The open animation of the combo boxes is a setting of the system, shared by every program of the session. It is turned off only while a
// list is open, and only if it was on: when the user has turned it off, it is never touched. It is turned on again when the list closes,
// and if the program ends in any other way (exit, crash, std::terminate). It cannot be when the process is killed.
class ComboAnimation
{
public:
    // true when the animation is off because of us: the list has to do its own
    static bool Disable()
    {
        if (!s_off)
        {
            BOOL on = FALSE;
            if (!::SystemParametersInfoW(SPI_GETCOMBOBOXANIMATION, 0, &on, 0) || !on)
                return false;
            Hook();
            s_off = true;
            ::SystemParametersInfoW(SPI_SETCOMBOBOXANIMATION, 0, reinterpret_cast<PVOID>(FALSE), 0);
        }
        return true;
    }

    static void Restore()
    {
        if (!s_off)
            return;
        s_off = false;
        ::SystemParametersInfoW(SPI_SETCOMBOBOXANIMATION, 0, reinterpret_cast<PVOID>(TRUE), 0);
    }

private:
    static void Hook()
    {
        if (s_hooked)
            return;
        s_hooked = true;
        s_previousFilter = ::SetUnhandledExceptionFilter(OnCrash);
        s_previousTerminate = std::set_terminate(OnTerminate);
        std::atexit(Restore);
    }

    static LONG WINAPI OnCrash(EXCEPTION_POINTERS* exception)
    {
        Restore();
        return s_previousFilter != nullptr ? s_previousFilter(exception) : EXCEPTION_CONTINUE_SEARCH;
    }

    static void OnTerminate()
    {
        Restore();
        if (s_previousTerminate != nullptr)
            s_previousTerminate();
        std::abort();
    }

    inline static bool s_off = false;
    inline static bool s_hooked = false;
    inline static LPTOP_LEVEL_EXCEPTION_FILTER s_previousFilter = nullptr;
    inline static std::terminate_handler s_previousTerminate = nullptr;
};

// What the combo boxes of the quick filter and of the find bar have in common: the history of what was typed, kept in the registry
// (the values "0", "1"... of the key, most recent first), and the list that offers, while the user types, the entries of the history
// that contain the text (case does not matter). The dialog owns the combo (CBS_DROPDOWN) and its timers: after a pause in the typing it
// calls ShowSuggestions, and it calls Remember on Enter, when an entry is chosen and when the combo loses the focus.
class CHistoryCombo
{
public:
    explicit CHistoryCombo(const wchar_t* registryPath) :
        m_registryPath(registryPath)
    {
    }

    ~CHistoryCombo() { ComboAnimation::Restore(); }

    void Attach(HWND combo)
    {
        m_combo = combo;
        COMBOBOXINFO info = {sizeof(info)};
        if (::GetComboBoxInfo(m_combo, &info) && info.hwndList != nullptr)
        {
            ::SetWindowSubclass(info.hwndList, ListProc, kListSubclassId, reinterpret_cast<DWORD_PTR>(this));
            ApplyListTheme(info.hwndList);
        }
        Load();
        Refill();
    }

    // true while the combo changes its own text: the notifications of that are not a change made by the user
    bool IsUpdating() const { return m_updating; }

    // the edit field inside the combo (the one that asks for its colors)
    HWND Edit() const
    {
        COMBOBOXINFO info = {sizeof(info)};
        ::GetComboBoxInfo(m_combo, &info);
        return info.hwndItem;
    }

    struct Keys
    {
        bool enterWithoutChoice = false; // Enter, and no entry is chosen in the list
        bool clickToOpen = false;        // a click in the field of a closed list: the list has to open (RequestOpen, then ApplyPendingList later)
    };

    // Call it for each message of the dialog. Up and Down move in the list: the text they put in the field is not something to look
    // suggestions up for.
    Keys TrackMessage(const MSG& msg)
    {
        Keys keys;
        if (msg.hwnd != m_combo && !::IsChild(m_combo, msg.hwnd))
            return keys;
        const bool upDown = msg.wParam == VK_UP || msg.wParam == VK_DOWN;
        CComboBox combo(m_combo);
        if (msg.message == WM_KEYDOWN && upDown)
            m_arrowNavigation = true;
        else if (msg.message == WM_KEYUP && upDown)
            m_arrowNavigation = false;
        else if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN)
            keys.enterWithoutChoice = !combo.GetDroppedState() || combo.GetCurSel() == CB_ERR;
        else if (msg.message == WM_LBUTTONDOWN && msg.hwnd == Edit())
            keys.clickToOpen = !combo.GetDroppedState() && !m_history.empty();
        return keys;
    }

    void RequestOpen() { m_openRequested = true; }

    // CBN_DROPDOWN / CBN_CLOSEUP. The slide-down animation of the system shows a white strip for a frame in the dark theme, whatever the list
    // paints: it is off while the list is open (the setting is the one of the system) and the list slides down by itself instead, see StartSlide.
    void OnDropDown() { m_slideByUs = ThemeManager::Get().IsDark() && ComboAnimation::Disable(); }
    void OnCloseUp() { ComboAnimation::Restore(); }

    // What has to wait until the combo has finished with its own message (the combo changes the text of its field when its list closes,
    // and it takes the click in the field first): the list opens if it was requested, otherwise it is filled again with the whole history.
    void ApplyPendingList()
    {
        CComboBox combo(m_combo);
        if (combo.GetDroppedState())
            return;
        if (!m_openRequested)
        {
            Refill();
            return;
        }
        m_openRequested = false;
        if (m_history.empty())
            return;
        const std::wstring text = Text();
        const DWORD selection = combo.GetEditSel();
        ::SetCursor(::LoadCursor(nullptr, IDC_ARROW)); // opening the list hides the cursor
        combo.ShowDropDown(TRUE);
        KeepTyped(text, selection);
    }

    bool ArrowNavigation() const { return m_arrowNavigation; }

    void CloseList()
    {
        CComboBox combo(m_combo);
        if (combo.GetDroppedState())
            combo.ShowDropDown(FALSE);
    }

    // the text goes first in the history, which is saved
    void Remember()
    {
        const std::wstring text = Text();
        if (text.empty())
            return;
        std::erase(m_history, text);
        m_history.insert(m_history.begin(), text);
        if (m_history.size() > kMaxHistory)
            m_history.resize(kMaxHistory);
        Save();
        if (!CComboBox(m_combo).GetDroppedState())
            Refill();
    }

    // The list holds the whole history (what the arrow of the combo opens). While the user types it holds only the entries that match,
    // see ShowSuggestions: it is filled again when it closes.
    void Refill()
    {
        CComboBox combo(m_combo);
        const std::wstring text = Text();
        const DWORD selection = combo.GetEditSel();
        m_updating = true; // emptying the list clears the text
        combo.ResetContent();
        for (const auto& entry : m_history)
            combo.AddString(entry.c_str());
        combo.SetWindowText(text.c_str());
        combo.SetEditSel(LOWORD(selection), HIWORD(selection));
        m_updating = false;
        combo.SetMinVisible((std::min)(static_cast<int>(m_history.size()), m_rows));
    }

    // an entry was chosen in the list: its text goes in the field. false when nothing is chosen.
    bool ChooseSuggestion()
    {
        CComboBox combo(m_combo);
        const int index = combo.GetCurSel();
        if (index == CB_ERR)
            return false;
        std::wstring item(static_cast<size_t>(combo.GetLBTextLen(index)), L'\0');
        combo.GetLBText(index, item.data());
        SetText(item);
        return true;
    }

    // The list shows the entries that contain the text and opens if it is not open. Nothing happens when the focus has left the field
    // (another tab, for instance) since the last key.
    void ShowSuggestions()
    {
        CComboBox combo(m_combo);
        const HWND focus = ::GetFocus();
        if (focus != m_combo && !::IsChild(m_combo, focus))
            return;

        const std::wstring text = Text();
        const DWORD selection = combo.GetEditSel();
        const auto lower = [](std::wstring s) {
            std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return static_cast<wchar_t>(::towlower(c)); });
            return s;
        };
        const std::wstring needle = lower(text);

        m_updating = true; // emptying the list clears the text: putting it back is not a change made by the user
        combo.ResetContent();
        int count = 0;
        bool onlyTheText = true;
        if (!needle.empty())
        {
            for (const auto& entry : m_history)
            {
                if (lower(entry).find(needle) == std::wstring::npos)
                    continue;
                combo.AddString(entry.c_str());
                ++count;
                onlyTheText = onlyTheText && entry == text;
            }
        }
        combo.SetWindowText(text.c_str());
        combo.SetEditSel(LOWORD(selection), HIWORD(selection));
        m_updating = false;

        if (count == 0 || onlyTheText)
        {
            CloseList();
            return;
        }
        combo.SetMinVisible((std::min)(count, m_rows));
        if (!combo.GetDroppedState())
        {
            ::SetCursor(::LoadCursor(nullptr, IDC_ARROW)); // opening the list hides the cursor
            combo.ShowDropDown(TRUE);
            KeepTyped(text, selection);
        }
    }

private:
    static constexpr size_t kMaxHistory = 30;
    static constexpr int kMaxRows = 30;
    static constexpr UINT_PTR kListSubclassId = 0x48435342; // 'HCSB'
    static constexpr UINT_PTR kSlideTimerId = 1;
    static constexpr UINT kSlideFrameMs = 10;
    static constexpr int kSlideMs = 180;

    // The list of the combo is a window of its own, that the combo draws with the colors of the system: the scrollbar of the list was white,
    // and the first frames of the slide-down animation (the window is drawn into a bitmap first) showed it. The window gets the dark
    // theme when it is shown and the background of the list is erased in the colors of the theme.
    static void ApplyListTheme(HWND list)
    {
        ::SetWindowTheme(list, ThemeManager::Get().IsDark() ? L"DarkMode_Explorer" : nullptr, nullptr);
    }

    // The bottom edge of the list is a grip: it is dragged to change the number of rows shown (the width does not change).
    bool IsGrip(HWND list, int y) const
    {
        RECT rc;
        ::GetClientRect(list, &rc);
        const int grip = ::MulDiv(5, static_cast<int>(Win32::GetDpiForWindow(list)), 96);
        return y >= rc.bottom - grip && y <= rc.bottom + grip;
    }

    // When the list grows (the combo makes it one row taller for each entry added), the new rows are shown white until the next paint, which
    // comes a few frames later: they are filled in the colors of the theme at once.
    void PaintExposedRows(HWND list)
    {
        RECT rc;
        ::GetClientRect(list, &rc);
        const int oldBottom = m_listBottom;
        m_listBottom = rc.bottom;
        if (rc.bottom <= oldBottom || !::IsWindowVisible(list))
            return;
        HDC dc = ::GetDC(list);
        const RECT strip = {0, oldBottom, rc.right, rc.bottom};
        FillDark(list, dc, strip);
        ::ReleaseDC(list, dc);
    }

    // the background of the list in the colors of the theme (the same brush the list asks its parent for); false when the theme is light
    static bool FillDark(HWND list, HDC dc, const RECT& rc)
    {
        if (!ThemeManager::Get().IsDark())
            return false;
        bool handled = false;
        const LRESULT brush = DarkDialogCore::HandleCtlColor(WM_CTLCOLORLISTBOX, dc, list, COLOR_WINDOW, handled);
        if (handled)
            ::FillRect(dc, &rc, reinterpret_cast<HBRUSH>(brush));
        return handled;
    }

    // The slide-down of the list, done here: the list is a layered window that shows nothing until the first frame, and each frame is a
    // bitmap built with the list as WM_PRINT draws it (the system does the same, but it shows the part of the window it reveals before it
    // has drawn there, which is a white strip for a frame in the dark theme).
    static void PrepareSlide(HWND list)
    {
        ::SetWindowLongPtrW(list, GWL_EXSTYLE, ::GetWindowLongPtrW(list, GWL_EXSTYLE) | WS_EX_LAYERED);
    }

    struct SlideBitmap
    {
        HDC dc = nullptr;
        HBITMAP bitmap = nullptr;
        HGDIOBJ old = nullptr;
        uint32_t* bits = nullptr;

        void Create(HDC like, int w, int h)
        {
            BITMAPINFO info = {{sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB}};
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

    void StartSlide(HWND list)
    {
        RECT rc;
        ::GetWindowRect(list, &rc);
        m_slideW = rc.right - rc.left;
        m_slideH = rc.bottom - rc.top;
        HDC screen = ::GetDC(nullptr);
        m_slideSource.Create(screen, m_slideW, m_slideH);
        m_slideFrame.Create(screen, m_slideW, m_slideH);
        ::ReleaseDC(nullptr, screen);
        const UINT printFlags = PRF_NONCLIENT | PRF_CLIENT | PRF_ERASEBKGND | PRF_CHILDREN;
        ::SendMessageW(list, WM_PRINT, reinterpret_cast<WPARAM>(m_slideSource.dc), printFlags);
        for (int i = 0; i < m_slideW * m_slideH; ++i)
            m_slideSource.bits[i] |= 0xFF000000; // GDI leaves the alpha at 0: the list is opaque
        m_slideStart = ::GetTickCount64();
        ::SetTimer(list, kSlideTimerId, kSlideFrameMs, nullptr);
        StepSlide(list);
    }

    // the revealed part grows from the top, with the bottom of the list at its lower edge: the text goes down while the list opens
    void StepSlide(HWND list)
    {
        const double t = static_cast<double>(::GetTickCount64() - m_slideStart) / kSlideMs;
        if (t >= 1.0)
        {
            EndSlide(list);
            return;
        }
        const int revealed = (std::max)(1, static_cast<int>(m_slideH * (1.0 - (1.0 - t) * (1.0 - t))));
        std::fill_n(m_slideFrame.bits, m_slideW * m_slideH, 0u);
        std::copy_n(m_slideSource.bits + static_cast<size_t>(m_slideH - revealed) * m_slideW, static_cast<size_t>(revealed) * m_slideW, m_slideFrame.bits);
        SIZE size = {m_slideW, m_slideH};
        POINT origin = {0, 0};
        BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        ::UpdateLayeredWindow(list, nullptr, nullptr, &size, m_slideFrame.dc, &origin, 0, &blend, ULW_ALPHA);
    }

    void EndSlide(HWND list)
    {
        ::KillTimer(list, kSlideTimerId);
        if (m_slideSource.dc == nullptr && (::GetWindowLongPtrW(list, GWL_EXSTYLE) & WS_EX_LAYERED) == 0)
            return;
        m_slideSource.Destroy();
        m_slideFrame.Destroy();
        ::SetWindowLongPtrW(list, GWL_EXSTYLE, ::GetWindowLongPtrW(list, GWL_EXSTYLE) & ~WS_EX_LAYERED);
        ::RedrawWindow(list, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME | RDW_UPDATENOW);
    }

    void StartDrag(HWND list, int clientY)
    {
        m_dragging = true; // the combo holds the mouse capture for the list: SetCapture here would close the list
        const int itemHeight = (std::max)(1, static_cast<int>(::SendMessageW(list, LB_GETITEMHEIGHT, 0, 0)));
        const int maxRows = (std::max)(1, (std::min)(static_cast<int>(CComboBox(m_combo).GetCount()), kMaxRows));
        RECT client;
        ::GetClientRect(list, &client);
        POINT origin = {0, 0};
        ::ClientToScreen(list, &origin);
        // the pointer cannot go lower than the grip of the full-size list (it keeps its offset from the bottom edge)
        RECT clip = {::GetSystemMetrics(SM_XVIRTUALSCREEN), ::GetSystemMetrics(SM_YVIRTUALSCREEN), 0, origin.y + maxRows * itemHeight + (clientY - client.bottom) + 1};
        clip.right = clip.left + ::GetSystemMetrics(SM_CXVIRTUALSCREEN);
        ::ClipCursor(&clip);
    }

    void StopDrag(HWND list)
    {
        if (!m_dragging)
            return;
        m_dragging = false;
        ::ClipCursor(nullptr);
        Save(); // the number of rows is kept
        POINT cursor;
        ::GetCursorPos(&cursor);
        ::ScreenToClient(list, &cursor);
        if (!IsGrip(list, cursor.y))
            ::SetCursor(::LoadCursor(nullptr, IDC_ARROW)); // the resize cursor does not outlive the drag
    }

    void ResizeList(HWND list, int clientY)
    {
        CComboBox combo(m_combo);
        const int itemHeight = (std::max)(1, static_cast<int>(::SendMessageW(list, LB_GETITEMHEIGHT, 0, 0)));
        const int rows = (std::max)(1, (std::min)({(clientY + itemHeight / 2) / itemHeight, combo.GetCount(), kMaxRows}));
        RECT window, client;
        ::GetWindowRect(list, &window);
        ::GetClientRect(list, &client);
        const int frame = (window.bottom - window.top) - client.bottom; // the borders
        combo.SetMinVisible(rows); // the combo does not let the list get smaller than that
        ::SetWindowPos(list, nullptr, 0, 0, window.right - window.left, rows * itemHeight + frame, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        m_rows = rows;
    }

    static LRESULT CALLBACK ListProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR data)
    {
        auto* self = reinterpret_cast<CHistoryCombo*>(data);
        const int y = static_cast<short>(HIWORD(lParam));
        switch (msg)
        {
        case WM_ERASEBKGND:
        {
            RECT rc;
            ::GetClientRect(hwnd, &rc);
            if (FillDark(hwnd, reinterpret_cast<HDC>(wParam), rc))
                return 1;
            break;
        }
        case WM_WINDOWPOSCHANGING:
            if (reinterpret_cast<const WINDOWPOS*>(lParam)->flags & SWP_SHOWWINDOW)
            {
                // the shadow of the list is a window of its own, made when the list shows, the size of the whole list: in the dark theme it is
                // a dark line under the place where the list is going to be, seen before the list gets there
                const ULONG_PTR style = ::GetClassLongPtrW(hwnd, GCL_STYLE);
                ::SetClassLongPtrW(hwnd, GCL_STYLE, ThemeManager::Get().IsDark() ? (style & ~static_cast<ULONG_PTR>(CS_DROPSHADOW)) : (style | CS_DROPSHADOW));
                if (self->m_slideByUs)
                    PrepareSlide(hwnd); // before the list shows: nothing of it is seen until the first frame
            }
            break;
        case WM_WINDOWPOSCHANGED:
        {
            // the combo shows and hides its list with SetWindowPos: no WM_SHOWWINDOW comes
            const auto flags = reinterpret_cast<const WINDOWPOS*>(lParam)->flags;
            if (flags & SWP_SHOWWINDOW)
                ApplyListTheme(hwnd);
            else if (flags & SWP_HIDEWINDOW)
            {
                self->StopDrag(hwnd); // the list closes during the drag (Escape, focus lost): free the pointer
                self->EndSlide(hwnd);
            }
            const LRESULT result = ::DefSubclassProc(hwnd, msg, wParam, lParam);
            self->PaintExposedRows(hwnd);
            if ((flags & SWP_SHOWWINDOW) && (::GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_LAYERED))
                self->StartSlide(hwnd);
            return result;
        }
        case WM_TIMER:
            if (wParam == kSlideTimerId)
            {
                self->StepSlide(hwnd);
                return 0;
            }
            break;
        case WM_SETCURSOR:
        {
            POINT cursor;
            ::GetCursorPos(&cursor);
            ::ScreenToClient(hwnd, &cursor);
            if (self->m_dragging || self->IsGrip(hwnd, cursor.y))
            {
                ::SetCursor(::LoadCursor(nullptr, IDC_SIZENS));
                return TRUE;
            }
            break;
        }
        case WM_LBUTTONDOWN:
            if (self->IsGrip(hwnd, y))
            {
                self->StartDrag(hwnd, y);
                return 0;
            }
            break;
        case WM_MOUSEMOVE:
            // the combo holds the capture, so WM_SETCURSOR goes to it and not to the list: set the cursor here
            ::SetCursor(::LoadCursor(nullptr, (self->m_dragging || self->IsGrip(hwnd, y)) ? IDC_SIZENS : IDC_ARROW));
            if (self->m_dragging)
            {
                self->ResizeList(hwnd, y);
                return 0;
            }
            break;
        case WM_LBUTTONUP:
            if (self->m_dragging)
            {
                self->StopDrag(hwnd);
                return 0;
            }
            break;
        case WM_NCDESTROY: ::RemoveWindowSubclass(hwnd, ListProc, id); break;
        default: break;
        }
        return ::DefSubclassProc(hwnd, msg, wParam, lParam);
    }

    // opening the list selects the first entry that starts like the text and completes the field with it: keep what was typed
    void KeepTyped(const std::wstring& text, DWORD selection)
    {
        CComboBox combo(m_combo);
        m_updating = true;
        combo.SetCurSel(-1);
        combo.SetWindowText(text.c_str());
        combo.SetEditSel(LOWORD(selection), HIWORD(selection));
        m_updating = false;
    }

    std::wstring Text() const
    {
        const int length = ::GetWindowTextLengthW(m_combo);
        std::wstring text(static_cast<size_t>(length), L'\0');
        ::GetWindowTextW(m_combo, text.data(), length + 1);
        return text;
    }

    void SetText(const std::wstring& text)
    {
        m_updating = true;
        ::SetWindowTextW(m_combo, text.c_str());
        m_updating = false;
    }

    void Load()
    {
        CRegKey reg;
        if (reg.Open(HKEY_CURRENT_USER, m_registryPath, KEY_READ) != ERROR_SUCCESS)
            return;
        for (size_t i = 0; i < kMaxHistory; ++i)
        {
            const std::wstring entry = Win32::RegGetStringValue(reg, std::to_wstring(i).c_str(), L"");
            if (!entry.empty())
                m_history.push_back(entry);
        }
        m_rows = (std::max)(1, (std::min)(kMaxRows, static_cast<int>(Win32::RegGetDWORDValue(reg, L"Rows", static_cast<DWORD>(m_rows)))));
    }

    void Save() const
    {
        CRegKey reg;
        if (reg.Create(HKEY_CURRENT_USER, m_registryPath) != ERROR_SUCCESS)
            return;
        for (size_t i = 0; i < kMaxHistory; ++i)
        {
            const std::wstring name = std::to_wstring(i);
            if (i < m_history.size())
                reg.SetStringValue(name.c_str(), m_history[i].c_str());
            else
                reg.DeleteValue(name.c_str());
        }
        reg.SetDWORDValue(L"Rows", static_cast<DWORD>(m_rows));
    }

    const wchar_t* m_registryPath;
    HWND m_combo = nullptr;
    bool m_updating = false;
    bool m_arrowNavigation = false;
    bool m_openRequested = false;
    bool m_dragging = false; // the grip of the list is dragged
    bool m_slideByUs = false; // the open animation of the system was turned off for this list (dark theme): the list slides down by itself
    SlideBitmap m_slideSource; // the list as it is drawn
    SlideBitmap m_slideFrame;  // what the layered window shows
    int m_slideW = 0;
    int m_slideH = 0;
    ULONGLONG m_slideStart = 0;
    int m_listBottom = 0;    // the height of the client area of the list the last time it was sized (see PaintExposedRows)
    int m_rows = 10;         // the most rows the list shows (the user changes it with the grip)
    std::vector<std::wstring> m_history; // most recent first
};

} // namespace debugviewpp
} // namespace fusion
