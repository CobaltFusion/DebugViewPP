// application/DebugViewpp/DarkMessageBox.cpp
#include "DarkMessageBox.h"
#include <commctrl.h>
#include <cwchar>
#include <iterator>
#include "DarkDialogCore.h"
#include "ThemeManager.h"

namespace fusion {
namespace debugviewpp {
namespace DarkMessageBox {

namespace {

constexpr UINT_PTR kSubclassId = 0x444D4258; // 'DMBX'

LRESULT CALLBACK BoxProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR)
{
    switch (msg)
    {
    case WM_ERASEBKGND:
        if (DarkDialogCore::EraseBackground(hwnd, reinterpret_cast<HDC>(wParam), COLOR_BTNFACE))
            return 1;
        break;
    case WM_PAINT:
        // The box paints its two areas (the message and the buttons) itself; the text and the icon are child controls.
        if (ThemeManager::Get().IsDark())
        {
            PAINTSTRUCT ps;
            HDC dc = ::BeginPaint(hwnd, &ps);
            RECT client;
            ::GetClientRect(hwnd, &client);
            ::FillRect(dc, &client, DarkDialogCore::ChromeBrush());
            ::EndPaint(hwnd, &ps);
            return 0;
        }
        break;
    case WM_CTLCOLORMSGBOX:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLORDLG:
    case WM_CTLCOLORSCROLLBAR:
    case WM_CTLCOLORSTATIC:
    {
        bool handled = false;
        const LRESULT result = DarkDialogCore::HandleCtlColor(msg, reinterpret_cast<HDC>(wParam), reinterpret_cast<HWND>(lParam), COLOR_BTNFACE, handled);
        if (handled)
            return result;
        break;
    }
    case WM_NOTIFY:
    {
        auto* header = reinterpret_cast<NMHDR*>(lParam);
        if (header->code == NM_CUSTOMDRAW && DarkDialogCore::IsPushButton(header->hwndFrom))
        {
            const bool isDefault = (::GetWindowLongPtrW(header->hwndFrom, GWL_STYLE) & BS_TYPEMASK) == BS_DEFPUSHBUTTON;
            return DarkDialogCore::PaintPushButton(*reinterpret_cast<NMCUSTOMDRAW*>(lParam), isDefault);
        }
        break;
    }
    case WM_NCDESTROY: ::RemoveWindowSubclass(hwnd, BoxProc, id); break;
    default: break;
    }
    return ::DefSubclassProc(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK CbtProc(int code, WPARAM wParam, LPARAM lParam)
{
    if (code == HCBT_ACTIVATE)
    {
        const auto hwnd = reinterpret_cast<HWND>(wParam);
        wchar_t className[16] = {};
        ::GetClassNameW(hwnd, className, static_cast<int>(std::size(className)));
        DWORD_PTR existing = 0;
        if (wcscmp(className, L"#32770") == 0 && !::GetWindowSubclass(hwnd, BoxProc, kSubclassId, &existing))
        {
            ::SetWindowSubclass(hwnd, BoxProc, kSubclassId, 0);
            DarkDialogCore::SetTitleBar(hwnd);
            DarkDialogCore::ApplyTree(hwnd);
        }
    }
    return ::CallNextHookEx(nullptr, code, wParam, lParam);
}

// The hook is removed when the box returns, whatever happens.
class ScopedCbtHook
{
public:
    ScopedCbtHook() :
        m_hook(::SetWindowsHookExW(WH_CBT, CbtProc, nullptr, ::GetCurrentThreadId()))
    {
    }
    ~ScopedCbtHook()
    {
        if (m_hook != nullptr)
            ::UnhookWindowsHookEx(m_hook);
    }
    ScopedCbtHook(const ScopedCbtHook&) = delete;
    ScopedCbtHook& operator=(const ScopedCbtHook&) = delete;

private:
    HHOOK m_hook;
};

} // namespace

int Show(HWND owner, const wchar_t* text, const wchar_t* caption, UINT flags)
{
    if (!ThemeManager::Get().IsDark())
        return ::MessageBoxW(owner, text, caption, flags);
    ScopedCbtHook hook; // when it could not be installed the box stays light
    return ::MessageBoxW(owner, text, caption, flags);
}

} // namespace DarkMessageBox
} // namespace debugviewpp
} // namespace fusion
