// application/DebugViewpp/DarkDialog.h
#pragma once
#include "atleverything.h"
#include "ThemeManager.h"
#include "DarkDialogCore.h"

namespace fusion {
namespace debugviewpp {

// Mixin of the dialogs of the application: dark title bar, background, controls, push buttons, and it follows a theme
// change while the dialog is open. Derive from it instead of CDialogImpl<T> and put
//     CHAIN_MSG_MAP(CDarkDialogImpl<T>)
// as the FIRST entry of the message map of the dialog (its WM_INITDIALOG runs before the one of the dialog).
// A dialog with another light background than COLOR_BTNFACE calls SetLightBackground; OnThemeApplied() is called after
// each application of the theme, for the controls that need more than the common handling.
template <class T, class TBase = CDialogImpl<T>>
class CDarkDialogImpl : public TBase
{
public:
    // the arguments go to the base class (the common dialogs of WTL, TBase = CFontDialogImpl<T>... take some)
    template <class... Args>
    explicit CDarkDialogImpl(Args&&... args) :
        TBase(std::forward<Args>(args)...)
    {
    }

    BEGIN_MSG_MAP(CDarkDialogImpl)
        MESSAGE_HANDLER(WM_INITDIALOG, OnDarkInitDialog)
        MESSAGE_HANDLER(WM_ERASEBKGND, OnDarkEraseBkgnd)
        MESSAGE_RANGE_HANDLER(WM_CTLCOLORMSGBOX, WM_CTLCOLORSTATIC, OnDarkCtlColor)
        NOTIFY_CODE_HANDLER(NM_CUSTOMDRAW, OnDarkCustomDraw)
        MESSAGE_HANDLER(WM_DESTROY, OnDarkDestroy)
        MESSAGE_HANDLER(WM_APP_THEME_REFRESH_DIALOG, OnDarkThemeRefresh)
    END_MSG_MAP()

protected:
    virtual void OnThemeApplied() {}

    void SetLightBackground(int sysColorIndex)
    {
        m_lightBackground = sysColorIndex;
    }

private:
    LRESULT OnDarkInitDialog(UINT, WPARAM, LPARAM, BOOL& bHandled)
    {
        bHandled = FALSE; // the dialog itself still handles WM_INITDIALOG
        DarkDialogCore::SetTitleBar(this->m_hWnd);
        DarkDialogCore::ApplyTree(this->m_hWnd);
        ThemeManager::Get().RegisterThemeWindow(this->m_hWnd);
        OnThemeApplied();
        // CDialogResize creates its size grip in the WM_INITDIALOG of the dialog, after this handler: apply the theme again once it is done
        this->PostMessage(WM_APP_THEME_REFRESH_DIALOG);
        return 0;
    }

    LRESULT OnDarkEraseBkgnd(UINT, WPARAM wParam, LPARAM, BOOL& bHandled)
    {
        bHandled = DarkDialogCore::EraseBackground(this->m_hWnd, reinterpret_cast<HDC>(wParam), m_lightBackground) ? TRUE : FALSE;
        return bHandled ? 1 : 0;
    }

    LRESULT OnDarkCtlColor(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled)
    {
        bool handled = false;
        const LRESULT result = DarkDialogCore::HandleCtlColor(uMsg, reinterpret_cast<HDC>(wParam), reinterpret_cast<HWND>(lParam), m_lightBackground, handled);
        bHandled = handled ? TRUE : FALSE;
        return result;
    }

    LRESULT OnDarkCustomDraw(int, LPNMHDR pnmh, BOOL& bHandled)
    {
        if (!DarkDialogCore::IsPushButton(pnmh->hwndFrom))
        {
            bHandled = FALSE; // list views, headers, toolbars... of the dialog
            return CDRF_DODEFAULT;
        }
        const bool isDefault = (::GetWindowLongPtrW(pnmh->hwndFrom, GWL_STYLE) & BS_TYPEMASK) == BS_DEFPUSHBUTTON;
        bHandled = TRUE;
        return DarkDialogCore::PaintPushButton(*reinterpret_cast<NMCUSTOMDRAW*>(pnmh), isDefault);
    }

    LRESULT OnDarkDestroy(UINT, WPARAM, LPARAM, BOOL& bHandled)
    {
        bHandled = FALSE;
        ThemeManager::Get().UnregisterThemeWindow(this->m_hWnd);
        return 0;
    }

    LRESULT OnDarkThemeRefresh(UINT, WPARAM, LPARAM, BOOL& bHandled)
    {
        bHandled = TRUE;
        DarkDialogCore::RefreshResources();
        DarkDialogCore::SetTitleBar(this->m_hWnd);
        DarkDialogCore::ApplyTree(this->m_hWnd);
        OnThemeApplied();
        this->RedrawWindow(nullptr, nullptr, RDW_FRAME | RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
        return 0;
    }

    int m_lightBackground = COLOR_BTNFACE;
};

} // namespace debugviewpp
} // namespace fusion
