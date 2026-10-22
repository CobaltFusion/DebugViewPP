// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#include <regex>
#include "resource.h"
#include "MainFrame.h"
#include "FilterBar.h"
#include "CobaltFusion/Str.h"
#include "DebugViewppLib/Regex.h"

namespace fusion {
namespace debugviewpp {

CFilterBar::CFilterBar(CMainFrame& mainFrame) :
    m_mainFrame(mainFrame)
{
}

BOOL CFilterBar::PreTranslateMessage(MSG* pMsg)
{
    // Escape must not close/destroy the permanent bar
    if (pMsg->message == WM_KEYDOWN && pMsg->wParam == VK_ESCAPE)
        return FALSE;
    return IsDialogMessage(pMsg);
}

BOOL CFilterBar::OnInitDialog(CWindow /*wndFocus*/, LPARAM /*lInitParam*/)
{
    // Sans gripper : bande ReBar de taille fixe (LockBands(true) dans OnCreate), le
    // grip de redimensionnement (SCROLLBAR 17x17 dans le coin) n'a aucune utilite et
    // reste toujours gris classique, jamais affecte par le theme sombre.
    DlgResize_Init(false);

    RefreshThemeResources();

    CMessageLoop* pLoop = _Module.GetMessageLoop();
    ATLASSERT(pLoop != nullptr);
    pLoop->AddMessageFilter(this);

    return TRUE;
}

void CFilterBar::OnDestroy()
{
    KillTimer(kDebounceTimerId);

    if (m_errorBrush)
    {
        DeleteObject(m_errorBrush);
        m_errorBrush = nullptr;
    }

    if (m_darkBrush)
    {
        DeleteObject(m_darkBrush);
        m_darkBrush = nullptr;
    }

    CMessageLoop* pLoop = _Module.GetMessageLoop();
    if (pLoop != nullptr)
        pLoop->RemoveMessageFilter(this);
}

void CFilterBar::RecreateThemeBrush()
{
    if (m_darkBrush)  { DeleteObject(m_darkBrush);  m_darkBrush  = nullptr; }
    if (m_errorBrush) { DeleteObject(m_errorBrush); m_errorBrush = nullptr; }
    if (IsWindow())
    {
        m_darkBrush  = CreateSolidBrush(Colors::ChromeBackground());
        m_errorBrush = CreateSolidBrush(Colors::RegexErrorBackground());
    }
}

void CFilterBar::RefreshThemeResources()
{
    RecreateThemeBrush();
    ThemeKind kind = ThemeManager::Get().Kind();
    HWND hEdit = GetDlgItem(IDC_QUICKFILTER_TEXT);
    if (::IsWindow(hEdit))
    {
        ThemeManager::Get().Compat().ApplyToControl(hEdit, NativeControlRole::Edit, kind);
        // DarkMode_Explorer dessine la bordure de ce petit EDIT WS_BORDER en blanc
        // quasi pur en Dark (mesure : 236-254 sur les 3 canaux) — desactiver le
        // style visuel ici retombe sur le cadre classique, sombre et coherent.
        ::SetWindowTheme(hEdit, kind == ThemeKind::Dark ? L"" : nullptr, kind == ThemeKind::Dark ? L"" : nullptr);
    }
    for (int id : { IDC_QUICKFILTER_CLEAR, IDC_QUICKFILTER_EXCL, IDC_QUICKFILTER_HIGHLIGHT,
                    IDC_QUICKFILTER_TOKEN, IDC_QUICKFILTER_TRACK, IDC_QUICKFILTER_STOP })
    {
        HWND hBtn = GetDlgItem(id);
        if (::IsWindow(hBtn))
            ThemeManager::Get().Compat().ApplyToControl(hBtn, NativeControlRole::Button, kind);
    }
    // Note : le carre de la case a cocher (glyphe BP_CHECKBOX) est dessine par le
    // style visuel, pas par WM_CTLCOLORBTN/STATIC — fond gris clair natif Windows 11
    // meme en Light. Desactiver le style visuel (SetWindowTheme(hwnd, L"", L"")) fait
    // regresser TOUTE la case vers le rendu classique pre-Windows 11 (essaye et
    // rejete : la case perd sa forme/coche modernes, pas seulement son fond) — accepte
    // comme rendu OS natif plutot que de risquer un owner-draw fragile.
    Invalidate();
}

BOOL CFilterBar::OnEraseBkgnd(CDCHandle dc)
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

QuickFilterState CFilterBar::GetState() const
{
    QuickFilterState s;
    s.text      = Win32::GetDlgItemText(*this, IDC_QUICKFILTER_TEXT);
    s.exclude   = IsDlgButtonChecked(IDC_QUICKFILTER_EXCL)      == BST_CHECKED;
    s.highlight = IsDlgButtonChecked(IDC_QUICKFILTER_HIGHLIGHT)  == BST_CHECKED;
    s.token     = IsDlgButtonChecked(IDC_QUICKFILTER_TOKEN)      == BST_CHECKED;
    s.track     = IsDlgButtonChecked(IDC_QUICKFILTER_TRACK)      == BST_CHECKED;
    s.stop      = IsDlgButtonChecked(IDC_QUICKFILTER_STOP)       == BST_CHECKED;
    return s;
}

void CFilterBar::SetState(const QuickFilterState& s)
{
    m_suppressNotify = true;
    SetDlgItemText(IDC_QUICKFILTER_TEXT, s.text.c_str());
    CheckDlgButton(IDC_QUICKFILTER_EXCL,      s.exclude    ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(IDC_QUICKFILTER_HIGHLIGHT,  s.highlight  ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(IDC_QUICKFILTER_TOKEN,      s.token      ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(IDC_QUICKFILTER_TRACK,      s.track      ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(IDC_QUICKFILTER_STOP,       s.stop       ? BST_CHECKED : BST_UNCHECKED);
    m_suppressNotify = false;
    UpdateErrorIndicator();
}

void CFilterBar::Enable(bool enable)
{
    GetDlgItem(IDC_QUICKFILTER_TEXT).EnableWindow(enable ? TRUE : FALSE);
    GetDlgItem(IDC_QUICKFILTER_CLEAR).EnableWindow(enable ? TRUE : FALSE);
    GetDlgItem(IDC_QUICKFILTER_EXCL).EnableWindow(enable ? TRUE : FALSE);
    GetDlgItem(IDC_QUICKFILTER_HIGHLIGHT).EnableWindow(enable ? TRUE : FALSE);
    GetDlgItem(IDC_QUICKFILTER_TOKEN).EnableWindow(enable ? TRUE : FALSE);
    GetDlgItem(IDC_QUICKFILTER_TRACK).EnableWindow(enable ? TRUE : FALSE);
    GetDlgItem(IDC_QUICKFILTER_STOP).EnableWindow(enable ? TRUE : FALSE);
}

// Preprocess "mot1 AND mot2" → "(?=.*mot1)(?=.*mot2)" for validation
// Operates on std::wstring/std::wregex throughout to avoid lossy wchar_t->char
// narrowing, which corrupted non-ASCII (e.g. accented) filter text.
static std::wstring PreprocessAndFilter(const std::wstring& wide)
{
    std::wstring upper = wide;
    std::transform(upper.begin(), upper.end(), upper.begin(),
                   [](wchar_t c) { return static_cast<wchar_t>(::towupper(c)); });

    const std::wstring sep = L" AND ";
    std::vector<std::wstring> terms;
    size_t pos = 0, upperPos = 0;
    while (true)
    {
        size_t found = upper.find(sep, upperPos);
        if (found == std::wstring::npos) { terms.push_back(wide.substr(pos)); break; }
        terms.push_back(wide.substr(pos, found - pos));
        pos = found + sep.size();
        upperPos = pos;
    }
    if (terms.size() <= 1)
        return wide;
    std::wstring result = L"(?m)^"; // same as CLogView: one attempt per line start
    for (auto& t : terms) if (!t.empty()) result += L"(?=.*" + t + L")";
    return result;
}

bool CFilterBar::ValidateRegex() const
{
    auto text = Win32::GetDlgItemText(*this, IDC_QUICKFILTER_TEXT);
    if (text.empty())
        return true;
    std::wstring processed = PreprocessAndFilter(text);
    try
    {
        Regex re(Str(processed).str(), true); // same engine and flags as CLogView::RebuildQuickFilters
        return true;
    }
    catch (const RegexError&)
    {
        return false;
    }
}

void CFilterBar::UpdateErrorIndicator()
{
    bool wasError = m_regexError;
    m_regexError = !ValidateRegex();
    if (m_regexError != wasError)
        GetDlgItem(IDC_QUICKFILTER_TEXT).Invalidate();
}

LRESULT CFilterBar::OnCtlColorEdit(UINT /*uMsg*/, WPARAM wParam, LPARAM lParam)
{
    HWND hCtrl = reinterpret_cast<HWND>(lParam);
    CDCHandle dc(reinterpret_cast<HDC>(wParam));

    // Priorite 1 : erreur regex — m_errorBrush pre-cree dans RecreateThemeBrush
    if (hCtrl == GetDlgItem(IDC_QUICKFILTER_TEXT) && m_regexError)
    {
        dc.SetTextColor(Colors::RegexErrorText());
        dc.SetBkColor(Colors::RegexErrorBackground());
        return reinterpret_cast<LRESULT>(m_errorBrush);
    }

    // Priorite 2 : dark mode (champ texte uniquement — Clear est un bouton)
    if (hCtrl == GetDlgItem(IDC_QUICKFILTER_TEXT) && ThemeManager::Get().IsDark())
    {
        // m_darkBrush est cree dans RecreateThemeBrush(), appelee des OnInitDialog
        // (via RefreshThemeResources()) : il ne doit normalement jamais etre null ici.
        // S'il l'est neanmoins (echec GDI), ne pas fixer de couleurs de texte/fond
        // sombres tout en laissant le controle peindre avec un brush clair par defaut
        // (texte clair sur fond clair = illisible) : on laisse alors le traitement
        // par defaut gerer entierement l'apparence.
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

LRESULT CFilterBar::OnCtlColorCheckbox(UINT /*uMsg*/, WPARAM wParam, LPARAM lParam)
{
    HWND hCtrl = reinterpret_cast<HWND>(lParam);
    bool isOurCheckbox =
        hCtrl == GetDlgItem(IDC_QUICKFILTER_EXCL)      ||
        hCtrl == GetDlgItem(IDC_QUICKFILTER_HIGHLIGHT) ||
        hCtrl == GetDlgItem(IDC_QUICKFILTER_TOKEN)     ||
        hCtrl == GetDlgItem(IDC_QUICKFILTER_TRACK)     ||
        hCtrl == GetDlgItem(IDC_QUICKFILTER_STOP);

    if (!isOurCheckbox)
    {
        SetMsgHandled(FALSE);
        return 0;
    }

    // Le fond par défaut (WM_CTLCOLORBTN non traité) est le pinceau du dialogue,
    // COLOR_BTNFACE (gris classique) — jamais blanc — d'où le fond gris visible
    // derrière le texte des cases à cocher en Light si on delegue au systeme.
    bool dark = ThemeManager::Get().IsDark() && m_darkBrush;
    bool enabled = ::IsWindowEnabled(hCtrl) != FALSE;
    CDCHandle dc(reinterpret_cast<HDC>(wParam));
    COLORREF textColor = enabled ? (dark ? Colors::Text() : ::GetSysColor(COLOR_WINDOWTEXT))
                                  : ::GetSysColor(COLOR_GRAYTEXT);
    dc.SetTextColor(textColor);
    dc.SetBkColor(dark ? Colors::ChromeBackground() : ::GetSysColor(COLOR_WINDOW));
    return dark ? reinterpret_cast<LRESULT>(m_darkBrush)
                : reinterpret_cast<LRESULT>(::GetSysColorBrush(COLOR_WINDOW));
}

LRESULT CFilterBar::OnButtonCustomDraw(LPNMHDR pnmh)
{
    if (static_cast<int>(pnmh->idFrom) != IDC_QUICKFILTER_CLEAR || !ThemeManager::Get().IsDark())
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
    COLORREF face = pressed ? RGB(40, 40, 40) : hot ? RGB(65, 65, 65) : RGB(51, 51, 51);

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
    dc.SetTextColor(Colors::Text());
    dc.DrawText(text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    if (pcd->uItemState & CDIS_FOCUS)
    {
        CRect focusRc(rc);
        focusRc.DeflateRect(3, 3);
        ::DrawFocusRect(pcd->hdc, &focusRc);
    }

    return CDRF_SKIPDEFAULT;
}

void CFilterBar::OnTextChanged(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/)
{
    if (m_suppressNotify)
        return;

    UpdateErrorIndicator();

    if (m_regexError)
    {
        // Invalid regex: cancel debounce timer, keep last valid cache
        KillTimer(kDebounceTimerId);
        return;
    }

    // Start/restart debounce timer
    KillTimer(kDebounceTimerId);
    SetTimer(kDebounceTimerId, kDebounceMs, nullptr);
}

void CFilterBar::OnTimer(UINT_PTR nIDEvent)
{
    if (nIDEvent == kDebounceTimerId)
    {
        KillTimer(kDebounceTimerId);
        NotifyNow();
    }
}

void CFilterBar::OnCheckboxChanged(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/)
{
    if (m_suppressNotify)
        return;
    // Immediate application for checkbox clicks (no debounce)
    if (!m_regexError)
        NotifyNow();
}

void CFilterBar::OnTrackStop(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/)
{
    if (m_suppressNotify)
        return;

    // Track and Stop are mutually exclusive
    m_suppressNotify = true;
    if (wID == IDC_QUICKFILTER_TRACK && IsDlgButtonChecked(IDC_QUICKFILTER_TRACK) == BST_CHECKED)
        CheckDlgButton(IDC_QUICKFILTER_STOP, BST_UNCHECKED);
    else if (wID == IDC_QUICKFILTER_STOP && IsDlgButtonChecked(IDC_QUICKFILTER_STOP) == BST_CHECKED)
        CheckDlgButton(IDC_QUICKFILTER_TRACK, BST_UNCHECKED);
    m_suppressNotify = false;

    if (!m_regexError)
        NotifyNow();
}

void CFilterBar::OnClear(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/)
{
    KillTimer(kDebounceTimerId);
    SetState(QuickFilterState{});
    NotifyNow();  // immediate — field is now empty, always valid
}

void CFilterBar::NotifyNow()
{
    m_mainFrame.OnQuickFilterChanged();
}

} // namespace debugviewpp
} // namespace fusion
