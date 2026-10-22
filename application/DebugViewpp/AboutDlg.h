// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#pragma once

#include "CobaltFusion/AtlWinExt.h"
#include "resource.h"

#include "atleverything.h"
#include "DarkDialog.h"

namespace fusion {
namespace debugviewpp {

// CHyperLink with colors that can follow the theme (its color members are protected)
class CThemedHyperLink : public CHyperLinkImpl<CThemedHyperLink>
{
public:
    DECLARE_WND_CLASS(_T("DebugViewpp_Hyperlink"))

    void SetThemeColors(COLORREF link, COLORREF visited)
    {
        m_clrLink = link;
        m_clrVisited = visited;
        Invalidate();
    }
};

class CAboutDlg : public CDarkDialogImpl<CAboutDlg>
{
public:
    enum
    {
        IDD = IDD_ABOUTBOX
    };

    BEGIN_MSG_MAP(CAboutDlg)
        CHAIN_MSG_MAP(CDarkDialogImpl<CAboutDlg>)
        MSG_WM_INITDIALOG(OnInitDialog)
        COMMAND_ID_HANDLER_EX(IDOK, OnCloseCmd)
        COMMAND_ID_HANDLER_EX(IDCANCEL, OnCloseCmd)
    END_MSG_MAP()

    BOOL OnInitDialog(CWindow wndFocus, LPARAM lInitParam);
    void OnCloseCmd(UINT uNotifyCode, int nID, CWindow wndCtl);

protected:
    void OnThemeApplied() override;

private:
    CThemedHyperLink m_srclink;
    CThemedHyperLink m_link;
};

} // namespace debugviewpp
} // namespace fusion
