// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#include <algorithm>
#include <regex>
#include <string>
#include <vector>
#include "resource.h"
#include "MainFrame.h"
#include "FilterBar.h"
#include "DialogDpi.h"
#include "CobaltFusion/Str.h"
#include "DebugViewppLib/Regex.h"

namespace fusion {
namespace debugviewpp {

CFilterBar::CFilterBar(CMainFrame& mainFrame) :
    m_mainFrame(mainFrame)
{
    SetLightBackground(COLOR_WINDOW); // its light background was always the window color
}

BOOL CFilterBar::PreTranslateMessage(MSG* pMsg)
{
    // Escape must not close/destroy the permanent bar
    if (pMsg->message == WM_KEYDOWN && pMsg->wParam == VK_ESCAPE)
        return FALSE;

    const auto keys = m_history.TrackMessage(*pMsg);
    if (keys.clickToOpen)
    {
        m_history.RequestOpen();
        SetTimer(kListTimerId, kListMs, nullptr);
    }
    if (keys.enterWithoutChoice)
    {
        // Enter applies the filter at once and keeps it in the history (with an entry chosen in the list, the combo does it)
        m_history.CloseList();
        KillTimer(kDebounceTimerId);
        KillTimer(kSuggestTimerId);
        UpdateErrorIndicator();
        if (!m_regexError)
        {
            m_history.Remember();
            NotifyNow();
        }
        return TRUE;
    }
    return IsDialogMessage(pMsg);
}

BOOL CFilterBar::OnInitDialog(CWindow /*wndFocus*/, LPARAM /*lInitParam*/)
{
    // Sans gripper : bande ReBar de taille fixe (LockBands(true) dans OnCreate), le
    // grip de redimensionnement (SCROLLBAR 17x17 dans le coin) n'a aucune utilite et
    // reste toujours gris classique, jamais affecte par le theme sombre.
    DlgResize_Init(false);

    m_history.Attach(GetDlgItem(IDC_QUICKFILTER_TEXT));

    CMessageLoop* pLoop = _Module.GetMessageLoop();
    ATLASSERT(pLoop != nullptr);
    pLoop->AddMessageFilter(this);

    return TRUE;
}

void CFilterBar::OnDestroy()
{
    KillTimer(kDebounceTimerId);
    KillTimer(kSuggestTimerId);
    KillTimer(kListTimerId);

    if (m_errorBrush)
    {
        DeleteObject(m_errorBrush);
        m_errorBrush = nullptr;
    }

    CMessageLoop* pLoop = _Module.GetMessageLoop();
    if (pLoop != nullptr)
        pLoop->RemoveMessageFilter(this);
}

void CFilterBar::OnDpiChanged(UINT oldDpi, UINT newDpi)
{
    RescaleDialogForDpi(*this, m_font, oldDpi, newDpi);
}

void CFilterBar::OnThemeApplied()
{
    if (m_errorBrush)
    {
        DeleteObject(m_errorBrush);
    }
    m_errorBrush = CreateSolidBrush(Colors::RegexErrorBackground());
    // Note : le carre de la case a cocher (glyphe BP_CHECKBOX) est dessine par le
    // style visuel, pas par WM_CTLCOLORBTN/STATIC — fond gris clair natif Windows 11
    // meme en Light. Desactiver le style visuel (SetWindowTheme(hwnd, L"", L"")) fait
    // regresser TOUTE la case vers le rendu classique pre-Windows 11 (essaye et
    // rejete : la case perd sa forme/coche modernes, pas seulement son fond) — accepte
    // comme rendu OS natif plutot que de risquer un owner-draw fragile.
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
        ::InvalidateRect(m_history.Edit(), nullptr, TRUE);
}

LRESULT CFilterBar::OnCtlColorEdit(UINT /*uMsg*/, WPARAM wParam, LPARAM lParam)
{
    HWND hCtrl = reinterpret_cast<HWND>(lParam);

    // regex error: m_errorBrush is created by OnThemeApplied, which runs from WM_INITDIALOG on
    if (m_regexError && m_errorBrush && hCtrl == m_history.Edit())
    {
        CDCHandle dc(reinterpret_cast<HDC>(wParam));
        dc.SetTextColor(Colors::RegexErrorText());
        dc.SetBkColor(Colors::RegexErrorBackground());
        return reinterpret_cast<LRESULT>(m_errorBrush);
    }

    SetMsgHandled(FALSE); // the common handling of CDarkDialogImpl
    return 0;
}

void CFilterBar::OnTextChanged(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/)
{
    if (m_suppressNotify || m_history.IsUpdating())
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

    // the list follows what is typed (not what Up/Down show)
    if (!m_history.ArrowNavigation())
    {
        KillTimer(kSuggestTimerId);
        SetTimer(kSuggestTimerId, kSuggestMs, nullptr);
    }
}

void CFilterBar::OnSuggestionChosen(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/)
{
    if (!m_history.ChooseSuggestion())
        return;
    KillTimer(kSuggestTimerId);
    KillTimer(kDebounceTimerId);
    UpdateErrorIndicator();
    if (!m_regexError)
    {
        m_history.Remember();
        NotifyNow();
    }
}

void CFilterBar::OnTextKillFocus(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/)
{
    KillTimer(kSuggestTimerId);
    if (!m_regexError)
        m_history.Remember();
}

void CFilterBar::OnTimer(UINT_PTR nIDEvent)
{
    if (nIDEvent == kDebounceTimerId)
    {
        KillTimer(kDebounceTimerId);
        NotifyNow();
    }
    else if (nIDEvent == kListTimerId)
    {
        KillTimer(kListTimerId);
        m_history.ApplyPendingList();
    }
    else if (nIDEvent == kSuggestTimerId)
    {
        KillTimer(kSuggestTimerId);
        m_history.ShowSuggestions();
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
