#include "ThemeState.h"

namespace fusion {
namespace debugviewpp {

ThemeKind ResolveThemeKind(ThemeOverride pref, const ThemeEnvironment& env) noexcept
{
    if (env.highContrast) return ThemeKind::HighContrast;
    if (pref == ThemeOverride::ForceDark)  return ThemeKind::Dark;
    if (pref == ThemeOverride::ForceLight) return ThemeKind::Light;
    return env.systemDark ? ThemeKind::Dark : ThemeKind::Light;
}

NativeProcessMode ResolveNativeProcessMode(ThemeOverride pref, const ThemeEnvironment& env) noexcept
{
    // Never ForceDark(2) in high contrast: it would darken the high contrast elements.
    if (env.highContrast) return NativeProcessMode::Default;
    // ForceDark: under AllowDark the popup menus (TrackPopupMenuEx) and the menu bar follow the system "app mode", so with a light
    // Windows and the Dark theme forced in the application they stayed white. Same mechanism as ForceLight below (the popups follow
    // the process mode, not AllowDarkModeForWindow).
    if (pref == ThemeOverride::ForceDark) return NativeProcessMode::ForceDark;
    // ForceLight : AllowDarkModeForWindow(FALSE) seul, sous AllowDark, ne suffit pas a
    // empecher un popup (TrackPopupMenuEx) de suivre un OS en Dark — confirme
    // empiriquement (popup reste dark meme apres un cycle explicite de theme) et par
    // un cas identique documente (StackOverflow 76573219, "context menus render dark
    // despite app always being light" — solution : SetPreferredAppMode(PreferredAppMode
    // ::ForceLight), pas AllowDark ni Default). Auto reste sur AllowDark,
    // le controle fin se faisant alors par fenetre via AllowDarkModeForWindow.
    if (pref == ThemeOverride::ForceLight) return NativeProcessMode::ForceLight;
    return NativeProcessMode::AllowDark;
}

ThemeOverride ParseThemeOverride(std::uint32_t rawValue) noexcept
{
    switch (rawValue)
    {
    case 1:  return ThemeOverride::ForceDark;
    case 2:  return ThemeOverride::ForceLight;
    default: return ThemeOverride::Auto;
    }
}

ThemeOverride ResolveStoredThemeOverride(std::optional<std::uint32_t> stored, std::optional<std::uint32_t> legacyDarkTheme) noexcept
{
    if (stored)
        return ParseThemeOverride(*stored);
    return legacyDarkTheme.value_or(0) != 0 ? ThemeOverride::ForceDark : ThemeOverride::Auto;
}

ThemeRefreshDecision ResolveThemeRefresh(ThemeOverride pref, ThemeKind currentKind,
    const ThemeEnvironment& env, ThemeRefreshReason reasons) noexcept
{
    ThemeKind newKind = ResolveThemeKind(pref, env);
    NativeProcessMode newMode = ResolveNativeProcessMode(pref, env);

    bool needsPalette = (newKind != currentKind)
        || HasFlag(reasons, ThemeRefreshReason::SystemColorsChanged)
        || HasFlag(reasons, ThemeRefreshReason::HighContrastChanged)
        || HasFlag(reasons, ThemeRefreshReason::Initialization)
        || HasFlag(reasons, ThemeRefreshReason::NativeThemeChanged);

    return { newKind, newMode, needsPalette };
}

} // namespace debugviewpp
} // namespace fusion
