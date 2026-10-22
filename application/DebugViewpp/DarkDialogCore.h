// application/DebugViewpp/DarkDialogCore.h
#pragma once
#include <windows.h>
#include <commctrl.h>

namespace fusion {
namespace debugviewpp {

// The dark look of a dialog, shared by the dialogs of the application (CDarkDialogImpl), the hooks of the system
// dialogs and the themed message box. No state per dialog; the brushes follow the current palette (Colors::).
// Light theme and high contrast: the system paints (the functions return false / CDRF_DODEFAULT), except for a dialog
// that asks for another light background than COLOR_BTNFACE, which is painted with that system color.
// UI thread only.
namespace DarkDialogCore {

// A push button (BS_PUSHBUTTON or BS_DEFPUSHBUTTON): the controls whose NM_CUSTOMDRAW the dialogs paint.
bool IsPushButton(HWND hwnd);

// Applies the native dark theme to the direct children of the dialog, according to their class and style.
void ApplyTree(HWND dlg);

// Fills the client area. Returns false when the system has to paint (the light background is COLOR_BTNFACE).
bool EraseBackground(HWND hwnd, HDC dc, int lightSysColorIndex);

// WM_CTLCOLOR*: text and background color. handled is false when the system has to do it.
LRESULT HandleCtlColor(UINT msg, HDC dc, HWND ctrl, int lightSysColorIndex, bool& handled);

// Complete painting of a push button at CDDS_PREPAINT (CDRF_SKIPDEFAULT), CDRF_DODEFAULT otherwise or in a light theme.
LRESULT PaintPushButton(NMCUSTOMDRAW& draw, bool isDefault);

void SetTitleBar(HWND hwnd);

// The brushes of the current palette (chrome and content background), recreated when the palette changed.
HBRUSH ChromeBrush();
HBRUSH ContentBrush();

// Drops the brushes, they are created again on the next use. Call after a theme refresh.
void RefreshResources();

} // namespace DarkDialogCore
} // namespace debugviewpp
} // namespace fusion
