// Tests of the pure parts of the dark dialogs (spec docs/superpowers/specs/2026-10-16-dark-dialogs-design.md).

#include <gtest/gtest.h>
#include "DebugViewppLib/ThemePalette.h"
#include "DebugViewppLib/ButtonColors.h"
#include "ThemeWindowRegistry.h"
#include "DarkDialogClassify.h"
#include <set>

namespace fusion {
namespace debugviewpp {
namespace DarkDialogTest {

TEST(ButtonColorsTest, Dark_FaceByState)
{
    const auto p = BuildThemePalette(ThemeKind::Dark, SystemColors{});
    EXPECT_EQ(RGB(51, 51, 51), GetButtonColors(p, ButtonState::Normal, false).face);
    EXPECT_EQ(RGB(65, 65, 65), GetButtonColors(p, ButtonState::Hot, false).face);
    EXPECT_EQ(RGB(40, 40, 40), GetButtonColors(p, ButtonState::Pressed, false).face);
    EXPECT_EQ(RGB(35, 35, 35), GetButtonColors(p, ButtonState::Disabled, false).face);
}

TEST(ButtonColorsTest, Dark_DisabledText)
{
    const auto p = BuildThemePalette(ThemeKind::Dark, SystemColors{});
    EXPECT_EQ(RGB(120, 120, 120), GetButtonColors(p, ButtonState::Disabled, false).text);
    EXPECT_EQ(p.text, GetButtonColors(p, ButtonState::Normal, false).text);
}

TEST(ButtonColorsTest, Dark_DefaultBorderIsAccent)
{
    const auto p = BuildThemePalette(ThemeKind::Dark, SystemColors{});
    EXPECT_EQ(p.selectionBackground, GetButtonColors(p, ButtonState::Normal, true).border);
    EXPECT_NE(GetButtonColors(p, ButtonState::Normal, false).border, GetButtonColors(p, ButtonState::Normal, true).border);
    EXPECT_EQ(p.separator, GetButtonColors(p, ButtonState::Normal, false).border);
}

TEST(ButtonColorsTest, HighContrast_UsesSystemColors)
{
    SystemColors s;
    s.buttonFace = RGB(1, 2, 3);
    s.buttonText = RGB(4, 5, 6);
    s.grayText = RGB(7, 8, 9);
    const auto p = BuildThemePalette(ThemeKind::HighContrast, s);
    const auto normal = GetButtonColors(p, ButtonState::Normal, false);
    EXPECT_EQ(RGB(1, 2, 3), normal.face);
    EXPECT_EQ(RGB(4, 5, 6), normal.text);
    EXPECT_EQ(RGB(7, 8, 9), GetButtonColors(p, ButtonState::Disabled, false).text);
}

TEST(ButtonColorsTest, Light_UsesSystemButtonFace)
{
    SystemColors s;
    s.buttonFace = RGB(1, 2, 3);
    s.buttonText = RGB(4, 5, 6);
    s.grayText = RGB(7, 8, 9);
    const auto p = BuildThemePalette(ThemeKind::Light, s);
    EXPECT_EQ(s.buttonFace, GetButtonColors(p, ButtonState::Normal, false).face);
    EXPECT_EQ(s.buttonText, GetButtonColors(p, ButtonState::Normal, false).text);
    EXPECT_EQ(s.grayText, GetButtonColors(p, ButtonState::Disabled, false).text);
}

namespace {

std::set<HWND>& AliveWindows()
{
    static std::set<HWND> alive;
    return alive;
}

HWND Fake(size_t n)
{
    return reinterpret_cast<HWND>(n);
}

bool IsFakeAlive(HWND hwnd)
{
    return AliveWindows().count(hwnd) != 0;
}

} // namespace

TEST(ThemeWindowRegistryTest, AddRemove)
{
    AliveWindows() = {Fake(1), Fake(2)};
    ThemeWindowRegistry registry(&IsFakeAlive);
    registry.Add(Fake(1));
    registry.Add(Fake(2));
    EXPECT_EQ(2u, registry.Size());
    registry.Remove(Fake(1));
    EXPECT_EQ(1u, registry.Size());
}

TEST(ThemeWindowRegistryTest, DuplicateAddIgnored)
{
    AliveWindows() = {Fake(1)};
    ThemeWindowRegistry registry(&IsFakeAlive);
    registry.Add(Fake(1));
    registry.Add(Fake(1));
    EXPECT_EQ(1u, registry.Size());
}

TEST(ThemeWindowRegistryTest, DeadWindowPurgedOnSnapshot)
{
    AliveWindows() = {Fake(1), Fake(2)};
    ThemeWindowRegistry registry(&IsFakeAlive);
    registry.Add(Fake(1));
    registry.Add(Fake(2));
    AliveWindows().erase(Fake(2));
    const auto snapshot = registry.Snapshot();
    ASSERT_EQ(1u, snapshot.size());
    EXPECT_EQ(Fake(1), snapshot[0]);
    EXPECT_EQ(1u, registry.Size());
}

TEST(ThemeWindowRegistryTest, RemoveUnknownIsNoop)
{
    ThemeWindowRegistry registry(&IsFakeAlive);
    EXPECT_NO_THROW(registry.Remove(Fake(9)));
    EXPECT_EQ(0u, registry.Size());
}

TEST(ClassifyControlTest, ByClassAndStyle)
{
    EXPECT_EQ(ControlKind::PushButton, ClassifyControl(L"Button", BS_DEFPUSHBUTTON));
    EXPECT_EQ(ControlKind::PushButton, ClassifyControl(L"Button", BS_PUSHBUTTON));
    EXPECT_EQ(ControlKind::CheckOrRadio, ClassifyControl(L"BUTTON", BS_AUTOCHECKBOX));
    EXPECT_EQ(ControlKind::CheckOrRadio, ClassifyControl(L"Button", BS_RADIOBUTTON));
    EXPECT_EQ(ControlKind::CheckOrRadio, ClassifyControl(L"Button", BS_AUTORADIOBUTTON | WS_TABSTOP));
    EXPECT_EQ(ControlKind::GroupBox, ClassifyControl(L"Button", BS_GROUPBOX));
    EXPECT_EQ(ControlKind::Edit, ClassifyControl(L"edit", ES_AUTOHSCROLL));
    EXPECT_EQ(ControlKind::ComboBox, ClassifyControl(L"ComboBox", CBS_DROPDOWNLIST));
    EXPECT_EQ(ControlKind::Tab, ClassifyControl(L"SysTabControl32", 0));
    EXPECT_EQ(ControlKind::IpAddress, ClassifyControl(L"SysIPAddress32", 0));
    EXPECT_EQ(ControlKind::ListView, ClassifyControl(L"SysListView32", 0));
    EXPECT_EQ(ControlKind::Other, ClassifyControl(L"Static", 0));
    EXPECT_EQ(ControlKind::Other, ClassifyControl(L"Button", BS_OWNERDRAW));
    EXPECT_EQ(ControlKind::Other, ClassifyControl(nullptr, 0));
}

} // namespace DarkDialogTest
} // namespace debugviewpp
} // namespace fusion
