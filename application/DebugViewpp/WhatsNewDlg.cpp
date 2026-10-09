// (C) Copyright Intrasec 2026.
#include "WhatsNewDlg.h"
#include "DebugViewppLib/Colors.h"
#include <sstream>

namespace fusion {
namespace debugviewpp {

// ── Helpers RTF ──────────────────────────────────────────────────────────────

std::string CWhatsNewDlg::EscapeRtf(const std::wstring& s)
{
    std::string result;
    for (wchar_t c : s)
    {
        if (c == L'\\')      result += "\\\\";
        else if (c == L'{')  result += "\\{";
        else if (c == L'}')  result += "\\}";
        else if (c < 128)    result += static_cast<char>(c);
        else
        {
            // \uc1\uN? : 1 char de fallback ANSI (le '?') est consomme par le
            // parser RTF et non rendu — le lecteur Unicode affiche le vrai caractere
            int code = static_cast<int>(c);
            if (code > 32767) code -= 65536;
            result += "\\uc1\\u" + std::to_string(code) + "?";
        }
    }
    return result;
}

std::string CWhatsNewDlg::InlineRtf(const std::wstring& text)
{
    std::string result;
    size_t i = 0;
    while (i < text.size())
    {
        // **gras**
        if (i + 1 < text.size() && text[i] == L'*' && text[i+1] == L'*')
        {
            size_t end = text.find(L"**", i + 2);
            if (end != std::wstring::npos)
            {
                result += "\\b " + EscapeRtf(text.substr(i + 2, end - i - 2)) + "\\b0 ";
                i = end + 2;
                continue;
            }
        }
        // `code`
        else if (text[i] == L'`')
        {
            size_t end = text.find(L'`', i + 1);
            if (end != std::wstring::npos)
            {
                result += "{\\f1\\fs18 " + EscapeRtf(text.substr(i + 1, end - i - 1)) + "}";
                i = end + 1;
                continue;
            }
        }
        wchar_t ch[2] = { text[i], 0 };
        result += EscapeRtf(ch);
        ++i;
    }
    return result;
}

std::string CWhatsNewDlg::MdToRtf(const std::wstring& md, bool dark)
{
    // En-tete RTF : Segoe UI 9pt (fs18), Courier New pour code
    // \widowctrl desactive le controle orpheline/veuve qui est couteux
    //
    // Couleurs explicites (cf1/cf2) plutot que de compter sur l'entree "auto" (cf0,
    // premiere entree vide du colortbl) : sur fond sombre, l'auto du RichEdit reste
    // noir/texte systeme par defaut, illisible sur Colors::ChromeBackground().
    COLORREF headingColor = dark ? RGB(140, 170, 255) : RGB(50, 50, 180);
    COLORREF bodyColor = dark ? RGB(220, 220, 220) : RGB(0, 0, 0);
    auto colorEntry = [](COLORREF c) {
        return "\\red" + std::to_string(GetRValue(c)) +
               "\\green" + std::to_string(GetGValue(c)) +
               "\\blue" + std::to_string(GetBValue(c)) + ";";
    };
    std::string rtf =
        "{\\rtf1\\ansi\\ansicpg1252\\deff0\n"
        "{\\fonttbl{\\f0\\fswiss\\fcharset0 Segoe UI;}{\\f1\\fmodern\\fcharset0 Courier New;}}\n"
        "{\\colortbl ;" + colorEntry(headingColor) + colorEntry(bodyColor) + "}\n"
        "\\f0\\fs18\\cf2\\ql\n";  // 9pt, pas de \widowctrl (lent)

    // Etat de style courant pour minimiser les \pard inutiles
    enum class Style { Normal, H1, H2, H3, Bullet, Table };
    Style cur = Style::Normal;

    auto applyStyle = [&](Style s) {
        cur = s;
        switch (s) {
        case Style::H1:     rtf += "\\pard\\fs22\\cf1\\b ";    break;
        case Style::H2:     rtf += "\\pard\\fs20\\cf2\\b ";    break;
        case Style::H3:     rtf += "\\pard\\fs18\\cf2\\b ";    break;
        case Style::Bullet: rtf += "\\pard\\li360\\fi-200\\cf2 "; break;
        case Style::Table:  rtf += "\\pard\\li280\\f1\\fs16\\cf2 "; break;
        default:            rtf += "\\pard\\fs18\\cf2 ";       break;
        }
    };

    std::wistringstream stream(md);
    std::wstring line;
    while (std::getline(stream, line))
    {
        if (!line.empty() && line.back() == L'\r') line.pop_back();

        if (!line.starts_with(L"##") && line.starts_with(L"# "))
        {
            applyStyle(Style::H1);
            rtf += EscapeRtf(line.substr(2)) + "\\b0\\cf2\\par\n";
        }
        else if (line.starts_with(L"## "))
        {
            applyStyle(Style::H2);
            rtf += EscapeRtf(line.substr(3)) + "\\b0\\par\n";
        }
        else if (line.starts_with(L"### "))
        {
            applyStyle(Style::H3);
            rtf += EscapeRtf(line.substr(4)) + "\\b0\\par\n";
        }
        else if (line.starts_with(L"- "))
        {
            applyStyle(Style::Bullet);
            rtf += "\\bullet\\tab " + InlineRtf(line.substr(2)) + "\\par\n";
        }
        else if (!line.empty() && line[0] == L'|')
        {
            // Ignorer les lignes separateur |---|---|
            bool isSep = true;
            for (wchar_t c : line)
                if (c != L'|' && c != L'-' && c != L' ' && c != L':') { isSep = false; break; }
            if (!isSep)
            {
                applyStyle(Style::Table);
                rtf += EscapeRtf(line) + "\\f0\\fs18\\par\n";
                cur = Style::Normal; // force reset apres tableau
            }
        }
        else if (line == L"---" || line.empty())
        {
            applyStyle(Style::Normal);
            rtf += "\\par\n";
        }
        else
        {
            applyStyle(Style::Normal);
            rtf += InlineRtf(line) + "\\par\n";
        }
    }

    rtf += "}";
    return rtf;
}

// ── Dialog ───────────────────────────────────────────────────────────────────

namespace {
const wchar_t* WhatsNewRegistryPath = L"Software\\Cobalt Fusion\\DebugView++\\WhatsNew";
}

BOOL CWhatsNewDlg::OnInitDialog(CWindow /*wndFocus*/, LPARAM /*lInitParam*/)
{
    DlgResize_Init(false, true);

    // Restaurer la taille sauvegardee (la boite reste centree sur le parent)
    {
        CRegKey reg;
        DWORD width = 0;
        DWORD height = 0;
        if (reg.Open(HKEY_CURRENT_USER, WhatsNewRegistryPath, KEY_READ) == ERROR_SUCCESS &&
            reg.QueryDWORDValue(L"Width", width) == ERROR_SUCCESS &&
            reg.QueryDWORDValue(L"Height", height) == ERROR_SUCCESS &&
            width > 0 && height > 0)
        {
            SetWindowPos(nullptr, 0, 0, static_cast<int>(width), static_cast<int>(height), SWP_NOMOVE | SWP_NOZORDER);
        }
    }

    m_richEdit.Attach(GetDlgItem(IDC_WHATSNEW_RICHEDIT));
    RefreshThemeResources();

    // Charger le CHANGELOG depuis la ressource RCDATA — version FR si la langue
    // d'affichage Windows de l'utilisateur est le francais, EN sinon.
    bool systemFrench = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_FRENCH;
    HRSRC hRes = FindResource(
        _AtlBaseModule.GetResourceInstance(),
        MAKEINTRESOURCE(systemFrench ? IDR_CHANGELOG : IDR_CHANGELOG_EN), RT_RCDATA);

    if (hRes)
    {
        HGLOBAL hGlobal = LoadResource(_AtlBaseModule.GetResourceInstance(), hRes);
        const char* pData = static_cast<const char*>(LockResource(hGlobal));
        DWORD dwSize = SizeofResource(_AtlBaseModule.GetResourceInstance(), hRes);

        // hGlobal/pData peuvent etre nuls si la ressource est manquante/corrompue
        // (ex: strippee par l'etape de packing UPX en post-build)
        if (hGlobal && pData && dwSize > 0)
        {
            // UTF-8 → wstring
            int wlen = MultiByteToWideChar(CP_UTF8, 0, pData, static_cast<int>(dwSize), nullptr, 0);
            std::wstring wmd(wlen, L'\0');
            MultiByteToWideChar(CP_UTF8, 0, pData, static_cast<int>(dwSize), wmd.data(), wlen);

            // Markdown → RTF
            std::string rtf = MdToRtf(wmd, ThemeManager::Get().IsDark());

            // Injecter dans le RichEdit ({ST_DEFAULT, CP_ACP} = auto-detect RTF)
            SETTEXTEX stx = { ST_DEFAULT, CP_ACP };
            m_richEdit.SendMessage(EM_SETTEXTEX, reinterpret_cast<WPARAM>(&stx),
                reinterpret_cast<LPARAM>(rtf.c_str()));

            // EM_SETTEXTEX laisse le caret en fin de texte (scroll vers le bas) ;
            // on le replace au debut pour un affichage aligne en haut, sans selection
            m_richEdit.SetSel(0, 0);
            m_richEdit.SendMessage(EM_SCROLLCARET, 0, 0);
        }
    }

    // Le focus par defaut irait au RichEdit (premier WS_TABSTOP), montrant un
    // caret/une selection dans un champ en lecture seule : on le met sur "Fermer"
    GetDlgItem(IDOK).SetFocus();

    CenterWindow(GetParent());
    return FALSE;
}

void CWhatsNewDlg::OnSize(UINT /*nType*/, CSize size)
{
    if (size.cx <= 0 || size.cy <= 0)
        return;

    // Applique la DLGRESIZE_MAP (redimensionne le RichEdit, ancre le bouton en bas)
    DlgResize_UpdateLayout(size.cx, size.cy);

    // Le bouton "Fermer" doit rester centre horizontalement, ce que WTL ne
    // sait pas exprimer via un flag DLGRESIZE_CONTROL
    CWindow btn = GetDlgItem(IDOK);
    if (btn.IsWindow())
    {
        CRect btnRect;
        btn.GetWindowRect(&btnRect);
        ScreenToClient(&btnRect);
        int newX = (size.cx - btnRect.Width()) / 2;
        btn.SetWindowPos(nullptr, newX, btnRect.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
    }
}

void CWhatsNewDlg::OnCloseCmd(UINT /*uNotifyCode*/, int nID, CWindow /*wndCtl*/)
{
    CRect rect;
    GetWindowRect(&rect);
    CRegKey reg;
    if (reg.Create(HKEY_CURRENT_USER, WhatsNewRegistryPath) == ERROR_SUCCESS)
    {
        reg.SetDWORDValue(L"Width", rect.Width());
        reg.SetDWORDValue(L"Height", rect.Height());
    }

    EndDialog(nID);
}

void CWhatsNewDlg::OnDestroy()
{
    if (m_darkBrush)
    {
        DeleteObject(m_darkBrush);
        m_darkBrush = nullptr;
    }
}

void CWhatsNewDlg::RecreateThemeBrush()
{
    if (m_darkBrush) { DeleteObject(m_darkBrush); m_darkBrush = nullptr; }
    if (IsWindow())
        m_darkBrush = CreateSolidBrush(Colors::ChromeBackground());
}

void CWhatsNewDlg::RefreshThemeResources()
{
    RecreateThemeBrush();
    ThemeKind kind = ThemeManager::Get().Kind();
    bool dark = (kind == ThemeKind::Dark);

    ThemeManager::Get().Compat().SetTitleBarDark(m_hWnd, dark);

    if (m_richEdit.IsWindow())
    {
        m_richEdit.SendMessage(EM_SETBKGNDCOLOR, FALSE,
            static_cast<LPARAM>(dark ? Colors::ChromeBackground() : ::GetSysColor(COLOR_WINDOW)));
        // NativeControlRole::Edit : AllowDarkModeForWindow + SetWindowTheme("DarkMode_Explorer")
        // theme la scrollbar verticale. Pas de WS_BORDER sur ce controle (retire du template
        // IDD_WHATSNEW) : DarkMode_Explorer dessinerait sa bordure en blanc quasi pur sinon
        // (meme defaut que IDC_TEXT dans FindDlg) — un override SetWindowTheme("","") apres
        // coup desactiverait ce meme theme et annulerait la scrollbar sombre avec, donc pas
        // de bordure du tout ici plutot que ce compromis : fond richedit == fond dialogue
        // (ligne ci-dessus) dans les deux themes, l'absence de bordure ne cree aucune coupure
        // visible.
        ThemeManager::Get().Compat().ApplyToControl(m_richEdit.m_hWnd, NativeControlRole::Edit, kind);
    }

    HWND hBtn = GetDlgItem(IDOK);
    if (::IsWindow(hBtn))
        ThemeManager::Get().Compat().ApplyToControl(hBtn, NativeControlRole::Button, kind);

    Invalidate();
}

BOOL CWhatsNewDlg::OnEraseBkgnd(CDCHandle dc)
{
    CRect rc;
    GetClientRect(&rc);
    if (ThemeManager::Get().IsDark() && m_darkBrush)
    {
        dc.FillRect(&rc, m_darkBrush);
    }
    else
    {
        dc.FillSolidRect(&rc, ::GetSysColor(COLOR_WINDOW));
    }
    return TRUE;
}

LRESULT CWhatsNewDlg::OnButtonCustomDraw(LPNMHDR pnmh)
{
    if (static_cast<int>(pnmh->idFrom) != IDOK || !ThemeManager::Get().IsDark())
    {
        SetMsgHandled(FALSE);
        return CDRF_DODEFAULT;
    }

    LPNMCUSTOMDRAW pcd = reinterpret_cast<LPNMCUSTOMDRAW>(pnmh);
    if (pcd->dwDrawStage != CDDS_PREPAINT)
        return CDRF_DODEFAULT;

    // Peinture complete du bouton : DarkMode_Explorer seul (SetWindowTheme, sans
    // owner-draw) laisse un fond sombre correct mais dessine sa bordure en blanc
    // quasi pur — meme defaut que FindDlg/FilterBar sur ce theme prive.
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

} // namespace debugviewpp
} // namespace fusion
