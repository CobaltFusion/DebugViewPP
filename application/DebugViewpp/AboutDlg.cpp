// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#include "Win32/Utilities.h"
#include "CobaltFusion/stringbuilder.h"
#include "resource.h"
#include "version.h"
#include "AboutDlg.h"

#include <array>

namespace fusion {
namespace debugviewpp {

BOOL CAboutDlg::OnInitDialog(CWindow /*wndFocus*/, LPARAM /*lInitParam*/)
{
    CenterWindow(GetParent());
    m_srclink.SubclassWindow(GetDlgItem(IDC_DEBUGVIEW_SRC_URL));
    m_link.SubclassWindow(GetDlgItem(IDC_DEBUGVIEW_URL));
    OnThemeApplied(); // the links were not subclassed yet when the mixin applied the theme
    std::array<int, 4> version = {VERSION};
    SetDlgItemText(IDC_VERSION, WStr(wstringbuilder() << L"DebugView++ V" << version[0] << L"." << version[1] << L"." << version[2] << L"." << version[3]));
    SetDlgItemText(IDC_DATE, _T(__DATE__));
    // The icon of the frame is the application icon in place (icon set, res directory or embedded); the static of the .rc only
    // shows the embedded one. shortcut: not copied, so an icon set changed while this modal box is open leaves it blank.
    if (const auto icon = reinterpret_cast<HICON>(GetParent().SendMessage(WM_GETICON, ICON_BIG, 0)))
    {
        for (CWindow child = GetWindow(GW_CHILD); child.IsWindow(); child = child.GetWindow(GW_HWNDNEXT))
        {
            if ((child.GetStyle() & SS_TYPEMASK) == SS_ICON)
            {
                child.SendMessage(STM_SETICON, reinterpret_cast<WPARAM>(icon), 0);
                break;
            }
        }
    }
    return TRUE;
}

void CAboutDlg::OnThemeApplied()
{
    // the default blue of a hyperlink is unreadable on the dark background
    const bool dark = ThemeManager::Get().IsDark();
    const COLORREF link = dark ? RGB(110, 170, 255) : RGB(0, 0, 255);
    const COLORREF visited = dark ? RGB(190, 150, 230) : RGB(128, 0, 128);
    if (m_srclink.IsWindow()) m_srclink.SetThemeColors(link, visited);
    if (m_link.IsWindow()) m_link.SetThemeColors(link, visited);
}

void CAboutDlg::OnCloseCmd(UINT /*uNotifyCode*/, int nID, CWindow /*wndCtl*/)
{
    EndDialog(nID);
}

} // namespace debugviewpp
} // namespace fusion
