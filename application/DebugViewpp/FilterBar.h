// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#pragma once

#include "CobaltFusion/AtlWinExt.h"
#include "QuickFilterState.h"
#include "resource.h"
#include "DarkDialog.h"
#include "HistoryCombo.h"

namespace fusion {
namespace debugviewpp {

class CMainFrame;

class CFilterBar : public CDarkDialogImpl<CFilterBar>,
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
        // the regex error color of the text field comes before the common handling of CDarkDialogImpl
        MESSAGE_HANDLER_EX(WM_CTLCOLOREDIT, OnCtlColorEdit)
        CHAIN_MSG_MAP(CDarkDialogImpl<CFilterBar>)
        MSG_WM_INITDIALOG(OnInitDialog)
        MSG_WM_DESTROY(OnDestroy)
        MSG_WM_TIMER(OnTimer)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_TEXT, CBN_EDITCHANGE, OnTextChanged)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_TEXT, CBN_SELENDOK, OnSuggestionChosen)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_TEXT, CBN_KILLFOCUS, OnTextKillFocus)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_TEXT, CBN_CLOSEUP, OnListClosed)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_TEXT, CBN_DROPDOWN, OnListOpening)
        COMMAND_ID_HANDLER_EX(IDC_QUICKFILTER_CLEAR, OnClear)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_EXCL,      BN_CLICKED, OnCheckboxChanged)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_HIGHLIGHT,  BN_CLICKED, OnCheckboxChanged)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_TOKEN,      BN_CLICKED, OnCheckboxChanged)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_TRACK,      BN_CLICKED, OnTrackStop)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_STOP,       BN_CLICKED, OnTrackStop)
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
    void OnDpiChanged(UINT oldDpi, UINT newDpi); // rescales the font and the controls

protected:
    void OnThemeApplied() override;

private:
    static constexpr UINT_PTR kDebounceTimerId = 42;
    static constexpr UINT kDebounceMs = 150;
    static constexpr UINT_PTR kSuggestTimerId = 43;
    static constexpr UINT kSuggestMs = 200;
    static constexpr UINT_PTR kListTimerId = 45; // what waits until the combo has handled its own message (see ApplyPendingList)
    static constexpr UINT kListMs = 10;

    void OnTextChanged(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/);
    void OnSuggestionChosen(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/);
    void OnTextKillFocus(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/);
    void OnListClosed(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/)
    {
        m_history.OnCloseUp();
        SetTimer(kListTimerId, kListMs, nullptr);
    }
    void OnListOpening(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/) { m_history.OnDropDown(); }
    void OnCheckboxChanged(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/);
    void OnTrackStop(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/);
    void OnClear(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/);
    void OnTimer(UINT_PTR nIDEvent);
    LRESULT OnCtlColorEdit(UINT /*uMsg*/, WPARAM wParam, LPARAM lParam);

    bool ValidateRegex() const;     // returns true if current text is a valid regex
    void UpdateErrorIndicator();    // sets/clears red background on text field
    void NotifyNow();               // immediately forward state to MainFrame

    CMainFrame& m_mainFrame;
    bool m_suppressNotify = false;
    bool m_regexError = false;
    CHistoryCombo m_history{L"Software\\Cobalt Fusion\\DebugView++\\QuickFilterHistory"};
    HBRUSH m_errorBrush = nullptr;
    CFont m_font; // set by OnDpiChanged, the font of the template until then
};

} // namespace debugviewpp
} // namespace fusion
