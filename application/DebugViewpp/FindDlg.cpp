// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#include "resource.h"
#include "MainFrame.h"
#include "FindDlg.h"
#include "DialogDpi.h"

namespace fusion {
namespace debugviewpp {

CFindDlg::CFindDlg(CMainFrame& mainFrame) :
    m_mainFrame(mainFrame)
{
    SetLightBackground(COLOR_WINDOW); // its light background was always the window color
}

BOOL CFindDlg::PreTranslateMessage(MSG* pMsg)
{
    return IsDialogMessage(pMsg);
}

BOOL CFindDlg::OnInitDialog(CWindow /*wndFocus*/, LPARAM /*lInitParam*/)
{
    // Sans gripper : bande ReBar de taille fixe (LockBands(true) dans OnCreate), le
    // grip de redimensionnement (SCROLLBAR 17x17 dans le coin) n'a aucune utilite et
    // reste toujours gris classique, jamais affecte par le theme sombre.
    DlgResize_Init(false);

    // Le champ IDC_TEXT demarre vide : les boutons Next/Previous n'ont rien a faire.
    UpdateButtonStates(false);

    // register object for message filtering and idle updates
    CMessageLoop* pLoop = _Module.GetMessageLoop();
    ATLASSERT(pLoop != nullptr);
    pLoop->AddMessageFilter(this);

    return TRUE;
}

void CFindDlg::OnDestroy()
{
    // register object for message filtering and idle updates
    CMessageLoop* pLoop = _Module.GetMessageLoop();
    if (pLoop != nullptr)
    { // shutdown bug found by PVS studio
        pLoop->RemoveMessageFilter(this);
    }
}

void CFindDlg::OnDpiChanged(UINT oldDpi, UINT newDpi)
{
    RescaleDialogForDpi(*this, m_font, oldDpi, newDpi);
}

void CFindDlg::OnNext(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/)
{
    // If a debounced search from a recent keystroke is still pending, cancel it
    // and search synchronously with the current text instead of gating on a
    // stale m_hasMatch left over from the previous search text — IDOK/Enter
    // routes here via IsDialogMessage independently of IDC_NEXT's EnableWindow
    // state, so it can otherwise race ahead of the 150ms debounce.
    if (KillTimer(kFindDebounceTimerId))
    {
        UpdateButtonStates(m_mainFrame.FindNext(Win32::GetDlgItemText(*this, IDC_TEXT)));
        return;
    }
    if (!m_hasMatch)
        return;
    m_mainFrame.FindNext(Win32::GetDlgItemText(*this, IDC_TEXT));
}

void CFindDlg::OnTextChanged(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/)
{
    KillTimer(kFindDebounceTimerId);
    auto text = Win32::GetDlgItemText(*this, IDC_TEXT);
    if (text.empty())
    {
        // Clear highlight immediately — no debounce, no beep
        m_mainFrame.FindNext(L"");
        UpdateButtonStates(false);
    }
    else
    {
        SetTimer(kFindDebounceTimerId, kFindDebounceMs, nullptr);
    }
}

void CFindDlg::OnTimer(UINT_PTR nIDEvent)
{
    if (nIDEvent == kFindDebounceTimerId)
    {
        KillTimer(kFindDebounceTimerId);
        bool hasMatch = m_mainFrame.FindNext(Win32::GetDlgItemText(*this, IDC_TEXT));
        UpdateButtonStates(hasMatch);
        // Focus stays in IDC_TEXT (SetHighlightText no longer steals it)
    }
}

void CFindDlg::OnClear(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/)
{
    KillTimer(kFindDebounceTimerId);
    SetDlgItemText(IDC_TEXT, L"");
    m_mainFrame.FindNext(L"");  // clear highlight immediately
    UpdateButtonStates(false);
    GetDlgItem(IDC_TEXT).SetFocus();
}

void CFindDlg::UpdateButtonStates(bool hasMatch)
{
    m_hasMatch = hasMatch;
    ::EnableWindow(GetDlgItem(IDC_NEXT), hasMatch);
    ::EnableWindow(GetDlgItem(IDC_PREVIOUS), hasMatch);
}

void CFindDlg::OnPrevious(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/) const
{
    if (!m_hasMatch)
        return;
    m_mainFrame.FindPrevious(Win32::GetDlgItemText(*this, IDC_TEXT));
}

} // namespace debugviewpp
} // namespace fusion
