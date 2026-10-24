// Tests of the filter string of the file dialogs (docs/superpowers/plans/2026-10-16-dark-dialogs.md, task 9).

#include <gtest/gtest.h>
#include "FileDialogFilter.h"

namespace fusion {
namespace debugviewpp {

TEST(FileDialogFilterTest, TwoEntries)
{
    const auto entries = ParseFilterString(L"Icon set archives (*.zip;*.7z)\0*.zip;*.7z\0All\0*.*\0");
    ASSERT_EQ(2u, entries.size());
    EXPECT_EQ(L"Icon set archives (*.zip;*.7z)", entries[0].name);
    EXPECT_EQ(L"*.zip;*.7z", entries[0].pattern);
    EXPECT_EQ(L"All", entries[1].name);
    EXPECT_EQ(L"*.*", entries[1].pattern);
}

TEST(FileDialogFilterTest, NullAndEmptyGiveNothing)
{
    EXPECT_TRUE(ParseFilterString(nullptr).empty());
    EXPECT_TRUE(ParseFilterString(L"\0").empty());
}

TEST(FileDialogFilterTest, OrphanNameIsIgnored)
{
    EXPECT_TRUE(ParseFilterString(L"Name only\0").empty());
    const auto entries = ParseFilterString(L"A\0*.a\0Orphan\0");
    ASSERT_EQ(1u, entries.size());
    EXPECT_EQ(L"A", entries[0].name);
}

} // namespace debugviewpp
} // namespace fusion
