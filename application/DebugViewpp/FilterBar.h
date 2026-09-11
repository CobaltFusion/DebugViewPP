// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#pragma once

#include "CobaltFusion/AtlWinExt.h"
#include "QuickFilterState.h"
#include "resource.h"
#include "ThemeManager.h"

namespace fusion {
namespace debugviewpp {

class CMainFrame;

class CFilterBar : public CDialogImpl<CFilterBar>,
                   public CMessageFilter,
                   public CDialogResize<CFilterBar>
{
public:
    explicit CFilterBar(CMainFrame& mainFrame);

    enum
    {
        IDD = IDD_FILTERBAR
    };

    BEGIN_MSG_MAP(CFilterBar)
        MSG_WM_INITDIALOG(OnInitDialog)
        MSG_WM_DESTROY(OnDestroy)
        MSG_WM_TIMER(OnTimer)
        MSG_WM_ERASEBKGND(OnEraseBkgnd)
        MESSAGE_HANDLER_EX(WM_CTLCOLOREDIT, OnCtlColorEdit)
        MESSAGE_HANDLER_EX(WM_CTLCOLORSTATIC, OnCtlColorCheckbox)
        MESSAGE_HANDLER_EX(WM_CTLCOLORBTN, OnCtlColorCheckbox)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_TEXT, EN_CHANGE, OnTextChanged)
        COMMAND_ID_HANDLER_EX(IDC_QUICKFILTER_CLEAR, OnClear)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_EXCL,      BN_CLICKED, OnCheckboxChanged)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_HIGHLIGHT,  BN_CLICKED, OnCheckboxChanged)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_TOKEN,      BN_CLICKED, OnCheckboxChanged)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_TRACK,      BN_CLICKED, OnTrackStop)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_STOP,       BN_CLICKED, OnTrackStop)
        NOTIFY_CODE_HANDLER_EX(NM_CUSTOMDRAW, OnButtonCustomDraw)
        CHAIN_MSG_MAP(CDialogResize<CFilterBar>)
    END_MSG_MAP()

    BEGIN_DLGRESIZE_MAP(CFilterBar)
        DLGRESIZE_CONTROL(IDC_QUICKFILTER_TEXT,      DLSZ_SIZE_X)
        DLGRESIZE_CONTROL(IDC_QUICKFILTER_CLEAR,     DLSZ_MOVE_X)
        DLGRESIZE_CONTROL(IDC_QUICKFILTER_EXCL,      DLSZ_MOVE_X)
        DLGRESIZE_CONTROL(IDC_QUICKFILTER_HIGHLIGHT, DLSZ_MOVE_X)
        DLGRESIZE_CONTROL(IDC_QUICKFILTER_TOKEN,     DLSZ_MOVE_X)
        DLGRESIZE_CONTROL(IDC_QUICKFILTER_TRACK,     DLSZ_MOVE_X)
        DLGRESIZE_CONTROL(IDC_QUICKFILTER_STOP,      DLSZ_MOVE_X)
    END_DLGRESIZE_MAP()

    BOOL PreTranslateMessage(MSG* pMsg) override;
    BOOL OnInitDialog(CWindow wndFocus, LPARAM lInitParam);
    void OnDestroy();

    QuickFilterState GetState() const;
    void SetState(const QuickFilterState& state);  // no notification fired
    void Enable(bool enable);
    void RefreshThemeResources();
    BOOL OnEraseBkgnd(CDCHandle dc);

private:
    static constexpr UINT_PTR kDebounceTimerId = 42;
    static constexpr UINT kDebounceMs = 150;

    void OnTextChanged(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/);
    void OnCheckboxChanged(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/);
    void OnTrackStop(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/);
    void OnClear(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/);
    void OnTimer(UINT_PTR nIDEvent);
    LRESULT OnCtlColorEdit(UINT /*uMsg*/, WPARAM wParam, LPARAM lParam);
    LRESULT OnCtlColorCheckbox(UINT /*uMsg*/, WPARAM wParam, LPARAM lParam);
    LRESULT OnButtonCustomDraw(LPNMHDR pnmh);

    bool ValidateRegex() const;     // returns true if current text is a valid regex
    void UpdateErrorIndicator();    // sets/clears red background on text field
    void NotifyNow();               // immediately forward state to MainFrame
    void RecreateThemeBrush();

    CMainFrame& m_mainFrame;
    bool m_suppressNotify = false;
    bool m_regexError = false;
    HBRUSH m_errorBrush = nullptr;
    HBRUSH m_darkBrush = nullptr;
};

} // namespace debugviewpp
} // namespace fusion
