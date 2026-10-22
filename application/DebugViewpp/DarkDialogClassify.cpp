#include "DarkDialogClassify.h"

namespace fusion {
namespace debugviewpp {

namespace {

bool IsClass(const wchar_t* className, const wchar_t* expected)
{
    return _wcsicmp(className, expected) == 0;
}

} // namespace

ControlKind ClassifyControl(const wchar_t* className, DWORD style)
{
    if (className == nullptr)
    {
        return ControlKind::Other;
    }

    if (IsClass(className, L"Button"))
    {
        switch (style & BS_TYPEMASK)
        {
        case BS_PUSHBUTTON:
        case BS_DEFPUSHBUTTON: return ControlKind::PushButton;
        case BS_CHECKBOX:
        case BS_AUTOCHECKBOX:
        case BS_3STATE:
        case BS_AUTO3STATE:
        case BS_RADIOBUTTON:
        case BS_AUTORADIOBUTTON: return ControlKind::CheckOrRadio;
        case BS_GROUPBOX: return ControlKind::GroupBox;
        default: return ControlKind::Other; // owner-draw and the like paint themselves
        }
    }
    if (IsClass(className, L"Edit"))
        return ControlKind::Edit;
    if (IsClass(className, L"ComboBox"))
        return ControlKind::ComboBox;
    if (IsClass(className, L"SysTabControl32"))
        return ControlKind::Tab;
    if (IsClass(className, L"SysIPAddress32"))
        return ControlKind::IpAddress;
    if (IsClass(className, L"SysListView32"))
        return ControlKind::ListView;
    return ControlKind::Other;
}

} // namespace debugviewpp
} // namespace fusion
