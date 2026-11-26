// application/DebugViewpp/DarkModeCompatibility.cpp
#include "DarkModeCompatibility.h"
#include <uxtheme.h>
#include <dwmapi.h>  // DwmSetWindowAttribute — sans cet include, ne compile pas
#include <cstdlib>   // _wtoi

namespace fusion {
namespace debugviewpp {

DWORD DarkModeCompatibility::ReadWindowsBuildNumber() const
{
    DWORD build = 0;
    HKEY hKey;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
        L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
        0, KEY_READ, &hKey) == ERROR_SUCCESS)
    {
        WCHAR buf[32] = {};
        DWORD size = sizeof(buf);
        if (RegQueryValueExW(hKey, L"CurrentBuildNumber", nullptr,
            nullptr, reinterpret_cast<LPBYTE>(buf), &size) == ERROR_SUCCESS)
            build = static_cast<DWORD>(_wtoi(buf));
        RegCloseKey(hKey);
    }
    return build;
}

namespace {

// Famille d'API privée par plage de build — AUCUNE borne ouverte. Un build hors de
// toute plage explicitement validée retourne None (invariant 5 : aucun appel privé
// sur un build inconnu). Etendre une plage existante ou en ajouter une nouvelle est
// une décision délibérée future, jamais un effet de bord d'un `>=` non borné (P0 de
// la 2e revue : l'ancien code appelait l'ordinal 135 sur TOUT build >= 18362, y
// compris tous les builds Windows non encore sortis au moment de ce plan).
enum class PrivateApiFamily : std::uint8_t { None, Family1809, Family1903Plus };

PrivateApiFamily SelectPrivateApiFamily(DWORD build) noexcept
{
    // 1809 : AllowDarkModeForApp(BOOL) sur l'ordinal 135
    if (build >= 17763 && build < 18362) return PrivateApiFamily::Family1809;
    // 1903 et au-delà : SetPreferredAppMode(int) sur l'ordinal 135. Les ordinaux 133/135
    // sont stables au niveau ABI depuis Windows 10 1903 jusqu'aux builds Windows 11 actuels
    // (aucun changement de comportement connu sur toute cette plage). La borne haute 29999
    // reste volontairement finie pour respecter l'invariant 5 (aucun appel privé sur un
    // build futur non testé) : ce n'est pas une incompatibilité connue au-delà, juste
    // l'absence de validation. Si un build dépasse cette borne, étendre la plage ici après
    // vérification plutôt que de la rendre non bornée.
    if (build >= 18362 && build <= 29999) return PrivateApiFamily::Family1903Plus;
    return PrivateApiFamily::None;
}

} // namespace

void DarkModeCompatibility::LoadPrivateFunctions()
{
    PrivateApiFamily family = SelectPrivateApiFamily(m_buildNumber);
    if (family == PrivateApiFamily::None) return; // build inconnu → aucun appel privé

    // LoadLibraryExW (pas GetModuleHandleW) : uxtheme.dll n'est charge que
    // paresseusement par Windows au premier paint theme/OpenThemeData, il n'est
    // pas garanti d'etre deja charge a ce stade. Jamais liberee (leak volontaire,
    // pratique courante pour ces shims) pour garder les pointeurs de fonctions valides.
    HMODULE hUxtheme = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!hUxtheme) return;

    m_fnAllowDarkModeForWindow = reinterpret_cast<FnAllowDarkModeForWindow>(
        GetProcAddress(hUxtheme, MAKEINTRESOURCEA(133)));
    m_fnFlushMenuThemes = reinterpret_cast<FnFlushMenuThemes>(
        GetProcAddress(hUxtheme, MAKEINTRESOURCEA(136)));

    if (family == PrivateApiFamily::Family1903Plus)
    {
        m_fnSetPreferredAppMode = reinterpret_cast<FnSetPreferredAppMode>(
            GetProcAddress(hUxtheme, MAKEINTRESOURCEA(135)));
    }
    else // Family1809
    {
        m_fnAllowDarkModeForApp = reinterpret_cast<FnAllowDarkModeForApp>(
            GetProcAddress(hUxtheme, MAKEINTRESOURCEA(135)));
    }
}

DarkModeCapabilities DarkModeCompatibility::InitializeProcess(NativeProcessMode mode)
{
    m_buildNumber = ReadWindowsBuildNumber();
    LoadPrivateFunctions();

    m_caps.privateProcessMode = (m_fnSetPreferredAppMode || m_fnAllowDarkModeForApp);
    m_caps.privateWindowMode  = (m_fnAllowDarkModeForWindow != nullptr);
    // Même plage validée que Family1903Plus dans SelectPrivateApiFamily — invariant 5 :
    // un build Windows inconnu (hors plage) ne doit recevoir aucun appel privé.
    m_caps.nativeControlThemes = (m_buildNumber >= 17763 && m_buildNumber <= 29999);
    // DWMWA attr 20 officiel et documenté : garanti par Microsoft sur tout Win11 22000+
    // à venir — contrairement aux ordinaux/chaînes privés ci-dessus, volontairement non borné.
    m_caps.officialDwm = (m_buildNumber >= 22000);

    UpdateProcessMode(mode);
    return m_caps;
}

