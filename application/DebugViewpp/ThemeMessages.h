// application/DebugViewpp/ThemeMessages.h
#pragma once
#include <windows.h>
// WM_FIRST=WM_APP+0, WM_SYSTEMTRAYICON=WM_APP+1 (MainFrame.h vérifié en Task 0)
inline constexpr UINT WM_APP_THEME_REFRESH = WM_APP + 2;
// sent to every dialog registered with ThemeManager::RegisterThemeWindow after a theme refresh (WM_APP+3 is WM_ICONSET_IMPORTED of MainFrame)
inline constexpr UINT WM_APP_THEME_REFRESH_DIALOG = WM_APP + 4;
