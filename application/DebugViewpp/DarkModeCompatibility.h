// application/DebugViewpp/DarkModeCompatibility.h
#pragma once
#include <windows.h>
#include <cstdint>
#include "DebugViewppLib/ThemePalette.h"  // ThemeKind
#include "ThemeState.h"                   // NativeProcessMode

namespace fusion {
namespace debugviewpp {

enum class NativeControlRole : std::uint8_t
{
    MainWindow, ListView, Header, Edit, Button,
    Toolbar, Rebar, Tab, StatusBar, Tooltip, Dialog
};

struct DarkModeCapabilities
{
    bool officialDwm        = false; // DWMWA attr 20 (Win11 22000+)
    bool privateProcessMode = false; // legacy dark-mode process toggle (private API)
    bool privateWindowMode  = false; // legacy dark-mode per-window toggle (private API)
    bool nativeControlThemes = false; // legacy dark visual style for native controls (private API)
};

class DarkModeCompatibility
{
public:
    // Appeler avant la création de CMainFrame (init processus)
    DarkModeCapabilities InitializeProcess(NativeProcessMode mode);

    // Mettre à jour le mode processus (ThemeOverride changé)
    void UpdateProcessMode(NativeProcessMode mode);

    // Barre de titre — best effort
    void SetTitleBarDark(HWND hwnd, bool enabled);

    // Contrôle par rôle — rôles non supportés restent au thème par défaut
    void ApplyToControl(HWND hwnd, NativeControlRole role, ThemeKind kind);

    // Force Windows a re-evaluer le theme deja mis en cache pour les menus deroulants
    // (popups TrackPopupMenuEx) apres un changement a chaud — sans cet appel, un popup
    // deja ouvert une fois reste fige au theme resolu lors de sa premiere ouverture,
    // meme apres AllowDarkModeForWindow sur sa fenetre proprietaire. Sans effet si
    // l'API privee (ordinal 136) n'est pas disponible sur ce build.
    void RefreshMenus();

    DarkModeCapabilities GetCapabilities() const { return m_caps; }

private:
    DWORD ReadWindowsBuildNumber() const;
    void LoadPrivateFunctions();

    DarkModeCapabilities m_caps;
    DWORD m_buildNumber = 0;

    // Pointeurs vers les APIs privees Win32 non documentees. Signatures alignees sur
    // l'ABI Win32 reelle (BOOL/int, pas bool/enum C++ — un mauvais type casserait l'appel).
    using FnAllowDarkModeForWindow = BOOL(WINAPI*)(HWND, BOOL);
    using FnSetPreferredAppMode    = int(WINAPI*)(int);
    using FnAllowDarkModeForApp    = void(WINAPI*)(BOOL); // 1809 uniquement
    using FnFlushMenuThemes        = void(WINAPI*)();     // ordinal 136
    FnAllowDarkModeForWindow m_fnAllowDarkModeForWindow = nullptr;
    FnSetPreferredAppMode    m_fnSetPreferredAppMode    = nullptr;
    FnAllowDarkModeForApp    m_fnAllowDarkModeForApp    = nullptr;
    FnFlushMenuThemes        m_fnFlushMenuThemes        = nullptr;
};

} // namespace debugviewpp
} // namespace fusion
