#pragma once
#include "DebugViewppLib/ThemePalette.h" // pour ThemeKind
#include <cstdint>

namespace fusion {
namespace debugviewpp {

enum class ThemeOverride : std::uint8_t { Auto = 0, ForceDark = 1, ForceLight = 2 };

enum class NativeProcessMode : std::uint8_t { Default, AllowDark };

struct ThemeEnvironment
{
    bool highContrast = false;
    bool systemDark   = false;
};

// Fonctions pures — aucune dépendance HWND, registre, GetSysColor
ThemeKind         ResolveThemeKind(ThemeOverride pref, const ThemeEnvironment& env) noexcept;
NativeProcessMode ResolveNativeProcessMode(ThemeOverride pref, const ThemeEnvironment& env) noexcept;
ThemeOverride     ParseThemeOverride(std::uint32_t rawValue) noexcept;

} // namespace debugviewpp
} // namespace fusion
