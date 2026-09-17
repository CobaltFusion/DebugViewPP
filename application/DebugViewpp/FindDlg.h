// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#pragma once

#include "CobaltFusion/AtlWinExt.h"
#include "resource.h"
#include "ThemeManager.h"

namespace fusion {
namespace debugviewpp {

class CMainFrame;

class CFindDlg : public CDialogImpl<CFindDlg>,
                 public CMessageFilter,
                 public CDialogResize<CFindDlg>
{
public:
    explicit CFindDlg(CMainFrame& mainFrame);

    enum
    {
        IDD = IDD_FIND
    };

    BEGIN_MSG_MAP(CFindDlg)
        MSG_WM_INITDIALOG(OnInitDialog)
        MSG_WM_DESTROY(OnDestroy)
        MSG_WM_TIMER(OnTimer)
        MSG_WM_ERASEBKGND(OnEraseBkgnd)
        MESSAGE_HANDLER_EX(WM_CTLCOLOREDIT, OnCtlColorEdit)
        COMMAND_ID_HANDLER_EX(IDOK, OnNext)
        COMMAND_ID_HANDLER_EX(IDC_NEXT, OnNext)
        COMMAND_ID_HANDLER_EX(IDC_PREVIOUS, OnPrevious)
        COMMAND_HANDLER_EX(IDC_TEXT, EN_CHANGE, OnTextChanged)
        COMMAND_ID_HANDLER_EX(IDC_FIND_CLEAR, OnClear)
        NOTIFY_CODE_HANDLER_EX(NM_CUSTOMDRAW, OnButtonCustomDraw)
        CHAIN_MSG_MAP(CDialogResize<CFindDlg>)
    END_MSG_MAP()

    BEGIN_DLGRESIZE_MAP(CFindDlg)
        DLGRESIZE_CONTROL(IDC_TEXT,       DLSZ_SIZE_X)
        DLGRESIZE_CONTROL(IDC_FIND_CLEAR, DLSZ_MOVE_X)
        DLGRESIZE_CONTROL(IDC_NEXT,       DLSZ_MOVE_X)
        DLGRESIZE_CONTROL(IDC_PREVIOUS,   DLSZ_MOVE_X)
    END_DLGRESIZE_MAP()

    // Handler prototypes (uncomment arguments if needed):
    //    LRESULT MessageHandler(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/)
    //    LRESULT CommandHandler(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/)
    //    LRESULT NotifyHandler(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/)

    BOOL PreTranslateMessage(MSG* pMsg) override;
    void OnDestroy();
    BOOL OnInitDialog(CWindow wndFocus, LPARAM lInitParam);
    void OnPrevious(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/) const;
    void OnNext(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/) const;
    void OnTextChanged(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/);
    void OnTimer(UINT_PTR nIDEvent);
    void OnClear(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/);
    void RefreshThemeResources();
    BOOL OnEraseBkgnd(CDCHandle dc);

private:
    static constexpr UINT_PTR kFindDebounceTimerId = 43;
    static constexpr UINT kFindDebounceMs = 150;

    LRESULT OnCtlColorEdit(UINT /*uMsg*/, WPARAM wParam, LPARAM lParam);
    LRESULT OnButtonCustomDraw(LPNMHDR pnmh);
    void RecreateThemeBrush();
    void UpdateButtonStates(bool hasMatch);

    CMainFrame& m_mainFrame;
    HBRUSH m_darkBrush = nullptr;
    // Mirrors the enabled state of IDC_NEXT/IDC_PREVIOUS: IDOK (Enter key) also
    // routes to OnNext regardless of EnableWindow, so it must be gated here too.
    bool m_hasMatch = false;
};

} // namespace debugviewpp
} // namespace fusion
