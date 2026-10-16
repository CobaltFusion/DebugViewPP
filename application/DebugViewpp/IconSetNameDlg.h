// (C) Copyright Intrasec 2026.
#pragma once

#include "atleverything.h"
#include "resource.h"
#include "ThemeManager.h"
#include "DebugViewppLib/ToolbarIconSet.h"
#include <string>

namespace fusion {
namespace debugviewpp {

// Modal box asking for the name of a new icon set. OK is enabled only for a valid, unused name.
// Dark-theme aware, modeled on CWhatsNewDlg and CFindDlg.
class CIconSetNameDlg : public CDialogImpl<CIconSetNameDlg>
{
public:
    enum
    {
        IDD = IDD_ICONSETNAME
    };

    CIconSetNameDlg(std::wstring initialName, ToolbarIconSet::Roots roots);

    const std::wstring& GetName() const { return m_name; }

    BEGIN_MSG_MAP(CIconSetNameDlg)
        MSG_WM_INITDIALOG(OnInitDialog)
        MSG_WM_DESTROY(OnDestroy)
        MSG_WM_ERASEBKGND(OnEraseBkgnd)
        MESSAGE_HANDLER_EX(WM_CTLCOLOREDIT, OnCtlColor)
        MESSAGE_HANDLER_EX(WM_CTLCOLORSTATIC, OnCtlColor)
        COMMAND_HANDLER_EX(IDC_ICONSET_NAME, EN_CHANGE, OnNameChanged)
        COMMAND_ID_HANDLER_EX(IDOK, OnOk)
        COMMAND_ID_HANDLER_EX(IDCANCEL, OnCancel)
        NOTIFY_CODE_HANDLER_EX(NM_CUSTOMDRAW, OnButtonCustomDraw)
    END_MSG_MAP()

private:
    BOOL OnInitDialog(CWindow wndFocus, LPARAM lInitParam);
    void OnDestroy();
    BOOL OnEraseBkgnd(CDCHandle dc);
    LRESULT OnCtlColor(UINT uMsg, WPARAM wParam, LPARAM lParam);
    void OnNameChanged(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnOk(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnCancel(UINT uNotifyCode, int nID, CWindow wndCtl);
    LRESULT OnButtonCustomDraw(LPNMHDR pnmh);
    void RecreateThemeBrush();
    void RefreshThemeResources();
    std::wstring GetEnteredName() const;

    std::wstring m_name;
    ToolbarIconSet::Roots m_roots;
    HBRUSH m_darkBrush = nullptr;
};

} // namespace debugviewpp
} // namespace fusion