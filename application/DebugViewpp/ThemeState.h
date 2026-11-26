#pragma once
#include "DebugViewppLib/ThemePalette.h" // pour ThemeKind
#include <cstdint>
#include <optional>

namespace fusion {
namespace debugviewpp {

enum class ThemeOverride : std::uint8_t { Auto = 0, ForceDark = 1, ForceLight = 2 };

enum class NativeProcessMode : std::uint8_t { Default, AllowDark, ForceDark, ForceLight };

struct ThemeEnvironment
{
    bool highContrast = false;
    bool systemDark   = false;
};

// Fonctions pures — aucune dépendance HWND, registre, GetSysColor
ThemeKind         ResolveThemeKind(ThemeOverride pref, const ThemeEnvironment& env) noexcept;
NativeProcessMode ResolveNativeProcessMode(ThemeOverride pref, const ThemeEnvironment& env) noexcept;
ThemeOverride     ParseThemeOverride(std::uint32_t rawValue) noexcept;
// The stored override wins; without it the DWORD "DarkTheme" of v1.30 (1 = dark) is migrated: 1 -> ForceDark, 0 or absent -> Auto.
ThemeOverride     ResolveStoredThemeOverride(std::optional<std::uint32_t> stored, std::optional<std::uint32_t> legacyDarkTheme) noexcept;

// Bitmask de raisons de refresh — plusieurs événements peuvent s'accumuler avant consommation
enum class ThemeRefreshReason : std::uint32_t
{
    None                = 0,
    Initialization      = 1 << 0,
    UserOverrideChanged = 1 << 1,
    SystemThemeChanged  = 1 << 2,
    SystemColorsChanged = 1 << 3,
    HighContrastChanged = 1 << 4,
    NativeThemeChanged  = 1 << 5,
    ActivationProbe     = 1 << 6,
    ChildCreated        = 1 << 7,
};
inline ThemeRefreshReason operator|(ThemeRefreshReason a, ThemeRefreshReason b)
{ return static_cast<ThemeRefreshReason>(static_cast<std::uint32_t>(a) | static_cast<std::uint32_t>(b)); }
inline ThemeRefreshReason& operator|=(ThemeRefreshReason& a, ThemeRefreshReason b)
{ a = a | b; return a; }
inline bool HasFlag(ThemeRefreshReason mask, ThemeRefreshReason flag)
{ return (static_cast<std::uint32_t>(mask) & static_cast<std::uint32_t>(flag)) != 0; }

struct ThemeRefreshDecision
{
    ThemeKind         kind;
    NativeProcessMode mode;
    bool              needsPalette;
};

// Pure — calcule le nouvel état résolu à partir de la préférence, du kind courant, de
// l'environnement déjà lu et des raisons accumulées. Ne mute rien, ne lit ni le registre
// ni les API système (contrairement à ThemeManager::ReadEnvironment, appelé par le
// call site avant d'invoquer cette fonction). Partagée par RequestRefresh (branche sans
// HWND) et ConsumeRefresh, qui appliquent ensuite la décision (mutation d'état + effets
// de bord Colors::Refresh / UpdateProcessMode) chacun à sa façon.
ThemeRefreshDecision ResolveThemeRefresh(ThemeOverride pref, ThemeKind currentKind,
    const ThemeEnvironment& env, ThemeRefreshReason reasons) noexcept;

} // namespace debugviewpp
} // namespace fusion
