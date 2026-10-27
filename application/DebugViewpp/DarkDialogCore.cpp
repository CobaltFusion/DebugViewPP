#include "DarkDialogCore.h"
#include <iterator>
#include <uxtheme.h>
#include "DarkDialogClassify.h"
#include "ThemeManager.h"
#include "ThemedComboList.h"
#include "DebugViewppLib/ButtonColors.h"
#include "DebugViewppLib/Colors.h"

namespace fusion {
namespace debugviewpp {
namespace DarkDialogCore {

namespace {

struct ThemeBrush
{
    HBRUSH brush = nullptr;
    COLORREF color = 0;

    HBRUSH Get(COLORREF wanted)
    {
        if (brush == nullptr || color != wanted)
        {
            Reset();
            brush = ::CreateSolidBrush(wanted);
            color = wanted;
        }
        return brush;
    }

    void Reset()
    {
        if (brush != nullptr)
        {
            ::DeleteObject(brush);
            brush = nullptr;
        }
    }
};

ThemeBrush s_chrome;
ThemeBrush s_content;

bool IsDark()
{
    return ThemeManager::Get().IsDark();
}

ControlKind KindOf(HWND hwnd)
{
    wchar_t className[64] = {};
    ::GetClassNameW(hwnd, className, static_cast<int>(std::size(className)));
    return ClassifyControl(className, static_cast<DWORD>(::GetWindowLongPtrW(hwnd, GWL_STYLE)));
}

void FillRectColor(HDC dc, const RECT& rc, COLORREF color)
{
    const COLORREF old = ::SetBkColor(dc, color);
    ::ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &rc, nullptr, 0, nullptr);
    ::SetBkColor(dc, old);
}

void FrameRectColor(HDC dc, const RECT& rc, COLORREF color)
{
    HBRUSH brush = ::CreateSolidBrush(color);
    ::FrameRect(dc, &rc, brush);
    ::DeleteObject(brush);
}

constexpr UINT_PTR kTabSubclassId = 0x44545442; // 'DTTB'
constexpr UINT_PTR kGripSubclassId = 0x44544750; // 'DTGP'

// SysTabControl32 has no dark theme: in the dark theme its tabs and its frame are painted here (the page of the tab paints its own area).
void PaintTab(HWND tab, HDC dc)
{
    RECT client;
    ::GetClientRect(tab, &client);
    FillRectColor(dc, client, Colors::ChromeBackground());

    RECT page = client;
    TabCtrl_AdjustRect(tab, FALSE, &page);
    ::InflateRect(&page, 2, 2);
    FrameRectColor(dc, page, Colors::Separator());

    HFONT font = reinterpret_cast<HFONT>(::SendMessageW(tab, WM_GETFONT, 0, 0));
    HGDIOBJ oldFont = font != nullptr ? ::SelectObject(dc, font) : nullptr;
    ::SetBkMode(dc, TRANSPARENT);
    ::SetTextColor(dc, Colors::Text());
    const int selected = TabCtrl_GetCurSel(tab);
    const int count = TabCtrl_GetItemCount(tab);
    for (int i = 0; i < count; ++i)
    {
        RECT rc;
        if (!TabCtrl_GetItemRect(tab, i, &rc))
            continue;
        wchar_t text[128] = {};
        TCITEMW item = {};
        item.mask = TCIF_TEXT;
        item.pszText = text;
        item.cchTextMax = static_cast<int>(std::size(text)) - 1;
        ::SendMessageW(tab, TCM_GETITEMW, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(&item));
        FillRectColor(dc, rc, i == selected ? Colors::ButtonFace() : Colors::ChromeBackground());
        FrameRectColor(dc, rc, Colors::Separator());
        ::DrawTextW(dc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    if (oldFont != nullptr)
        ::SelectObject(dc, oldFont);
}

LRESULT CALLBACK TabSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR)
{
    switch (msg)
    {
    case WM_ERASEBKGND:
        if (IsDark())
            return 1; // painted in WM_PAINT
        break;
    case WM_PAINT:
        if (IsDark())
        {
            PAINTSTRUCT ps;
            HDC dc = ::BeginPaint(hwnd, &ps);
            PaintTab(hwnd, dc);
            ::EndPaint(hwnd, &ps);
            return 0;
        }
        break;
    case WM_NCDESTROY: ::RemoveWindowSubclass(hwnd, TabSubclassProc, id); break;
    default: break;
    }
    return ::DefSubclassProc(hwnd, msg, wParam, lParam);
}

// the size grip that CDialogResize adds at the bottom right of a resizable dialog paints itself with the light theme
LRESULT CALLBACK GripSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR)
{
    switch (msg)
    {
    case WM_ERASEBKGND:
        if (IsDark())
            return 1; // painted in WM_PAINT
        break;
    case WM_PAINT:
        if (IsDark())
        {
            PAINTSTRUCT ps;
            HDC dc = ::BeginPaint(hwnd, &ps);
            RECT rc;
            ::GetClientRect(hwnd, &rc);
            ::FillRect(dc, &rc, ChromeBrush());
            // three diagonal rows of 2x2 dots, as the system grip
            HBRUSH dot = ::CreateSolidBrush(RGB(120, 120, 120));
            for (int row = 0; row < 3; ++row)
            {
                for (int col = 0; col <= row; ++col)
                {
                    RECT d = {rc.right - 3 - 4 * col - 2, rc.bottom - 3 - 4 * (row - col) - 2, 0, 0};
                    d.right = d.left + 2;
                    d.bottom = d.top + 2;
                    ::FillRect(dc, &d, dot);
                }
            }
            ::DeleteObject(dot);
            ::EndPaint(hwnd, &ps);
            return 0;
        }
        break;
    case WM_NCDESTROY: ::RemoveWindowSubclass(hwnd, GripSubclassProc, id); break;
    default: break;
    }
    return ::DefSubclassProc(hwnd, msg, wParam, lParam);
}

} // namespace

bool IsPushButton(HWND hwnd)
{
    return KindOf(hwnd) == ControlKind::PushButton;
}

void ApplyTree(HWND dlg)
{
    auto& compat = ThemeManager::Get().Compat();
    const ThemeKind kind = ThemeManager::Get().Kind();
    for (HWND child = ::GetWindow(dlg, GW_CHILD); child != nullptr; child = ::GetWindow(child, GW_HWNDNEXT))
    {
        const auto style = static_cast<DWORD>(::GetWindowLongPtrW(child, GWL_STYLE));
        switch (KindOf(child))
        {
        case ControlKind::Edit:
            compat.ApplyToControl(child, NativeControlRole::Edit, kind);
            if ((style & WS_BORDER) != 0 && (style & ES_MULTILINE) == 0)
            {
                // the sunken client edge of a small bordered edit is drawn white (seen in FindDlg, FilterBar and FilterDlg): the dark theme keeps only the thin border
                ::SetWindowTheme(child, kind == ThemeKind::Dark ? L"DarkMode_CFD" : nullptr, nullptr);
            }
            // EDITTEXT of a dialog template has no WS_BORDER but a client edge: drawn white (the name of FilterDlg). shortcut: not restored when going back to the light theme
            if (kind == ThemeKind::Dark && (::GetWindowLongPtrW(child, GWL_EXSTYLE) & WS_EX_CLIENTEDGE) != 0)
            {
                ::SetWindowLongPtrW(child, GWL_EXSTYLE, ::GetWindowLongPtrW(child, GWL_EXSTYLE) & ~static_cast<LONG_PTR>(WS_EX_CLIENTEDGE));
                ::SetWindowLongPtrW(child, GWL_STYLE, static_cast<LONG_PTR>(style | WS_BORDER));
                ::SetWindowPos(child, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
            }
            break;
        case ControlKind::PushButton:
        case ControlKind::CheckOrRadio:
        case ControlKind::GroupBox: compat.ApplyToControl(child, NativeControlRole::Button, kind); break;
        case ControlKind::ListView: compat.ApplyToControl(child, NativeControlRole::ListView, kind); break;
        case ControlKind::Tab:
            ::SetWindowSubclass(child, TabSubclassProc, kTabSubclassId, 0);
            ::InvalidateRect(child, nullptr, TRUE);
            break;
        case ControlKind::ComboBox:
            if (kind == ThemeKind::Dark)
                ::SetWindowTheme(child, L"DarkMode_CFD", L"Combobox");
            else
                ::SetWindowTheme(child, nullptr, nullptr);
            // the history combos (CBS_DROPDOWN) take their list over themselves, with a grip
            if ((style & 3) == CBS_DROPDOWNLIST)
                ThemedComboList::Adopt(child);
            break;
        case ControlKind::IpAddress:
            // the four fields are edit controls inside the control
            for (HWND field = ::GetWindow(child, GW_CHILD); field != nullptr; field = ::GetWindow(field, GW_HWNDNEXT))
                compat.ApplyToControl(field, NativeControlRole::Edit, kind);
            break;
        case ControlKind::Other:
        {
            // list boxes: dark scroll bars (the colors of the items come from WM_CTLCOLORLISTBOX)
            wchar_t className[16] = {};
            ::GetClassNameW(child, className, static_cast<int>(std::size(className)));
            if (_wcsicmp(className, L"ListBox") == 0)
                ::SetWindowTheme(child, kind == ThemeKind::Dark ? L"DarkMode_Explorer" : nullptr, nullptr);
            else if (_wcsicmp(className, L"ScrollBar") == 0 && (style & SBS_SIZEGRIP) != 0)
            {
                ::SetWindowSubclass(child, GripSubclassProc, kGripSubclassId, 0);
                ::InvalidateRect(child, nullptr, TRUE);
            }
            break;
        }
        }
    }
}

bool EraseBackground(HWND hwnd, HDC dc, int lightSysColorIndex)
{
    RECT rc;
    ::GetClientRect(hwnd, &rc);
    if (IsDark())
    {
        ::FillRect(dc, &rc, ChromeBrush());
        return true;
    }
    if (lightSysColorIndex == COLOR_BTNFACE)
    {
        return false; // the system background of a dialog
    }
    ::FillRect(dc, &rc, ::GetSysColorBrush(lightSysColorIndex));
    return true;
}

LRESULT HandleCtlColor(UINT msg, HDC dc, HWND ctrl, int lightSysColorIndex, bool& handled)
{
    handled = true;
    // a check box sends WM_CTLCOLORSTATIC or WM_CTLCOLORBTN, a disabled one has the gray text in both themes
    const bool disabled = (msg == WM_CTLCOLORSTATIC || msg == WM_CTLCOLORBTN) && !::IsWindowEnabled(ctrl);
    if (IsDark())
    {
        ::SetTextColor(dc, disabled ? Colors::TextDisabled() : Colors::Text());
        ::SetBkColor(dc, Colors::ChromeBackground());
        return reinterpret_cast<LRESULT>(ChromeBrush());
    }
    if (lightSysColorIndex != COLOR_BTNFACE && msg != WM_CTLCOLOREDIT && msg != WM_CTLCOLORLISTBOX)
    {
        // a dialog with a light background of its own: its statics and buttons must have the same
        if (msg == WM_CTLCOLORSTATIC || msg == WM_CTLCOLORBTN)
        {
            ::SetTextColor(dc, ::GetSysColor(disabled ? COLOR_GRAYTEXT : COLOR_WINDOWTEXT));
        }
        ::SetBkColor(dc, ::GetSysColor(lightSysColorIndex));
        return reinterpret_cast<LRESULT>(::GetSysColorBrush(lightSysColorIndex));
    }
    handled = false;
    return 0;
}

LRESULT PaintPushButton(NMCUSTOMDRAW& draw, bool isDefault)
{
    if (!IsDark() || draw.dwDrawStage != CDDS_PREPAINT)
    {
        return CDRF_DODEFAULT;
    }

    ButtonState state = ButtonState::Normal;
    if ((draw.uItemState & CDIS_DISABLED) != 0)
        state = ButtonState::Disabled;
    else if ((draw.uItemState & CDIS_SELECTED) != 0)
        state = ButtonState::Pressed;
    else if ((draw.uItemState & CDIS_HOT) != 0)
        state = ButtonState::Hot;
    const ButtonColors colors = GetButtonColors(Colors::Current(), state, isDefault);

    // complete painting: DarkMode_Explorer alone draws the border of a push button almost white
    RECT rc = draw.rc;
    FillRectColor(draw.hdc, rc, colors.face);
    FrameRectColor(draw.hdc, rc, colors.border);
    if (isDefault)
    {
        ::InflateRect(&rc, -1, -1);
        FrameRectColor(draw.hdc, rc, colors.border);
        ::InflateRect(&rc, 1, 1);
    }

    wchar_t text[128] = {};
    ::GetWindowTextW(draw.hdr.hwndFrom, text, static_cast<int>(std::size(text)));
    ::SetBkMode(draw.hdc, TRANSPARENT);
    ::SetTextColor(draw.hdc, colors.text);
    ::DrawTextW(draw.hdc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    if ((draw.uItemState & CDIS_FOCUS) != 0)
    {
        RECT focus = draw.rc;
        ::InflateRect(&focus, -3, -3);
        ::DrawFocusRect(draw.hdc, &focus);
    }
    return CDRF_SKIPDEFAULT;
}

void SetTitleBar(HWND hwnd)
{
    ThemeManager::Get().Compat().SetTitleBarDark(hwnd, IsDark());
}

HBRUSH ChromeBrush()
{
    return s_chrome.Get(Colors::ChromeBackground());
}

HBRUSH ContentBrush()
{
    return s_content.Get(Colors::WindowBackground());
}

void RefreshResources()
{
    s_chrome.Reset();
    s_content.Reset();
}

} // namespace DarkDialogCore
} // namespace debugviewpp
} // namespace fusion
