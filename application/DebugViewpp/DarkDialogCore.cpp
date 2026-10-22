#include "DarkDialogCore.h"
#include <iterator>
#include <uxtheme.h>
#include "DarkDialogClassify.h"
#include "ThemeManager.h"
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
                // DarkMode_Explorer draws the border of a small bordered edit almost white (seen in FindDlg and FilterBar)
                const wchar_t* none = kind == ThemeKind::Dark ? L"" : nullptr;
                ::SetWindowTheme(child, none, none);
            }
            break;
        case ControlKind::PushButton:
        case ControlKind::CheckOrRadio:
        case ControlKind::GroupBox: compat.ApplyToControl(child, NativeControlRole::Button, kind); break;
        case ControlKind::ListView: compat.ApplyToControl(child, NativeControlRole::ListView, kind); break;
        // shortcut: combo box, tab and IP address stay as they are until the spike (plan, task 1) says how to theme them
        case ControlKind::ComboBox:
        case ControlKind::Tab:
        case ControlKind::IpAddress:
        case ControlKind::Other: break;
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
