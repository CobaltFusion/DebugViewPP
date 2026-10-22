#pragma once
#include <windows.h>
#include "DebugViewppLib/ThemePalette.h"

namespace fusion {
namespace debugviewpp {

enum class ButtonState : std::uint8_t
{
    Normal,
    Hot,
    Pressed,
    Disabled
};

struct ButtonColors
{
    COLORREF face;
    COLORREF text;
    COLORREF border;
};

// The colors a push button is painted with, the one table used by every dialog.
ButtonColors GetButtonColors(const ThemePalette& palette, ButtonState state, bool isDefault);

} // namespace debugviewpp
} // namespace fusion
