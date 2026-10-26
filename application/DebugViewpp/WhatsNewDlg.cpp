// (C) Copyright Intrasec 2026.
#include "WhatsNewDlg.h"
#include "Win32/Win32Lib.h"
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
            // the size is in pixels at the DPI of the window when it was saved (not saved by older versions: as it is)
            DWORD savedDpi = 0;
            reg.QueryDWORDValue(L"Dpi", savedDpi);
            const UINT dpi = Win32::GetDpiForWindow(*this);
            SetWindowPos(nullptr, 0, 0, Win32::ScaleBetweenDpi(static_cast<int>(width), savedDpi, dpi), Win32::ScaleBetweenDpi(static_cast<int>(height), savedDpi, dpi), SWP_NOMOVE | SWP_NOZORDER);
        }
    }

    m_richEdit.Attach(GetDlgItem(IDC_WHATSNEW_RICHEDIT));
    OnThemeApplied(); // the rich edit was not attached yet when the mixin applied the theme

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

    ApplyZoom();

    // Le focus par defaut irait au RichEdit (premier WS_TABSTOP), montrant un
    // caret/une selection dans un champ en lecture seule : on le met sur "Fermer"
    GetDlgItem(IDOK).SetFocus();

    CenterWindow(GetParent());
    return FALSE;
}

// The rich edit draws its text (sizes in points of the RTF) with the DPI of the system, not the one of the monitor of the window:
// the zoom is the ratio of the two.
void CWhatsNewDlg::ApplyZoom()
{
    if (!m_richEdit.IsWindow())
        return;
    const UINT windowDpi = Win32::GetDpiForWindow(m_hWnd);
    const UINT systemDpi = Win32::GetDpiForWindow(nullptr);
    if (windowDpi == systemDpi)
        m_richEdit.SendMessage(EM_SETZOOM, 0, 0); // no zoom
    else
        m_richEdit.SendMessage(EM_SETZOOM, windowDpi, systemDpi);
}

void CWhatsNewDlg::OnDpiChanged(UINT /*dpiX*/, UINT /*dpiY*/, PRECT /*rect*/)
{
    SetMsgHandled(FALSE); // the system resizes the dialog
    ApplyZoom();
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
        reg.SetDWORDValue(L"Dpi", Win32::GetDpiForWindow(*this)); // the size is in pixels at this DPI
    }

    EndDialog(nID);
}

void CWhatsNewDlg::OnThemeApplied()
{
    CWindow richEdit(GetDlgItem(IDC_WHATSNEW_RICHEDIT)); // m_richEdit is attached after the first application
    if (richEdit.IsWindow())
    {
        const ThemeKind kind = ThemeManager::Get().Kind();
        richEdit.SendMessage(EM_SETBKGNDCOLOR, FALSE,
            static_cast<LPARAM>(kind == ThemeKind::Dark ? Colors::ChromeBackground() : ::GetSysColor(COLOR_WINDOW)));
        // NativeControlRole::Edit : AllowDarkModeForWindow + SetWindowTheme("DarkMode_Explorer")
        // theme la scrollbar verticale. Pas de WS_BORDER sur ce controle (retire du template
        // IDD_WHATSNEW) : DarkMode_Explorer dessinerait sa bordure en blanc quasi pur sinon
        // (meme defaut que IDC_TEXT dans FindDlg) — un override SetWindowTheme("","") apres
        // coup desactiverait ce meme theme et annulerait la scrollbar sombre avec, donc pas
        // de bordure du tout ici plutot que ce compromis : fond richedit == fond dialogue
        // dans les deux themes, l'absence de bordure ne cree aucune coupure visible.
        ThemeManager::Get().Compat().ApplyToControl(richEdit, NativeControlRole::Edit, kind);
    }
}

} // namespace debugviewpp
} // namespace fusion
