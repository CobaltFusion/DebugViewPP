// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#include "resource.h"
#include "MainFrame.h"
#include "FindDlg.h"

namespace fusion {
namespace debugviewpp {

CFindDlg::CFindDlg(CMainFrame& mainFrame) :
    m_mainFrame(mainFrame)
{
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

    RefreshThemeResources();

    // register object for message filtering and idle updates
    CMessageLoop* pLoop = _Module.GetMessageLoop();
    ATLASSERT(pLoop != nullptr);
    pLoop->AddMessageFilter(this);

    return TRUE;
}

void CFindDlg::OnDestroy()
{
    if (m_darkBrush)
    {
        DeleteObject(m_darkBrush);
        m_darkBrush = nullptr;
    }

    // register object for message filtering and idle updates
    CMessageLoop* pLoop = _Module.GetMessageLoop();
    if (pLoop != nullptr)
    { // shutdown bug found by PVS studio
        pLoop->RemoveMessageFilter(this);
    }
}

void CFindDlg::RecreateThemeBrush()
{
    if (m_darkBrush) { DeleteObject(m_darkBrush); m_darkBrush = nullptr; }
    if (IsWindow())
        m_darkBrush = CreateSolidBrush(Colors::ChromeBackground());
}

void CFindDlg::RefreshThemeResources()
{
    RecreateThemeBrush();
    ThemeKind kind = ThemeManager::Get().Kind();
    HWND hEdit = GetDlgItem(IDC_TEXT);
    if (::IsWindow(hEdit))
    {
        ThemeManager::Get().Compat().ApplyToControl(hEdit, NativeControlRole::Edit, kind);
        // DarkMode_Explorer dessine la bordure de ce petit EDIT WS_BORDER en blanc
        // quasi pur en Dark (mesure : 236-254 sur les 3 canaux) — desactiver le
        // style visuel ici retombe sur le cadre classique, sombre et coherent.
        ::SetWindowTheme(hEdit, kind == ThemeKind::Dark ? L"" : nullptr, kind == ThemeKind::Dark ? L"" : nullptr);
    }
    for (int id : { IDC_FIND_CLEAR, IDC_NEXT, IDC_PREVIOUS })
    {
        HWND hBtn = GetDlgItem(id);
        if (::IsWindow(hBtn))
            ThemeManager::Get().Compat().ApplyToControl(hBtn, NativeControlRole::Button, kind);
    }
    Invalidate();
}

BOOL CFindDlg::OnEraseBkgnd(CDCHandle dc)
{
    CRect rc;
    GetClientRect(&rc);
    if (ThemeManager::Get().IsDark() && m_darkBrush)
    {
        dc.FillRect(&rc, m_darkBrush);
    }
    else
    {
        // Le fond système par défaut d'un dialogue est COLOR_BTNFACE (gris classique),
        // pas blanc — visible entre les cases à cocher si on laisse le traitement
        // système par défaut peindre le fond en Light.
        dc.FillSolidRect(&rc, ::GetSysColor(COLOR_WINDOW));
    }
    return TRUE;
}

LRESULT CFindDlg::OnCtlColorEdit(UINT /*uMsg*/, WPARAM wParam, LPARAM lParam)
{
    HWND hCtrl = reinterpret_cast<HWND>(lParam);
    CDCHandle dc(reinterpret_cast<HDC>(wParam));

    // Dark mode uniquement (champ texte — le bouton "X" est exclu, pas de cas d'erreur ici)
    if (hCtrl == GetDlgItem(IDC_TEXT) && ThemeManager::Get().IsDark())
    {
        // m_darkBrush est cree dans RecreateThemeBrush(), appelee des OnInitDialog
        // (via RefreshThemeResources()) : il ne doit normalement jamais etre null ici.
        // S'il l'est neanmoins, ne pas fixer de couleurs de texte/fond sombres tout en
        // laissant le controle peindre avec un brush clair par defaut (texte clair sur
        // fond clair = illisible) : on laisse alors le traitement par defaut gerer
        // entierement l'apparence.
        if (m_darkBrush)
        {
            dc.SetTextColor(Colors::Text());
            dc.SetBkColor(Colors::ChromeBackground());
            return reinterpret_cast<LRESULT>(m_darkBrush);
        }
        SetMsgHandled(FALSE);
        return 0;
    }

    SetMsgHandled(FALSE);
    return 0;
}

LRESULT CFindDlg::OnButtonCustomDraw(LPNMHDR pnmh)
{
    int idCtrl = static_cast<int>(pnmh->idFrom);
    bool ours = idCtrl == IDC_FIND_CLEAR || idCtrl == IDC_NEXT || idCtrl == IDC_PREVIOUS;
    if (!ours || !ThemeManager::Get().IsDark())
    {
        SetMsgHandled(FALSE);
        return CDRF_DODEFAULT;
    }

    LPNMCUSTOMDRAW pcd = reinterpret_cast<LPNMCUSTOMDRAW>(pnmh);
    if (pcd->dwDrawStage != CDDS_PREPAINT)
        return CDRF_DODEFAULT;

    // Peinture complete du bouton : DarkMode_Explorer seul (SetWindowTheme, sans
    // owner-draw) laisse un fond sombre correct mais dessine sa bordure en blanc
    // quasi pur (255,255,255 / 240,240,240 mesures) sur ce PUSHBUTTON — un defaut
    // connu de ce theme prive applique aux boutons sans peinture dediee.
    CDCHandle dc(pcd->hdc);
    CRect rc(pcd->rc);
    bool pressed = (pcd->uItemState & CDIS_SELECTED) != 0;
    bool hot = (pcd->uItemState & CDIS_HOT) != 0;
    bool disabled = (pcd->uItemState & CDIS_DISABLED) != 0;
    COLORREF face = disabled ? RGB(35, 35, 35) : pressed ? RGB(40, 40, 40) : hot ? RGB(65, 65, 65) : RGB(51, 51, 51);
    COLORREF textColor = disabled ? RGB(120, 120, 120) : Colors::Text();

    dc.FillSolidRect(&rc, face);
    CPen pen;
    pen.CreatePen(PS_SOLID, 1, Colors::Separator());
    HPEN hOldPen = dc.SelectPen(pen);
    HBRUSH hOldBrush = dc.SelectStockBrush(NULL_BRUSH);
    dc.Rectangle(&rc);
    dc.SelectPen(hOldPen);
    dc.SelectBrush(hOldBrush);

    WCHAR text[64] = {};
    ::GetWindowTextW(pcd->hdr.hwndFrom, text, 64);
    dc.SetBkMode(TRANSPARENT);
    dc.SetTextColor(textColor);
    dc.DrawText(text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    if (pcd->uItemState & CDIS_FOCUS)
    {
        CRect focusRc(rc);
        focusRc.DeflateRect(3, 3);
        ::DrawFocusRect(pcd->hdc, &focusRc);
    }

    return CDRF_SKIPDEFAULT;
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
