// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#pragma once

#include "CobaltFusion/AtlWinExt.h"
#include "resource.h"
#include "DarkDialog.h"
#include "HistoryCombo.h"

namespace fusion {
namespace debugviewpp {

class CMainFrame;

class CFindDlg : public CDarkDialogImpl<CFindDlg>,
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
        CHAIN_MSG_MAP(CDarkDialogImpl<CFindDlg>)
        MSG_WM_INITDIALOG(OnInitDialog)
        MSG_WM_DESTROY(OnDestroy)
        MSG_WM_TIMER(OnTimer)
        COMMAND_ID_HANDLER_EX(IDOK, OnNext)
        COMMAND_ID_HANDLER_EX(IDC_NEXT, OnNext)
        COMMAND_ID_HANDLER_EX(IDC_PREVIOUS, OnPrevious)
        COMMAND_HANDLER_EX(IDC_TEXT, CBN_EDITCHANGE, OnTextChanged)
        COMMAND_HANDLER_EX(IDC_TEXT, CBN_SELENDOK, OnSuggestionChosen)
        COMMAND_HANDLER_EX(IDC_TEXT, CBN_KILLFOCUS, OnTextKillFocus)
        COMMAND_HANDLER_EX(IDC_TEXT, CBN_CLOSEUP, OnListClosed)
        COMMAND_HANDLER_EX(IDC_TEXT, CBN_DROPDOWN, OnListOpening)
        COMMAND_ID_HANDLER_EX(IDC_FIND_CLEAR, OnClear)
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
    void OnNext(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/);
    void OnTextChanged(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/);
    void OnSuggestionChosen(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/);
    void OnTextKillFocus(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/);
    void OnListClosed(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/)
    {
        m_history.OnCloseUp();
        SetTimer(kListTimerId, kListMs, nullptr);
    }
    void OnListOpening(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/) { m_history.OnDropDown(); }
    void OnTimer(UINT_PTR nIDEvent);
    void OnClear(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/);
    void OnDpiChanged(UINT oldDpi, UINT newDpi); // rescales the font and the controls

private:
    static constexpr UINT_PTR kFindDebounceTimerId = 43;
    static constexpr UINT kFindDebounceMs = 150;
    static constexpr UINT_PTR kSuggestTimerId = 44;
    static constexpr UINT kSuggestMs = 200;
    static constexpr UINT_PTR kListTimerId = 45; // what waits until the combo has handled its own message (see ApplyPendingList)
    static constexpr UINT kListMs = 10;

    void UpdateButtonStates(bool hasMatch);

    CMainFrame& m_mainFrame;
    CFont m_font; // set by OnDpiChanged, the font of the template until then
    CHistoryCombo m_history{L"Software\\Cobalt Fusion\\DebugView++\\FindHistory"};
    // Mirrors the enabled state of IDC_NEXT/IDC_PREVIOUS: IDOK (Enter key) also
    // routes to OnNext regardless of EnableWindow, so it must be gated here too.
    bool m_hasMatch = false;
};

} // namespace debugviewpp
} // namespace fusion
