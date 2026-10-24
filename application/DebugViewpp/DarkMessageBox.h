// application/DebugViewpp/DarkMessageBox.h
#pragma once
#include <windows.h>

namespace fusion {
namespace debugviewpp {
namespace DarkMessageBox {

// MessageBox of the system with the dark look in the dark theme: for the time of the call a hook of this thread (WH_CBT) gives the
// box a dark title bar, a dark background and dark buttons (a subclass of the box, removed when it is destroyed). Light theme,
// high contrast or no hook: MessageBox as it is.
int Show(HWND owner, const wchar_t* text, const wchar_t* caption, UINT flags);

} // namespace DarkMessageBox
} // namespace debugviewpp
} // namespace fusion
