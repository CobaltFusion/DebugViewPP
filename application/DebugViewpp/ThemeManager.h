// application/DebugViewpp/ThemeManager.h
#pragma once
#include "ThemeState.h"
#include "DarkModeCompatibility.h"
#include "ThemeMessages.h"
#include "ThemeWindowRegistry.h"
#include <cstdint>
#include <windows.h>

namespace fusion {
namespace debugviewpp {

// ThemeRefreshReason, HasFlag et ResolveThemeRefresh sont définis dans ThemeState.h —
// fonction pure partagée par RequestRefresh et ConsumeRefresh, testable sans HWND.

class ThemeManager
{
public:
    static ThemeManager& Get();

    // Appeler AVANT CMainFrame::Create — initialise le mode processus et la palette
    void InitializeBeforeMainWindowCreate(ThemeOverride loadedOverride);

    // Appeler dans OnCreate — attache le HWND, déclenche le premier refresh UI
    void Attach(HWND hwnd);

    // Appeler dans OnDestroy (pas OnClose) — annule le HWND et l'état pending
    void Detach(HWND hwnd);

    // Override utilisateur — ne touche pas au registre
    void SetOverride(ThemeOverride value);
    ThemeOverride GetOverride() const;

    // État mis en cache — ne lisent ni le registre ni les API système
    ThemeKind Kind() const;
    bool IsDark() const;
    bool IsHighContrast() const;

    // Ajoute les raisons au masque et poste WM_APP_THEME_REFRESH (si pas déjà en attente)
    void RequestRefresh(ThemeRefreshReason reasons);

    // Appele en debut de handler WM_APP_THEME_REFRESH — lit et vide les raisons
    // accumulees, resout le nouvel etat, reconstruit la palette si necessaire.
    // Renvoie false si rien de visible n'a change (ex. ActivationProbe sans aucun
    // changement d'environnement reel) : l'appelant peut alors sauter le refresh
    // complet des vues et le redraw, au lieu de tout reconstruire a chaque focus.
    bool ConsumeRefresh();

    DarkModeCompatibility& Compat() { return m_compat; }

    // The dialogs that follow a theme change at runtime (see CDarkDialogImpl). Thread UI only.
    void RegisterThemeWindow(HWND hwnd);
    void UnregisterThemeWindow(HWND hwnd);
    // Posts WM_APP_THEME_REFRESH_DIALOG to every registered window that still exists
    void BroadcastThemeRefresh();

private:
    ThemeManager() = default;
    ThemeManager(const ThemeManager&) = delete;
    ThemeManager& operator=(const ThemeManager&) = delete;

    ThemeEnvironment ReadEnvironment() const;

    ThemeOverride         m_preference     = ThemeOverride::Auto;
    ThemeEnvironment      m_environment    = {};
    ThemeKind             m_kind           = ThemeKind::Light;
    NativeProcessMode     m_processMode    = NativeProcessMode::Default;
    DarkModeCompatibility m_compat;
    HWND                  m_mainHwnd       = nullptr;
    bool                  m_pending        = false;
    ThemeRefreshReason    m_pendingReasons = ThemeRefreshReason::None;
    ThemeWindowRegistry   m_windows;
};

} // namespace debugviewpp
} // namespace fusion
