// (C) Copyright Intrasec 2026.
#pragma once

#include "atleverything.h"
#include "resource.h"
#include <string>

namespace fusion {
namespace debugviewpp {

class CWhatsNewDlg : public CDialogImpl<CWhatsNewDlg>,
                     public CDialogResize<CWhatsNewDlg>
{
public:
    enum { IDD = IDD_WHATSNEW };

    BEGIN_MSG_MAP(CWhatsNewDlg)
        MSG_WM_INITDIALOG(OnInitDialog)
        MSG_WM_SIZE(OnSize)
        COMMAND_ID_HANDLER_EX(IDOK, OnCloseCmd)
        COMMAND_ID_HANDLER_EX(IDCANCEL, OnCloseCmd)
        CHAIN_MSG_MAP(CDialogResize<CWhatsNewDlg>)
    END_MSG_MAP()

    BEGIN_DLGRESIZE_MAP(CWhatsNewDlg)
        DLGRESIZE_CONTROL(IDC_WHATSNEW_RICHEDIT, DLSZ_SIZE_X | DLSZ_SIZE_Y)
        DLGRESIZE_CONTROL(IDOK, DLSZ_MOVE_Y)
    END_DLGRESIZE_MAP()

    BOOL OnInitDialog(CWindow wndFocus, LPARAM lInitParam);
    void OnSize(UINT nType, CSize size);
    void OnCloseCmd(UINT uNotifyCode, int nID, CWindow wndCtl);

private:
    static std::string EscapeRtf(const std::wstring& s);
    static std::string InlineRtf(const std::wstring& text);
    static std::string MdToRtf(const std::wstring& md);

    CRichEditCtrl m_richEdit;
};

} // namespace debugviewpp
} // namespace fusion
