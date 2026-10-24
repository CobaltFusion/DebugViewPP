// (C) Copyright Intrasec 2026.
#pragma once

#include "atleverything.h"
#include "resource.h"
#include "DarkDialog.h"
#include <string>

namespace fusion {
namespace debugviewpp {

class CWhatsNewDlg : public CDarkDialogImpl<CWhatsNewDlg>,
                     public CDialogResize<CWhatsNewDlg>
{
public:
    enum { IDD = IDD_WHATSNEW };

    CWhatsNewDlg()
    {
        SetLightBackground(COLOR_WINDOW); // its light background was always the window color
    }

    BEGIN_MSG_MAP(CWhatsNewDlg)
        CHAIN_MSG_MAP(CDarkDialogImpl<CWhatsNewDlg>)
        MSG_WM_INITDIALOG(OnInitDialog)
        MSG_WM_SIZE(OnSize)
        MSG_WM_DPICHANGED(OnDpiChanged)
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
    void OnDpiChanged(UINT dpiX, UINT dpiY, PRECT rect);
    void OnCloseCmd(UINT uNotifyCode, int nID, CWindow wndCtl);

protected:
    void OnThemeApplied() override;

private:
    void ApplyZoom();

    static std::string EscapeRtf(const std::wstring& s);
    static std::string InlineRtf(const std::wstring& text);
    static std::string MdToRtf(const std::wstring& md, bool dark);

    CRichEditCtrl m_richEdit;
};

} // namespace debugviewpp
} // namespace fusion