void DarkModeCompatibility::UpdateProcessMode(NativeProcessMode mode)
{
    // Valeurs de l'enum prive PreferredAppMode (uxtheme.dll) : Default=0, AllowDark=1,
    // ForceDark=2 (sauf en contraste eleve, voir ResolveNativeProcessMode), ForceLight=3.
    int appMode = 0;
    if (mode == NativeProcessMode::AllowDark) appMode = 1;
    else if (mode == NativeProcessMode::ForceDark) appMode = 2;
    else if (mode == NativeProcessMode::ForceLight) appMode = 3;
    if (m_fnSetPreferredAppMode) m_fnSetPreferredAppMode(appMode);
    // L'API 1809 (AllowDarkModeForApp) n'a pas d'equivalent ForceLight distinct —
    // FALSE (desactive completement le dark mode) est l'approximation la plus proche,
    // coherente avec la reference StackOverflow 76573219 pour ce meme cas (build < 18362).
    bool allowDark = (mode == NativeProcessMode::AllowDark || mode == NativeProcessMode::ForceDark);
    if (m_fnAllowDarkModeForApp) m_fnAllowDarkModeForApp(allowDark ? TRUE : FALSE);
}

void DarkModeCompatibility::SetTitleBarDark(HWND hwnd, bool enabled)
{
    if (!hwnd || !IsWindow(hwnd)) return;
    BOOL val = enabled ? TRUE : FALSE;
    // Attr 20 (officiel Win11) — puis attr 19 (non documenté Win10) en fallback symétrique
    if (FAILED(DwmSetWindowAttribute(hwnd, 20, &val, sizeof(val))))
        DwmSetWindowAttribute(hwnd, 19, &val, sizeof(val));
    // Échec non fatal
}

void DarkModeCompatibility::ApplyToControl(HWND hwnd, NativeControlRole role, ThemeKind kind)
{
    if (!hwnd || !IsWindow(hwnd)) return;

    bool dark = (kind == ThemeKind::Dark);

    // AllowDarkModeForWindow — rôles qui le supportent. Toolbar (m_cmdBar) est la
    // fenetre proprietaire des popups TrackPopupMenuEx (atlctrlw.h:2761) : ce flag
    // controle si SES popups deroulants peuvent rendre en sombre. Volontairement PAS
    // ajoute au switch SetWindowTheme plus bas : la CommandBar a deja son propre
    // rendu personnalise (Task 7, CDarkCommandBarCtrl::OnParentCustomDraw) — lui
    // appliquer "DarkMode_Explorer" risquerait d'interferer avec ce rendu deja
    // fonctionnel, sans rapport avec le probleme des popups.
    if (m_fnAllowDarkModeForWindow &&
        (role == NativeControlRole::ListView || role == NativeControlRole::Header ||
         role == NativeControlRole::Edit || role == NativeControlRole::Button ||
         role == NativeControlRole::StatusBar || role == NativeControlRole::Toolbar))
    {
        m_fnAllowDarkModeForWindow(hwnd, dark ? TRUE : FALSE);
    }

    // Rôles pris en charge par SetWindowTheme — filtré ici, avant tout appel,
    // quel que soit l'état dark/capability (Toolbar en particulier ne doit
    // jamais le recevoir, voir commentaire ci-dessus : auparavant ce filtre ne
    // s'appliquait qu'en mode Dark+capable, laissant passer un appel
    // inconditionnel en mode Light).
    switch (role)
    {
    case NativeControlRole::ListView:
    case NativeControlRole::Header:
    case NativeControlRole::Edit:
    case NativeControlRole::Button:
    case NativeControlRole::StatusBar:
        break;
    default:
        return;
    }

    // SetWindowTheme par rôle
    LPCWSTR themeName = nullptr;
    if (dark && m_caps.nativeControlThemes)
        themeName = L"DarkMode_Explorer";

    // En mode clair, themeName reste nullptr : SetWindowTheme retire
    // l'association précédemment appliquée.
    SetWindowTheme(hwnd, themeName, nullptr);
}

void DarkModeCompatibility::RefreshMenus()
{
    if (m_fnFlushMenuThemes)
        m_fnFlushMenuThemes();
}

} // namespace debugviewpp
} // namespace fusion
