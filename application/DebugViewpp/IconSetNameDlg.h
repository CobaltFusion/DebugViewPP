// (C) Copyright Intrasec 2026.
#pragma once

#include "atleverything.h"
#include "resource.h"
#include "DarkDialog.h"
#include "DebugViewppLib/ToolbarIconSet.h"
#include <string>

namespace fusion {
namespace debugviewpp {

// Modal box asking for the name of a new icon set. OK is enabled only for a valid, unused name.
// Dark-theme aware (CDarkDialogImpl).
class CIconSetNameDlg : public CDarkDialogImpl<CIconSetNameDlg>
{
public:
    enum
    {
        IDD = IDD_ICONSETNAME
    };

    CIconSetNameDlg(std::wstring initialName, ToolbarIconSet::Roots roots);

    const std::wstring& GetName() const { return m_name; }

    BEGIN_MSG_MAP(CIconSetNameDlg)
        CHAIN_MSG_MAP(CDarkDialogImpl<CIconSetNameDlg>)
        MSG_WM_INITDIALOG(OnInitDialog)
        COMMAND_HANDLER_EX(IDC_ICONSET_NAME, EN_CHANGE, OnNameChanged)
        COMMAND_ID_HANDLER_EX(IDOK, OnOk)
        COMMAND_ID_HANDLER_EX(IDCANCEL, OnCancel)
    END_MSG_MAP()

private:
    BOOL OnInitDialog(CWindow wndFocus, LPARAM lInitParam);
    void OnNameChanged(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnOk(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnCancel(UINT uNotifyCode, int nID, CWindow wndCtl);
    std::wstring GetEnteredName() const;

    std::wstring m_name;
    ToolbarIconSet::Roots m_roots;
};

} // namespace debugviewpp
} // namespace fusion