// application/DebugViewpp/ThemeMessages.h
#pragma once
#include <windows.h>
// WM_FIRST=WM_APP+0, WM_SYSTEMTRAYICON=WM_APP+1 (MainFrame.h vérifié en Task 0)
inline constexpr UINT WM_APP_THEME_REFRESH = WM_APP + 2;
