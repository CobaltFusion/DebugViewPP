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
    // Ne jamais utiliser ForceDark(2) au niveau process — risque d'assombrir les
    // elements HighContrast. En dehors de HighContrast, AllowDark uniformement : le
    // controle fin Light/Dark par fenetre se fait exclusivement via
    // AllowDarkModeForWindow (DarkModeCompatibility::ApplyToControl), pas via ce mode
    // processus — ForceLight n'a plus besoin d'un cas special ici depuis que la
    // CommandBar (popups menu) est correctement opt-in/opt-out par fenetre (Task 10).
    if (env.highContrast) return NativeProcessMode::Default;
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

ThemeRefreshDecision ResolveThemeRefresh(ThemeOverride pref, ThemeKind currentKind,
    const ThemeEnvironment& env, ThemeRefreshReason reasons) noexcept
{
    ThemeKind newKind = ResolveThemeKind(pref, env);
    NativeProcessMode newMode = ResolveNativeProcessMode(pref, env);

    bool needsPalette = (newKind != currentKind)
        || HasFlag(reasons, ThemeRefreshReason::SystemColorsChanged)
        || HasFlag(reasons, ThemeRefreshReason::HighContrastChanged)
        || HasFlag(reasons, ThemeRefreshReason::Initialization);

    return { newKind, newMode, needsPalette };
}

} // namespace debugviewpp
} // namespace fusion
