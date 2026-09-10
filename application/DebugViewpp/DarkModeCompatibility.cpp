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
    // 1903 jusqu'à Windows 11 24H2 (26100) : SetPreferredAppMode(int) sur l'ordinal 135.
    // Cette plage haute est un choix explicite, pas un oubli : si un build Windows plus
    // récent doit être supporté, ajouter une plage validée ici plutôt que d'élargir celle-ci.
    if (build >= 18362 && build <= 26100) return PrivateApiFamily::Family1903Plus;
    return PrivateApiFamily::None;
}

} // namespace

void DarkModeCompatibility::LoadPrivateFunctions()
{
    PrivateApiFamily family = SelectPrivateApiFamily(m_buildNumber);
    if (family == PrivateApiFamily::None) return; // build inconnu → aucun appel privé

    HMODULE hUxtheme = GetModuleHandleW(L"uxtheme.dll");
    if (!hUxtheme) return;

    m_fnAllowDarkModeForWindow = reinterpret_cast<FnAllowDarkModeForWindow>(
        GetProcAddress(hUxtheme, MAKEINTRESOURCEA(133)));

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
    m_caps.nativeControlThemes = (m_buildNumber >= 17763 && m_buildNumber <= 26100);
    // DWMWA attr 20 officiel et documenté : garanti par Microsoft sur tout Win11 22000+
    // à venir — contrairement aux ordinaux/chaînes privés ci-dessus, volontairement non borné.
    m_caps.officialDwm = (m_buildNumber >= 22000);

    UpdateProcessMode(mode);
    return m_caps;
}

void DarkModeCompatibility::UpdateProcessMode(NativeProcessMode mode)
{
    bool allowDark = (mode == NativeProcessMode::AllowDark);
    if (m_fnSetPreferredAppMode) m_fnSetPreferredAppMode(allowDark ? 1 : 0);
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

    // AllowDarkModeForWindow — rôles qui le supportent
    if (m_fnAllowDarkModeForWindow &&
        (role == NativeControlRole::ListView || role == NativeControlRole::Header ||
         role == NativeControlRole::Edit))
    {
        m_fnAllowDarkModeForWindow(hwnd, dark ? TRUE : FALSE);
    }

    // SetWindowTheme par rôle
    LPCWSTR themeName = nullptr;
    if (dark && m_caps.nativeControlThemes)
    {
        switch (role)
        {
        case NativeControlRole::ListView:
        case NativeControlRole::Header:
        case NativeControlRole::Edit:
            themeName = L"DarkMode_Explorer";
            break;
        default:
            // Rôles non supportés restent au thème par défaut
            return;
        }
    }
    // nullptr en clair ou rôle non supporté = restauration du thème par défaut
    SetWindowTheme(hwnd, themeName, nullptr);
}

} // namespace debugviewpp
} // namespace fusion
