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
    // Ne jamais utiliser ForceDark(2) au niveau process — risque d'assombrir les menus
    // HighContrast et ForceLight → Default ; Auto et ForceDark → AllowDark
    if (env.highContrast)                    return NativeProcessMode::Default;
    if (pref == ThemeOverride::ForceLight)   return NativeProcessMode::Default;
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
