// application/DebugViewpp/DarkDialogClassify.h
#pragma once
#include <windows.h>

namespace fusion {
namespace debugviewpp {

enum class ControlKind
{
    Edit,
    PushButton,
    CheckOrRadio,
    GroupBox,
    ComboBox,
    Tab,
    IpAddress,
    ListView,
    Other
};

// Pure: the window class name (case insensitive) and the window style decide, no window needed.
ControlKind ClassifyControl(const wchar_t* className, DWORD style);

} // namespace debugviewpp
} // namespace fusion
