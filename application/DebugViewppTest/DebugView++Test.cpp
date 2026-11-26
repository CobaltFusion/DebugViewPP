// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#include <gtest/gtest.h>
#include "Win32/Process.h"

#include <filesystem>
#include <random>
#include <fstream>
#include <iostream>
#include <print>

#include "Win32/Utilities.h"
#include "Win32/Win32Lib.h"
#include "CobaltFusion/stringbuilder.h"
#include "CobaltFusion/ExecutorClient.h"
#include "CobaltFusion/Executor.h"
#include "IndexedStorageLib/IndexedStorage.h"
#include "DebugViewppLib/ProcessInfo.h"
#include "DebugViewppLib/DBWinBuffer.h"
#include "DebugViewppLib/LogSources.h"
#include "DebugViewppLib/LogSource.h"
#include "DebugViewppLib/AnyFileReader.h"
#include "DebugViewppLib/BinaryFileReader.h"
#include "DebugViewppLib/DBWinReader.h"
#include "DebugViewppLib/TestSource.h"
#include "DebugViewppLib/VectorLineBuffer.h"
#include "DebugViewppLib/LogFile.h"
#include "DebugViewppLib/FileIO.h"
#include "DebugViewppLib/Conversions.h"
#include "DebugViewppLib/Filter.h"
#include "DebugViewppLib/LogFilter.h"
#include "CobaltFusion/scope_guard.h"
#include "DebugViewppLib/ThemePalette.h"
#include "ThemeState.h"
#include "DebugViewppLib/ToolbarIconSet.h"
#include "DebugViewppLib/IconSetImporter.h"
#include "resource.h"
#include <atlres.h>
#include "ToolbarIconNames.h"
#include <regex>
#include <set>
#include <archive.h>
#include <archive_entry.h>
#include <atomic>
#include <chrono>
#include "CobaltFusion/StringUtil.h"
#include "DebugViewppLib/DbgviewReader.h"
#include "Win32/TcpStream.h"
#include "Win32/Socket.h"
#include "DebugViewppLib/ConfigFile.h"
#include "DebugViewppLib/LegacyConfig.h"
#include "DebugViewppLib/Regex.h"
#include "DebugViewppLib/SessionConfig.h"
#include "CobaltFusion/UndoRedoStack.h"

namespace fusion {
namespace debugviewpp {

std::string GetTestString(size_t i)
{
    return stringbuilder() << "BB_TEST_ABCDEFGHI_EE_" << i;
}

class TestLineBuffer : public LineBuffer
{
public:
    TestLineBuffer(size_t size) :
        LineBuffer(size)
    {
    }

    virtual ~TestLineBuffer() = default;

    virtual void WaitForReaderTimeout()
    {
        throw std::exception("WaitForReader timeout");
    }
};

class ScopedTimezoneBias
{
public:
    ScopedTimezoneBias(LONG Bias)
    {
        Win32::SetPrivilege(SE_TIME_ZONE_NAME, true);
        GetTimeZoneInformation(&m_tz);
        TIME_ZONE_INFORMATION tz = m_tz;
        tz.Bias = Bias;
        SetTimeZoneInformation(&tz);
    }

    ~ScopedTimezoneBias()
    {
        SetTimeZoneInformation(&m_tz);
        Win32::SetPrivilege(SE_TIME_ZONE_NAME, false);
    }

private:
    TIME_ZONE_INFORMATION m_tz;
};

std::string GetTestFileName()
{
    using namespace std::filesystem;
    return absolute(path("SaveLoadLogFile_unique_test_filename")).string();
}

std::string SaveLogFile(const LogFile& logfile)
{
    auto filename = GetTestFileName();
    std::ofstream fs;
    OpenLogFile(fs, WStr(filename), OpenMode::Truncate);
    const int count = logfile.Count();
    for (int i = 0; i < count; ++i)
    {
        auto msg = logfile[i];
        WriteLogFileMessage(fs, msg.time, msg.systemTime, msg.processId, msg.processName, msg.text);
    }
    fs.close();
    return filename;
}

std::string AppendLogFile(const LogFile& logfile)
{
    auto filename = GetTestFileName();
    std::ofstream fs;
    OpenLogFile(fs, WStr(filename), OpenMode::Append);
    int count = logfile.Count();
    for (int i = 0; i < count; ++i)
    {
        auto msg = logfile[i];
        WriteLogFileMessage(fs, msg.time, msg.systemTime, msg.processId, msg.processName, msg.text);
    }
    fs.close();
    return filename;
}

LogFile LoadLogFile(const std::string& filename)
{
    // load file test
    std::ifstream file(filename);
    Line line;
    line.processName = "process";
    line.systemTime = Win32::GetSystemTimeAsFileTime();
    LogFile result;
    ReadLogFileMessage(file, line); // ignore header
    while (ReadLogFileMessage(file, line))
        result.Add(Message(line.time, line.systemTime, line.pid, line.processName, line.message));
    return result;
}

bool AreEqual(const Message& a, const Message& b)
{
    if (std::fabs(a.time - b.time) > 0.000001)
        return false;
    if (GetTimeText(a.systemTime) != GetTimeText(b.systemTime))
        return false;
    if (a.processId != b.processId)
        return false;
    if (a.processName != b.processName)
        return false;
    if (a.text != b.text)
        return false;
    // if (a.color != b.color) return false;    // not stored in file
    return true;
}

bool AreEqual(const LogFile& a, const LogFile& b)
{
    if (a.Count() != b.Count())
        return false;
    int count = a.Count();
    for (int i = 0; i < count; ++i)
    {
        if (!AreEqual(a[i], b[i]))
            return false;
    }
    return true;
}

TEST(DebugViewPlusPlusTest, TimeZone)
{
    Timer timer;
    LogFile logFile;
    auto t1 = Win32::GetSystemTimeAsFileTime();
    logFile.Add(Message(timer.Get(), t1, 0, "processname", "test message 1"));
    auto t2 = Win32::GetSystemTimeAsFileTime();
    logFile.Add(Message(timer.Get(), t2, 0, "processname", "test message 2"));
    auto t3 = Win32::GetSystemTimeAsFileTime();
    logFile.Add(Message(timer.Get(), t3, 0, "processname", "test message 3"));
    auto t4 = Win32::GetSystemTimeAsFileTime();
    logFile.Add(Message(0, t4, 0, "processname", "message 4 (zero time message)"));

    SCOPED_TRACE("UTC");
    {
        ScopedTimezoneBias(0);
        auto result = LoadLogFile(SaveLogFile(logFile));
        EXPECT_TRUE((AreEqual(result, logFile)));
    }
    SCOPED_TRACE("(UTC-8) Fremond");
    {
        ScopedTimezoneBias(-480);
        auto result = LoadLogFile(SaveLogFile(logFile));
        EXPECT_TRUE((AreEqual(result, logFile)));
    }
    SCOPED_TRACE("(UTC+8:30) Pyongyang Standard Time");
    {
        ScopedTimezoneBias(+510);
        auto result = LoadLogFile(SaveLogFile(logFile));
        EXPECT_TRUE((AreEqual(result, logFile)));
    }
    SCOPED_TRACE("test boundry case (UTC-12) Baker- / Howland Island (uninhabited islands belonging to the United States)");
    {
        ScopedTimezoneBias(-720);
        auto result = LoadLogFile(SaveLogFile(logFile));
        EXPECT_TRUE((AreEqual(result, logFile)));
    }
    SCOPED_TRACE("test boundry case (UTC+14) Kiritimati (Christmas Island, also uninhabited, part of the Kiribati Line Islands)");
    {
        ScopedTimezoneBias(+720);
        auto result = LoadLogFile(SaveLogFile(logFile));
        EXPECT_TRUE((AreEqual(result, logFile)));
    }

    // test crossing timezones
    SCOPED_TRACE("test sending a logfile into the past (UTC -> UTC-8)");
    {
        auto filename = SaveLogFile(logFile);
        ScopedTimezoneBias(-480);
        auto result = LoadLogFile(filename);
        EXPECT_TRUE((AreEqual(result, logFile)));
    }

    // test crossing timezones
    SCOPED_TRACE("test sending a logfile into the future (UTC-8 -> UTC)");
    {
        std::string filename;
        {
            ScopedTimezoneBias(-480);
            filename = SaveLogFile(logFile);
        }
        auto result = LoadLogFile(filename);
        EXPECT_TRUE((AreEqual(result, logFile)));
    }
}

static uint64_t FileTimeToUInt64(const FILETIME& ft)
{
    return (static_cast<uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
}

TEST(DebugViewPlusPlusTest, USTimeConverterMidnightRollover)
{
    constexpr uint64_t oneSecond = 10'000'000;
    constexpr uint64_t oneDay = 24 * 60 * 60 * oneSecond;

    USTimeConverter converter;
    FILETIME before = {};
    FILETIME after = {};
    ASSERT_TRUE((converter.ReadLocalTimeUSRegion("11:59:59 PM", before)));
    ASSERT_TRUE((converter.ReadLocalTimeUSRegion("12:00:01 AM", after)));

    // two seconds later, on the next day
    EXPECT_EQ(FileTimeToUInt64(after) - FileTimeToUInt64(before), 2 * oneSecond);

    // the next days again, past the end of a month (not too long, to stay clear of daylight saving time changes)
    auto previous = FileTimeToUInt64(after);
    for (int day = 0; day < 40; ++day)
    {
        FILETIME t1 = {};
        FILETIME t2 = {};
        ASSERT_TRUE((converter.ReadLocalTimeUSRegion("11:59:59 PM", t1)));
        ASSERT_TRUE((converter.ReadLocalTimeUSRegion("12:00:01 AM", t2)));
        EXPECT_GT(FileTimeToUInt64(t1), previous);
        EXPECT_EQ(FileTimeToUInt64(t2) - FileTimeToUInt64(t1), 2 * oneSecond);
        EXPECT_LT(FileTimeToUInt64(t1) - previous, oneDay);
        previous = FileTimeToUInt64(t2);
    }
}

TEST(DebugViewPlusPlusTest, InfoTipText)
{
    // a short message is shown as is, tabs are expanded
    EXPECT_EQ(MakeInfoTipText(L"short message"), L"short message");
    EXPECT_EQ(MakeInfoTipText(L"a\tb"), L"a   b");
    EXPECT_EQ(MakeInfoTipText(L""), L"");

    // a long message is wrapped, without losing characters
    const std::wstring text(250, L'x');
    const auto wrapped = MakeInfoTipText(text, 100, 1023);
    EXPECT_EQ((std::count(wrapped.begin(), wrapped.end(), L'\n')), 2);
    EXPECT_EQ((std::count(wrapped.begin(), wrapped.end(), L'x')), 250);
    EXPECT_EQ(wrapped.find(L'\n'), 100);

    // a text that fits exactly is not cut off
    EXPECT_EQ((MakeInfoTipText(std::wstring(30, L'x'), 100, 30)), (std::wstring(30, L'x')));

    // a text that is too long is cut off and ends with an ellipsis, within the limit of a tooltip
    const std::wstring huge(100000, L'y');
    const auto cut = MakeInfoTipText(huge);
    EXPECT_EQ(cut.size(), 1023);
    EXPECT_EQ(cut.substr(cut.size() - 3), L"...");
    EXPECT_EQ(cut.find(L'y'), 0);
}

// #284: a copy of a view can use the lines of the other view when the filters are the same
TEST(DebugViewPlusPlusTest, StringUtilCaseInsensitive)
{
    // equal
    EXPECT_TRUE((IEquals("/Min", "/min")));
    EXPECT_TRUE((IEquals(std::string("JSON"), "json")));
    EXPECT_TRUE((IEquals(std::wstring(L"/MIN"), L"/min")));
    EXPECT_TRUE((IEquals("", "")));
    EXPECT_FALSE((IEquals("abc", "abd")));
    EXPECT_FALSE((IEquals("abc", "abcd"))); // not a prefix
    EXPECT_FALSE((IEquals("abcd", "abc")));

    // a narrow and a wide string can be compared, the text is ASCII
    EXPECT_TRUE((IEquals(std::wstring(L".TXT"), ".txt")));
    EXPECT_TRUE((IEndsWith(std::wstring(L"c:\\logs\\Some.LOG"), ".log")));
    EXPECT_FALSE((IEndsWith(std::wstring(L"c:\\logs\\Some.LOG"), ".txt")));

    // only ASCII letters are folded, the other characters (and non-ASCII text in UTF-8) are compared as they are
    EXPECT_FALSE((IEquals("\xc3\x84", "\xc3\xa4"))); // A with diaeresis and a with diaeresis in UTF-8
    EXPECT_TRUE((IEquals("\xc3\x84x", "\xc3\x84X")));
    EXPECT_FALSE((IEquals("a[", "A{"))); // '[' and '{' are not the same, although they are 32 apart
    EXPECT_FALSE((IEquals("@", "`")));

    // starts with and ends with
    EXPECT_TRUE((IStartsWith(std::wstring(L"/Delay:100"), L"/delay:")));
    EXPECT_FALSE((IStartsWith(std::wstring(L"/del"), L"/delay:"))); // shorter than the prefix
    EXPECT_TRUE((IStartsWith("abc", "")));
    EXPECT_TRUE((IEndsWith("abc", "")));
    EXPECT_TRUE((IEndsWith("Test.DbConf", ".dbconf")));
    EXPECT_FALSE((IEndsWith("conf", ".dbconf")));
    EXPECT_TRUE((EndsWith("File Identification Header", "Header")));
    EXPECT_FALSE((EndsWith("File Identification Header", "header"))); // case sensitive
    EXPECT_FALSE((EndsWith("ab", "cab")));
    EXPECT_TRUE((EndsWith("ab", "")));

    // embedded 0 characters are just characters
    const std::string withNul("a\0B", 3);
    EXPECT_TRUE((IEquals(withNul, std::string("A\0b", 3))));
    EXPECT_FALSE((IEquals(withNul, std::string("A\0c", 3))));
    EXPECT_TRUE((IContains(withNul, std::string("\0b", 2))));
}

TEST(DebugViewPlusPlusTest, StringUtilFindAndContains)
{
    const std::string text = "Hello Hello world, HELLO";
    EXPECT_EQ((IFind(text, "hello")), 0u);
    EXPECT_EQ((IFind(text, "hello", 1)), 6u); // from a position
    EXPECT_EQ((IFind(text, "HELLO", 7)), 19u);
    EXPECT_EQ((IFind(text, "hello", 20)), std::string::npos);
    EXPECT_EQ((IFind(text, "WORLD")), 12u);
    EXPECT_EQ((IFind(text, "worlds")), std::string::npos);
    EXPECT_EQ((IFind(text, "o")), 4u);

    // the match can be at the end, and a pattern as long as the text works
    EXPECT_EQ((IFind("abcdef", "EF")), 4u);
    EXPECT_EQ((IFind("abc", "ABC")), 0u);
    EXPECT_EQ((IFind("abc", "abcd")), std::string::npos);
    EXPECT_EQ((IFind("", "a")), std::string::npos);

    // a partial match is not a match, the search goes on
    EXPECT_EQ((IFind("aab", "ab")), 1u);
    EXPECT_EQ((IFind("ababac", "abac")), 2u);

    // an empty pattern is found at the start position (like std::string::find), but not after the end
    EXPECT_EQ((IFind("abc", "")), 0u);
    EXPECT_EQ((IFind("abc", "", 3)), 3u);
    EXPECT_EQ((IFind("abc", "", 4)), std::string::npos);
    EXPECT_TRUE((IContains("abc", "")));

    EXPECT_TRUE((IContains(std::wstring(L"/TAB:name"), L"/tab:")));
    EXPECT_FALSE((IContains(std::wstring(L"/min"), L"/tab:")));
    EXPECT_TRUE((IContains(std::string("The ERROR is here"), std::string("error"))));

    // wide text with a narrow pattern, and wide characters that are not ASCII are not folded
    EXPECT_EQ((IFind(std::wstring(L"x.LOG"), ".log")), 1u);
    EXPECT_EQ((IFind(std::wstring(L"\u00c4"), L"\u00e4")), std::string::npos);
}

TEST(DebugViewPlusPlusTest, StringUtilLowerAndTrim)
{
    EXPECT_EQ(ToLower(std::string("Mixed CASE 123 \xc3\x84")), "mixed case 123 \xc3\x84"); // the UTF-8 bytes are unchanged
    EXPECT_EQ(ToLower(std::wstring(L"AbC")), L"abc");
    EXPECT_EQ(ToLower(std::string()), "");

    std::string message = "text with trailing space \r\n\t ";
    TrimRight(message, " \r\n\t");
    EXPECT_EQ(message, "text with trailing space");
    TrimRight(message, " \r\n\t"); // nothing more to remove
    EXPECT_EQ(message, "text with trailing space");

    std::string onlySpaces = " \r\n";
    TrimRight(onlySpaces, " \r\n\t");
    EXPECT_EQ(onlySpaces, "");

    std::string empty;
    TrimRight(empty, " ");
    EXPECT_EQ(empty, "");

    // the characters inside are kept, only the ends are trimmed
    EXPECT_EQ((TrimCopy(std::string("  a b \t"), " \r\n\t")), "a b");
    EXPECT_EQ((TrimCopy(std::string("a"), " ")), "a");
    EXPECT_EQ((TrimCopy(std::string("   "), " ")), "");
    EXPECT_EQ((TrimCopy(std::string(""), " ")), "");
    EXPECT_EQ((TrimCopy(std::wstring(L"\t x \n"), L" \t\n")), L"x");
}

// The files in testdata were written by the application (see testdata/README.md), before boost was removed. Files that users saved
// with older versions must stay readable, so these tests describe what is in them, whatever reads them.
std::string TestDataFile(const std::string& name)
{
    return std::string(TESTDATA_DIR) + "/" + name;
}

TEST(DebugViewPlusPlusTest, LegacyFilterFilesCanBeLoaded)
{
    for (const std::string file : {"filters_legacy.xml", "filters_legacy.json"})
    {
        SCOPED_TRACE(file);
        const auto text = ReadTextFile(TestDataFile(file));
        const auto data = file.ends_with(".json") ? FilterDataFromLegacyJson(text) : FilterDataFromLegacyXml(text);
        EXPECT_EQ(data.name, "Überblick: errors & warnings");

        const auto& messageFilters = data.filter.messageFilters;
        const auto& processFilters = data.filter.processFilters;
        ASSERT_EQ(messageFilters.size(), 10);
        ASSERT_EQ(processFilters.size(), 2);

        auto check = [](const Filter& f, const std::string& text, MatchType::type matchType, FilterType::type filterType, COLORREF bg, COLORREF fg, bool enable) {
            EXPECT_EQ(f.text, text);
            EXPECT_EQ(f.matchType, matchType);
            EXPECT_EQ(f.filterType, filterType);
            EXPECT_EQ(f.bgColor, bg);
            EXPECT_EQ(f.fgColor, fg);
            EXPECT_EQ(f.enable, enable);
        };
        const COLORREF white = RGB(255, 255, 255);
        const COLORREF black = RGB(0, 0, 0);
        check(messageFilters[0], "error", MatchType::Simple, FilterType::Include, white, black, true);
        check(messageFilters[1], "noise.*", MatchType::Regex, FilterType::Exclude, RGB(1, 2, 3), RGB(4, 5, 6), true);
        check(messageFilters[2], "a & b <c> \"quoted\" 'single'", MatchType::Wildcard, FilterType::Highlight, RGB(250, 240, 200), RGB(10, 20, 30), false);
        check(messageFilters[3], "id=(\\d+)", MatchType::RegexGroups, FilterType::Token, Colors::Auto, black, true);
        check(messageFilters[4], "CaseSensitive", MatchType::RegexCase, FilterType::Track, RGB(255, 255, 0), black, true);
        check(messageFilters[5], "fatal", MatchType::Simple, FilterType::Stop, RGB(255, 0, 0), white, true);
        check(messageFilters[6], "first only", MatchType::Simple, FilterType::Once, white, black, true);
        check(messageFilters[7], "DBGVIEWCLEAR", MatchType::Simple, FilterType::Clear, white, black, true);
        check(messageFilters[8], "beep", MatchType::Simple, FilterType::Beep, white, black, true);
        check(messageFilters[9], "bookmark me", MatchType::Simple, FilterType::Bookmark, white, black, true);
        check(processFilters[0], "app.exe", MatchType::Simple, FilterType::Include, white, black, true);
        check(processFilters[1], "helper", MatchType::Wildcard, FilterType::Highlight, RGB(200, 220, 255), black, true);
    }
}

TEST(DebugViewPlusPlusTest, FilterDataJsonRoundTrip)
{
    FilterData data;
    data.name = "Überblick \"quoted\" 'single' <&>";
    data.filter.messageFilters.push_back(MakeFilter("error", MatchType::Simple, FilterType::Include));
    data.filter.messageFilters.push_back(MakeFilter("a\\d+ \"q\" &<>", MatchType::Regex, FilterType::Exclude, RGB(1, 2, 3), RGB(4, 5, 6), false));
    data.filter.messageFilters.push_back(MakeFilter("auto", MatchType::RegexGroups, FilterType::Token, Colors::Auto, Colors::Auto));
    data.filter.processFilters.push_back(MakeFilter("app.exe", MatchType::Wildcard, FilterType::Highlight, RGB(250, 240, 200), RGB(0, 0, 0)));

    const auto text = FilterDataToJson(data);
    const auto result = FilterDataFromJson(text);
    EXPECT_EQ(result.name, data.name);
    ASSERT_EQ(result.filter.messageFilters.size(), 3);
    ASSERT_EQ(result.filter.processFilters.size(), 1);
    EXPECT_TRUE((SameDefinition(result.filter, data.filter)));
    EXPECT_EQ(result.filter.messageFilters[2].bgColor, Colors::Auto);
    EXPECT_EQ(result.filter.messageFilters[2].fgColor, Colors::Auto);
    EXPECT_FALSE(result.filter.messageFilters[1].enable);
    EXPECT_EQ(result.filter.messageFilters[1].text, data.filter.messageFilters[1].text);

    // every filter type and match type survives
    FilterData all;
    all.name = "all";
    for (int f = 0; f <= FilterTypeToInt(FilterType::Bookmark); ++f)
    {
        all.filter.messageFilters.push_back(MakeFilter("x", IntToMatchType(f % 5), IntToFilterType(f)));
    }
    EXPECT_EQ(all.filter.messageFilters.size(), 11);
    EXPECT_TRUE((SameDefinition(FilterDataFromJson(FilterDataToJson(all)).filter, all.filter)));
}

TEST(DebugViewPlusPlusTest, FilterDataJsonDefaultsAndErrors)
{
    // only the text and the types are required
    const auto data = FilterDataFromJson(R"({"name": "n", "messageFilters": [{"text": "t", "matchType": "Simple", "filterType": "Include"}]})");
    ASSERT_EQ(data.filter.messageFilters.size(), 1);
    EXPECT_TRUE(data.filter.messageFilters[0].enable);
    EXPECT_EQ(data.filter.messageFilters[0].bgColor, (RGB(255, 255, 255)));
    EXPECT_EQ(data.filter.messageFilters[0].fgColor, (RGB(0, 0, 0)));
    EXPECT_TRUE(data.filter.processFilters.empty());

    EXPECT_THROW(FilterDataFromJson(""), std::runtime_error);
    EXPECT_THROW(FilterDataFromJson("[1,2]"), std::runtime_error);
    EXPECT_THROW(FilterDataFromJson("{not json"), std::runtime_error);
    EXPECT_THROW(FilterDataFromJson(R"({"version": 99, "name": "n"})"), std::runtime_error);
    EXPECT_THROW(FilterDataFromJson(R"({"messageFilters": []})"), std::runtime_error); // no name
    EXPECT_THROW(FilterDataFromJson(R"({"name": "n", "messageFilters": [{"matchType": "Simple", "filterType": "Include"}]})"), std::runtime_error); // no text
    EXPECT_THROW(FilterDataFromJson(R"({"name": "n", "messageFilters": {"text": "t"}})"), std::runtime_error); // not an array
    EXPECT_THROW(FilterDataFromJson(R"({"name": "n", "messageFilters": [{"text": "t", "matchType": "Simple", "filterType": "Include", "backColor": {"r": 300, "g": 0, "b": 0}}]})"), std::runtime_error);
}

// the legacy readers and the files of the old version: what is in the golden files
TEST(DebugViewPlusPlusTest, LegacyFilterReadersKeepAutoColorAndSpecialCharacters)
{
    for (const std::string file : {"filters_legacy.xml", "filters_legacy.json"})
    {
        SCOPED_TRACE(file);
        const auto text = ReadTextFile(TestDataFile(file));
        ASSERT_FALSE(text.empty());

        const auto data = file.ends_with(".json") ? FilterDataFromLegacyJson(text) : FilterDataFromLegacyXml(text);
        EXPECT_EQ(data.name, "Überblick: errors & warnings");
        ASSERT_EQ(data.filter.messageFilters.size(), 10);
        ASSERT_EQ(data.filter.processFilters.size(), 2);
        EXPECT_EQ(data.filter.messageFilters[3].bgColor, Colors::Auto);
        EXPECT_EQ(data.filter.messageFilters[2].text, "a & b <c> \"quoted\" 'single'");
        EXPECT_FALSE(data.filter.messageFilters[2].enable);
    }
}

TEST(DebugViewPlusPlusTest, LegacyReadersHandleMalformedInput)
{
    EXPECT_THROW(FilterDataFromLegacyXml(""), std::runtime_error);
    EXPECT_THROW(FilterDataFromLegacyXml("<Filter><Name>x</Filter>"), std::runtime_error);
    EXPECT_THROW(FilterDataFromLegacyXml("<Other/>"), std::runtime_error);
    EXPECT_THROW(FilterDataFromLegacyXml("<Filter><Name>x</Name><MessageFilters/></Filter>"), std::runtime_error); // no ProcessFilters
    EXPECT_THROW(FilterDataFromLegacyJson(""), std::runtime_error);
    EXPECT_THROW(FilterDataFromLegacyJson("{\"Filter\": {"), std::runtime_error);

    // no filters at all is fine: an empty element, and the empty string property_tree wrote for it in JSON
    const auto xml = FilterDataFromLegacyXml("<?xml version=\"1.0\" encoding=\"utf-8\"?><Filter><Name>n</Name><MessageFilters/><ProcessFilters></ProcessFilters></Filter>");
    EXPECT_EQ(xml.name, "n");
    EXPECT_TRUE(xml.filter.messageFilters.empty());
    const auto json = FilterDataFromLegacyJson(R"({"Filter": {"Name": "n", "MessageFilters": "", "ProcessFilters": ""}})");
    EXPECT_EQ(json.name, "n");
    EXPECT_TRUE(json.filter.processFilters.empty());

    // text is kept as it is, also a single space; numbers and booleans may have white space around them
    const auto spaces = FilterDataFromLegacyXml(
        "<Filter><Name>n</Name><MessageFilters>"
        "<Filter><Enable> true </Enable><Text> </Text><MatchType>Simple</MatchType><FilterType>Include</FilterType>"
        "<BackColor><Red> 1</Red><Green>2 </Green><Blue>3</Blue></BackColor><TextColor Auto=\"true\"/></Filter>"
        "</MessageFilters><ProcessFilters/></Filter>");
    ASSERT_EQ(spaces.filter.messageFilters.size(), 1);
    EXPECT_EQ(spaces.filter.messageFilters[0].text, " ");
    EXPECT_EQ(spaces.filter.messageFilters[0].bgColor, (RGB(1, 2, 3)));
    EXPECT_EQ(spaces.filter.messageFilters[0].fgColor, Colors::Auto);
}

// Filter files are JSON. A file of an older version is converted when it is loaded, and the old file is kept as .archived
struct TempDirectory
{
    TempDirectory() :
        path(std::filesystem::temp_directory_path() / ("dvpp_test_" + std::to_string(GetCurrentProcessId()) + "_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())))
    {
        std::filesystem::create_directories(path);
    }

    ~TempDirectory()
    {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }

    std::filesystem::path path;
};

std::string ReadWholeFile(const std::filesystem::path& file)
{
    std::ifstream stream(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
}

TEST(DebugViewPlusPlusTest, LegacyFilterFileIsConvertedWhenLoaded)
{
    for (const std::string file : {"filters_legacy.xml", "filters_legacy.json"})
    {
        SCOPED_TRACE(file);
        TempDirectory dir;
        const auto source = dir.path / file;
        std::filesystem::copy_file(TestDataFile(file), source);
        const auto original = ReadWholeFile(source);
        const auto target = dir.path / "filters_legacy.json";

        std::string message;
        const auto data = LoadFilterFile(source, message);
        EXPECT_EQ(data.filter.messageFilters.size(), 10);
        EXPECT_FALSE(message.empty());

        // the old file is still there, byte for byte, under another name
        const auto archived = std::filesystem::path(source.string() + ".archived");
        ASSERT_TRUE(std::filesystem::exists(archived));
        EXPECT_EQ(ReadWholeFile(archived), original);

        // and the filters are JSON now, that loads without a conversion
        ASSERT_TRUE(std::filesystem::exists(target));
        EXPECT_EQ(DetectConfigFormat(ReadWholeFile(target)), ConfigFormat::Json);
        std::string secondMessage;
        const auto again = LoadFilterFile(target, secondMessage);
        EXPECT_TRUE(secondMessage.empty());
        EXPECT_EQ(again.name, data.name);
        EXPECT_TRUE((SameDefinition(again.filter, data.filter)));
        EXPECT_EQ(again.filter.messageFilters[3].bgColor, Colors::Auto);
    }
}

TEST(DebugViewPlusPlusTest, LegacyFilterFileIsNotConvertedOverAnExistingFile)
{
    TempDirectory dir;
    const auto source = dir.path / "filters.xml";
    const auto target = dir.path / "filters.json";
    std::filesystem::copy_file(TestDataFile("filters_legacy.xml"), source);
    { std::ofstream(target) << "precious"; }

    std::string message;
    const auto data = LoadFilterFile(source, message);
    EXPECT_EQ(data.filter.messageFilters.size(), 10); // still loaded
    EXPECT_FALSE(message.empty());
    EXPECT_TRUE(std::filesystem::exists(source)); // and nothing was renamed or overwritten
    EXPECT_FALSE(std::filesystem::exists(source.string() + ".archived"));
    EXPECT_EQ(ReadWholeFile(target), "precious");
}

TEST(DebugViewPlusPlusTest, ArchiveNamesAreNumberedAndTheLegacyContentIsNeverLost)
{
    TempDirectory dir;
    const auto file = dir.path / "x.dbconf";
    { std::ofstream(file) << "<first/>"; }
    { std::ofstream(dir.path / "x.dbconf.archived") << "<older/>"; }

    const auto message = ConvertLegacyFile(file, file, "{}");
    EXPECT_FALSE(message.empty());
    EXPECT_EQ(ReadWholeFile(file), "{}");
    EXPECT_EQ(ReadWholeFile(dir.path / "x.dbconf.archived"), "<older/>");
    EXPECT_EQ(ReadWholeFile(dir.path / "x.dbconf.archived2"), "<first/>");
    EXPECT_FALSE(std::filesystem::exists(dir.path / "x.dbconf.new"));

    // a target in a folder that does not exist: reported, and the legacy file stays where it is
    { std::ofstream(dir.path / "y.xml") << "<y/>"; }
    const auto failed = ConvertLegacyFile(dir.path / "y.xml", dir.path / "nowhere" / "y.json", "{}");
    EXPECT_FALSE(failed.empty());
    EXPECT_EQ(ReadWholeFile(dir.path / "y.xml"), "<y/>");
}

TEST(DebugViewPlusPlusTest, FilterFilesSaveAndLoad)
{
    TempDirectory dir;
    LogFilter filter;
    filter.messageFilters.push_back(MakeFilter("Überblick", MatchType::Simple, FilterType::Include, RGB(1, 2, 3), Colors::Auto));
    const auto file = dir.path / "mine.json";
    SaveFilterFile(file, "näme", filter);
    EXPECT_EQ(DetectConfigFormat(ReadWholeFile(file)), ConfigFormat::Json);

    std::string message;
    const auto data = LoadFilterFile(file, message);
    EXPECT_TRUE(message.empty());
    EXPECT_EQ(data.name, "näme");
    EXPECT_TRUE((SameDefinition(data.filter, filter)));

    EXPECT_THROW(LoadFilterFile(dir.path / "missing.json", message), std::runtime_error);
    { std::ofstream(dir.path / "other.json") << "{\"something\": 1}"; }
    EXPECT_THROW(LoadFilterFile(dir.path / "other.json", message), std::runtime_error);
    { std::ofstream(dir.path / "text.json") << "just text"; }
    EXPECT_THROW(LoadFilterFile(dir.path / "text.json", message), std::runtime_error);
}

// the session files: the golden files of the old version, read with the legacy reader
TEST(DebugViewPlusPlusTest, LegacySessionReaderReadsTheGoldenFiles)
{
    for (const std::string file : {"session_input.dbconf", "session_saved_by_app.dbconf"})
    {
        SCOPED_TRACE(file);
        const auto config = SessionConfigFromLegacyXml(ReadTextFile(TestDataFile(file)));
        EXPECT_FALSE(config.autoNewline);
        EXPECT_TRUE(config.linkViews);

        ASSERT_EQ(config.views.size(), 2);
        const auto& first = config.views[0];
        EXPECT_EQ(first.name, "Errors");
        EXPECT_TRUE(first.clockTime);
        EXPECT_FALSE(first.processColors);
        EXPECT_EQ(first.filters.messageFilters.size(), 10u);
        EXPECT_EQ(first.filters.processFilters.size(), 2u);
        EXPECT_EQ(first.filters.messageFilters[3].bgColor, Colors::Auto);
        EXPECT_EQ(first.filters.messageFilters[3].text, "id=(\\d+)");

        ASSERT_TRUE(first.columns.has_value());
        ASSERT_EQ(first.columns->size(), 7u);
        EXPECT_EQ((*first.columns)[1].index, 1);
        EXPECT_EQ(*(*first.columns)[1].width, 111);
        EXPECT_EQ(*(*first.columns)[3].enable, false);
        EXPECT_EQ(*(*first.columns)[6].width, 1234);

        const auto& second = config.views[1];
        EXPECT_EQ(second.name, "Überblick: errors & warnings");
        EXPECT_FALSE(second.clockTime);
        EXPECT_TRUE(second.processColors);
        EXPECT_TRUE(second.filters.messageFilters.empty());
        // the file the application saved has the columns of the second view, the hand written one does not
        EXPECT_EQ(second.columns.has_value(), (file == "session_saved_by_app.dbconf"));

        ASSERT_EQ(config.sources.size(), 2);
        EXPECT_EQ(config.sources[0].type, SourceType::Udp);
        EXPECT_EQ(config.sources[0].port, 2021);
        EXPECT_FALSE(config.sources[0].enabled);
        EXPECT_EQ(config.sources[0].description, "Test UDP source");
        EXPECT_EQ(config.sources[1].type, SourceType::DebugViewAgent);
        EXPECT_EQ(config.sources[1].address, "build-server.example.org");
    }
}

TEST(DebugViewPlusPlusTest, SessionConfigJsonRoundTrip)
{
    for (const std::string file : {"session_input.dbconf", "session_saved_by_app.dbconf"})
    {
        SCOPED_TRACE(file);
        const auto config = SessionConfigFromLegacyXml(ReadTextFile(TestDataFile(file)));
        const auto json = SessionConfigToJson(config);
        EXPECT_EQ(DetectConfigFormat(json), ConfigFormat::Json);

        const auto again = SessionConfigFromJson(json);
        EXPECT_EQ(SessionConfigToJson(again), json); // nothing is lost or changed
        ASSERT_EQ(again.views.size(), config.views.size());
        for (size_t i = 0; i < config.views.size(); ++i)
        {
            EXPECT_EQ(again.views[i].name, config.views[i].name);
            EXPECT_TRUE((SameDefinition(again.views[i].filters, config.views[i].filters)));
            EXPECT_EQ(again.views[i].columns.has_value(), config.views[i].columns.has_value());
        }
        ASSERT_EQ(again.sources.size(), config.sources.size());
        EXPECT_EQ(again.sources[1].address, config.sources[1].address);
    }
}

TEST(DebugViewPlusPlusTest, SessionConfigKeepsTheDpiOfTheColumnWidths)
{
    SessionConfig config;
    config.dpi = 144;
    const auto again = SessionConfigFromJson(SessionConfigToJson(config));
    ASSERT_TRUE(again.dpi.has_value());
    EXPECT_EQ(*again.dpi, 144);

    // a file of an older version has no DPI: the widths are taken as they are
    EXPECT_FALSE(SessionConfigFromJson(R"({"version": 2, "views": []})").dpi.has_value());
    EXPECT_FALSE(SessionConfigFromJson(R"({"version": 2, "dpi": 0, "views": []})").dpi.has_value());
}

TEST(DebugViewPlusPlusTest, LegacySessionViewsAndSourcesAreOrderedByIndex)
{
    const auto config = SessionConfigFromLegacyXml(
        "<DebugViewPP><AutoNewline>true</AutoNewline><LinkViews>false</LinkViews><Views>"
        "<View><Index>1</Index><Name>second</Name><ClockTime>true</ClockTime><ProcessColors>false</ProcessColors><MessageFilters/><ProcessFilters/></View>"
        "<View><Index>0</Index><Name>first</Name><ClockTime>false</ClockTime><ProcessColors>true</ProcessColors><MessageFilters/><ProcessFilters/>"
        "<Columns><Column><Index>2</Index><Width>50</Width></Column><Column><Enable>true</Enable></Column></Columns></View>"
        "</Views><Sources>"
        "<Source><Index>1</Index><Enabled>true</Enabled><Description>b</Description><SourceType>File</SourceType><Address></Address><Port>0</Port></Source>"
        "<Source><Index>0</Index><Enabled>false</Enabled><Description>a</Description><SourceType>System</SourceType><Address></Address><Port>0</Port></Source>"
        "</Sources></DebugViewPP>");
    EXPECT_TRUE(config.autoNewline);
    EXPECT_FALSE(config.linkViews);
    ASSERT_EQ(config.views.size(), 2);
    EXPECT_EQ(config.views[0].name, "first");
    EXPECT_EQ(config.views[1].name, "second");
    EXPECT_FALSE(config.views[1].columns.has_value());

    // a column without an index is skipped, the fields that are missing stay unset
    ASSERT_TRUE(config.views[0].columns.has_value());
    ASSERT_EQ(config.views[0].columns->size(), 1u);
    EXPECT_EQ((*config.views[0].columns)[0].index, 2);
    EXPECT_EQ(*(*config.views[0].columns)[0].width, 50);
    EXPECT_FALSE((*config.views[0].columns)[0].enable.has_value());
    EXPECT_FALSE((*config.views[0].columns)[0].order.has_value());

    ASSERT_EQ(config.sources.size(), 2);
    EXPECT_EQ(config.sources[0].description, "a");
    EXPECT_EQ(config.sources[1].description, "b");

    // Sources is optional
    const auto noSources = SessionConfigFromLegacyXml(
        "<DebugViewPP><AutoNewline>true</AutoNewline><LinkViews>false</LinkViews><Views/></DebugViewPP>");
    EXPECT_TRUE(noSources.views.empty());
    EXPECT_TRUE(noSources.sources.empty());
}

TEST(DebugViewPlusPlusTest, SessionConfigErrors)
{
    EXPECT_THROW(SessionConfigFromLegacyXml(""), std::runtime_error);
    EXPECT_THROW(SessionConfigFromLegacyXml("<Other/>"), std::runtime_error);
    EXPECT_THROW(SessionConfigFromLegacyXml("<DebugViewPP><AutoNewline>maybe</AutoNewline><LinkViews>true</LinkViews><Views/></DebugViewPP>"), std::runtime_error);
    EXPECT_THROW(SessionConfigFromLegacyXml("<DebugViewPP><AutoNewline>true</AutoNewline><LinkViews>true</LinkViews></DebugViewPP>"), std::runtime_error); // no Views
    EXPECT_THROW(SessionConfigFromJson(""), std::runtime_error);
    EXPECT_THROW(SessionConfigFromJson("[]"), std::runtime_error);
    EXPECT_THROW(SessionConfigFromJson(R"({"version": 3})"), std::runtime_error);
    EXPECT_THROW(SessionConfigFromJson(R"({"views": {}})"), std::runtime_error);
    EXPECT_THROW(SessionConfigFromJson(R"({"views": [{"clockTime": true}]})"), std::runtime_error); // no name
    EXPECT_THROW(SessionConfigFromJson(R"({"views": [{"name": 5}]})"), std::runtime_error);
    EXPECT_THROW(SessionConfigFromJson(R"({"views": [{"name": "a", "columns": [{"width": 1}]}]})"), std::runtime_error); // column without index
    EXPECT_THROW(SessionConfigFromJson(R"({"sources": [{"description": "a", "type": "no such type"}]})"), std::exception);

    // the minimum is fine
    const auto minimal = SessionConfigFromJson("{}");
    EXPECT_TRUE(minimal.views.empty());
    const auto view = SessionConfigFromJson(R"({"views": [{"name": "a"}]})");
    ASSERT_EQ(view.views.size(), 1);
    EXPECT_TRUE(view.views[0].clockTime);
    EXPECT_FALSE(view.views[0].columns.has_value());
}

TEST(DebugViewPlusPlusTest, LegacySessionFileIsConvertedWhenLoaded)
{
    TempDirectory dir;
    const auto file = dir.path / "mine.dbconf";
    std::filesystem::copy_file(TestDataFile("session_saved_by_app.dbconf"), file);
    const auto original = ReadWholeFile(file);

    std::string message;
    const auto config = LoadSessionFile(file, message);
    EXPECT_EQ(config.views.size(), 2u);
    EXPECT_FALSE(message.empty());

    // the same name is JSON now, the XML is kept
    EXPECT_EQ(DetectConfigFormat(ReadWholeFile(file)), ConfigFormat::Json);
    ASSERT_TRUE(std::filesystem::exists(dir.path / "mine.dbconf.archived"));
    EXPECT_EQ(ReadWholeFile(dir.path / "mine.dbconf.archived"), original);

    std::string secondMessage;
    const auto again = LoadSessionFile(file, secondMessage);
    EXPECT_TRUE(secondMessage.empty());
    EXPECT_EQ(SessionConfigToJson(again), SessionConfigToJson(config));

    // saving and loading
    SaveSessionFile(dir.path / "saved.dbconf", config);
    EXPECT_EQ((SessionConfigToJson(LoadSessionFile(dir.path / "saved.dbconf", secondMessage))), SessionConfigToJson(config));
    EXPECT_THROW(LoadSessionFile(dir.path / "missing.dbconf", message), std::runtime_error);
    { std::ofstream(dir.path / "text.dbconf") << "not a configuration"; }
    EXPECT_THROW(LoadSessionFile(dir.path / "text.dbconf", message), std::runtime_error);
}

// the regular expressions of the filters: PCRE2
TEST(DebugViewPlusPlusTest, RegexSearch)
{
    EXPECT_TRUE(Regex("error", true).Search("An ERROR occurred"));
    EXPECT_FALSE(Regex("error", false).Search("An ERROR occurred")); // RegexCase
    EXPECT_TRUE(Regex("ERROR", false).Search("An ERROR occurred"));
    EXPECT_FALSE(Regex("^error", true).Search("An error occurred"));
    EXPECT_TRUE(Regex("occurred$", true).Search("An error occurred"));
    EXPECT_FALSE(Regex("occurred$", true).Search("An error occurred\n")); // like ECMAScript: $ is the end of the text
    EXPECT_TRUE(Regex(R"(\d+\.\d+)", true).Search("version 1.22"));
    EXPECT_TRUE(Regex("a.c", true).Search("abc"));
    EXPECT_FALSE(Regex("a.c", true).Search("a\nc"));
    EXPECT_TRUE(Regex("", true).Search("anything")); // the empty pattern matches everything
    EXPECT_TRUE(Regex().Search(""));
    EXPECT_TRUE(Regex().Search("anything"));
    EXPECT_TRUE(Regex("a|b", true).Search("xxb"));
    EXPECT_FALSE(Regex("x", true).Search(""));

    // the patterns of the Simple and Wildcard filters
    EXPECT_TRUE(Regex(MakePattern(MatchType::Simple, "a.b(c)[d]{e}+*?|^$\\"), true).Search("x a.b(c)[d]{e}+*?|^$\\ y"));
    EXPECT_FALSE(Regex(MakePattern(MatchType::Simple, "a.b"), true).Search("axb"));
    EXPECT_TRUE(Regex(MakePattern(MatchType::Wildcard, "error*done"), true).Search("error it is done"));
    EXPECT_TRUE(Regex(MakePattern(MatchType::Wildcard, "a?c"), true).Search("abc"));
    EXPECT_FALSE(Regex(MakePattern(MatchType::Wildcard, "a?c"), true).Search("ac"));

    // bytes that are not text
    EXPECT_TRUE(Regex("b", true).Search(std::string("a\0b", 3)));
    EXPECT_TRUE(Regex("caf", true).Search("caf\xE9 invalid utf-8"));
}

// #411
TEST(DebugViewPlusPlusTest, RegexLookbehindAndOtherPcre2Syntax)
{
    RegexMatch match;

    EXPECT_TRUE(Regex(R"((?<=id=)\d+)", true).Search("request id=4711 done", match));
    EXPECT_EQ(match.Group(), "4711");
    EXPECT_EQ(match.Position(), 11u);

    EXPECT_TRUE(Regex(R"((?<!id=)\d+)", true).Search("id=12 and 34", match));
    EXPECT_EQ(match.Group(), "2"); // the "1" follows "id=", the "2" does not
    EXPECT_FALSE(Regex(R"((?<=id=)\d+)", true).Search("no number: id=x"));

    EXPECT_TRUE(Regex(R"(foo(?=bar))", true).Search("foobar", match)); // lookahead
    EXPECT_EQ(match.Group(), "foo");
    EXPECT_FALSE(Regex(R"(foo(?!bar))", true).Search("foobar"));
    EXPECT_TRUE(Regex(R"((\w)\1)", true).Search("hello")); // backreference
    EXPECT_FALSE(Regex(R"((\w)\1)", true).Search("helo"));
    EXPECT_TRUE(Regex(R"((?<word>\w+) \k<word>)", true).Search("this is is a test")); // named group
    EXPECT_TRUE(Regex(R"(foo\Kbar)", true).Search("foobar", match));
    EXPECT_EQ(match.Group(), "bar");
    EXPECT_TRUE(Regex(R"((?i)ERROR(?-i)X)", false).Search("errorX"));
}

TEST(DebugViewPlusPlusTest, RegexGroups)
{
    RegexMatch match;
    Regex groups(R"((\w+)=(\d+)(;(x))?)", true);
    EXPECT_TRUE(groups.Search("name=42;x other", match));
    ASSERT_EQ(match.size(), 5u); // the whole match and 4 groups
    EXPECT_EQ(match.Group(0), "name=42;x");
    EXPECT_EQ(match.Group(1), "name");
    EXPECT_EQ(match.Group(2), "42");
    EXPECT_EQ(match.Group(3), ";x");
    EXPECT_EQ(match.Group(4), "x");
    EXPECT_FALSE(match.Matched(9));

    EXPECT_TRUE(groups.Search("name=42 other", match));
    ASSERT_EQ(match.size(), 5u); // groups that did not take part are there, and empty
    EXPECT_EQ(match.Group(0), "name=42");
    EXPECT_TRUE(match.Matched(2));
    EXPECT_FALSE(match.Matched(3));
    EXPECT_FALSE(match.Matched(4));
    EXPECT_EQ(match.Group(4), "");
    EXPECT_EQ(match.Length(4), 0u);

    // MatchKey of RegexGroups: the groups, lower case, and of the others: the whole match
    EXPECT_EQ(MatchKey(match, MatchType::RegexGroups), std::string("name\0" "42\0\0", 9)); // a group that did not take part is empty
    EXPECT_EQ(MatchKey(match, MatchType::Regex), "name=42");
    RegexMatch noGroups;
    EXPECT_TRUE(Regex("ABC", true).Search("xAbCx", noGroups));
    EXPECT_EQ(MatchKey(noGroups, MatchType::RegexGroups), "abc");
}

TEST(DebugViewPlusPlusTest, RegexSearchFromAnOffset)
{
    RegexMatch match;
    Regex lookbehind(R"((?<=a)b)", true);
    EXPECT_TRUE(lookbehind.Search("ab", match, 1)); // the 'a' before the offset is seen
    EXPECT_EQ(match.Position(), 1u);
    EXPECT_FALSE(Regex("^b", true).Search("ab", match, 1)); // and ^ is not at the offset
    EXPECT_TRUE(Regex(R"(\bb)", true).Search("a b", match, 2));
    EXPECT_FALSE(Regex("a", true).Search("a", match, 5)); // after the end
    EXPECT_TRUE(Regex("", true).Search("abc", match, 3));
    EXPECT_FALSE(Regex("", true).Search("abc", match, 4));
}

TEST(DebugViewPlusPlusTest, RegexForEachMatch)
{
    std::vector<std::string> found;
    Regex(R"(\d+)", true).ForEachMatch("a1 bb22 ccc333", [&](const RegexMatch& m) { found.push_back(std::string(m.Group())); });
    EXPECT_EQ(found, (std::vector<std::string>{"1", "22", "333"}));

    // matches without length are found once per position, and the search ends
    found.clear();
    Regex("x*", true).ForEachMatch("axxb", [&](const RegexMatch& m) { found.push_back(std::string(m.Group())); });
    EXPECT_EQ(found, (std::vector<std::string>{"", "xx", "", ""}));

    found.clear();
    Regex(R"((?<=\d)[a-z])", true).ForEachMatch("1a 2b c3d", [&](const RegexMatch& m) { found.push_back(std::string(m.Group())); });
    EXPECT_EQ(found, (std::vector<std::string>{"a", "b", "d"}));

    int count = 0;
    Regex("a", true).ForEachMatch("", [&](const RegexMatch&) { ++count; });
    EXPECT_EQ(count, 0);
}

TEST(DebugViewPlusPlusTest, RegexErrors)
{
    EXPECT_THROW(Regex("(", true), RegexError);
    EXPECT_THROW(Regex("[a-", true), RegexError);
    EXPECT_THROW(Regex("*a", true), RegexError);
    EXPECT_THROW(Regex(R"((?<=a+)b)", true), RegexError); // lookbehind must have a fixed length
    EXPECT_THROW(Regex(R"(\1)", true), RegexError);

    try
    {
        Regex("ab(cd", true);
        FAIL() << "no exception";
    }
    catch (const RegexError& error)
    {
        EXPECT_NE(std::string(error.what()).find("missing closing parenthesis"), std::string::npos) << error.what();
        EXPECT_EQ(error.offset(), 5u);
    }
    EXPECT_NO_THROW(Regex("a{", true)); // a '{' that is not a quantifier is a character
}

TEST(DebugViewPlusPlusTest, RegexCopiesAndThreads)
{
    Regex original(R"(a+b)", true);
    Regex copy = original;
    Regex assigned;
    assigned = original;
    EXPECT_TRUE(copy.Search("xaab"));
    EXPECT_TRUE(assigned.Search("xaab"));
    EXPECT_FALSE(original.Search("xaac"));

    std::atomic<int> matches{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t)
    {
        threads.emplace_back([&] {
            RegexMatch match;
            for (int i = 0; i < 20000; ++i)
            {
                if (original.Search("xxaaab", match) && match.Group() == "aaab")
                {
                    ++matches;
                }
            }
        });
    }
    for (auto& thread : threads)
    {
        thread.join();
    }
    EXPECT_EQ(matches, 80000);
}

TEST(DebugViewPlusPlusTest, RegexThatBacktracksWithoutEndIsNoMatch)
{
    // (a+)+b on a long text of a's takes exponential time, the match limit ends it
    const auto start = std::chrono::steady_clock::now();
    EXPECT_FALSE(Regex("^(a+)+b", true).Search(std::string(60, 'a') + "c"));
    EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::seconds(5));
}

// the filters use the regular expressions
TEST(DebugViewPlusPlusTest, FilterWithLookbehind)
{
    std::vector<Filter> include;
    include.push_back(MakeFilter(R"((?<=user=)admin)", MatchType::Regex, FilterType::Include));
    MatchColors colors;
    EXPECT_TRUE(IsIncluded(include, "login user=admin ok", colors));
    EXPECT_FALSE(IsIncluded(include, "login admin ok", colors));

    std::vector<Filter> exclude;
    exclude.push_back(MakeFilter(R"((?<!not )interesting)", MatchType::Regex, FilterType::Exclude));
    EXPECT_FALSE(IsIncluded(exclude, "this is interesting", colors));
    EXPECT_TRUE(IsIncluded(exclude, "this is not interesting", colors));

    // a token filter with an automatic color: one color per value, here the value after 'id='
    std::vector<Filter> token;
    token.push_back(MakeFilter(R"((?<=id=)\d+)", MatchType::Regex, FilterType::Token, Colors::Auto, Colors::Auto));
    MatchColors tokenColors;
    EXPECT_TRUE(IsIncluded(token, "id=12 id=34 id=12", tokenColors));
    EXPECT_EQ(tokenColors.size(), 2u);
    EXPECT_TRUE(tokenColors.count("12"));
    EXPECT_TRUE(tokenColors.count("34"));

    std::vector<Filter> groups;
    groups.push_back(MakeFilter(R"((\w+)@(\w+))", MatchType::RegexGroups, FilterType::Token, Colors::Auto, Colors::Auto));
    MatchColors groupColors;
    EXPECT_TRUE(IsIncluded(groups, "mail a@b and A@B", groupColors));
    EXPECT_EQ(groupColors.size(), 1u); // the key is the groups in lower case
}

TEST(DebugViewPlusPlusTest, FilterSameDefinition)
{
    LogFilter a;
    a.messageFilters.push_back(Filter("error", MatchType::Simple, FilterType::Include));
    a.messageFilters.push_back(Filter("noise.*", MatchType::Regex, FilterType::Exclude, RGB(1, 2, 3), RGB(4, 5, 6)));
    a.processFilters.push_back(Filter("my.exe", MatchType::Simple, FilterType::Highlight, RGB(255, 0, 0), RGB(0, 0, 0)));

    LogFilter same = a;
    EXPECT_TRUE((SameDefinition(a, same)));
    EXPECT_TRUE((SameDefinition(LogFilter(), LogFilter())));

    // the state of a filter is not a difference, it is not part of the definition
    same.messageFilters[0].matched = true;
    EXPECT_TRUE((SameDefinition(a, same)));

    // everything that decides what is shown or how is
    auto changed = [&](auto modify) {
        LogFilter b = a;
        modify(b);
        return !SameDefinition(a, b);
    };
    EXPECT_TRUE(changed([](LogFilter& f) { f.messageFilters[0].text = "errors"; }));
    EXPECT_TRUE(changed([](LogFilter& f) { f.messageFilters[0].filterType = FilterType::Exclude; }));
    EXPECT_TRUE(changed([](LogFilter& f) { f.messageFilters[1].matchType = MatchType::Simple; }));
    EXPECT_TRUE((changed([](LogFilter& f) { f.messageFilters[1].bgColor = RGB(9, 9, 9); })));
    EXPECT_TRUE((changed([](LogFilter& f) { f.messageFilters[1].fgColor = RGB(9, 9, 9); })));
    EXPECT_TRUE(changed([](LogFilter& f) { f.messageFilters[0].enable = false; }));
    EXPECT_TRUE(changed([](LogFilter& f) { f.messageFilters.pop_back(); }));
    EXPECT_TRUE(changed([](LogFilter& f) { f.processFilters.clear(); }));
    EXPECT_TRUE((changed([](LogFilter& f) { std::swap(f.messageFilters[0], f.messageFilters[1]); }))); // the order can matter
}

TEST(DebugViewPlusPlusTest, ActiveIncludeExcludeIsDetectedAndRemoved)
{
    LogFilter empty;
    EXPECT_TRUE(!HasActiveIncludeExclude(empty));
    EXPECT_TRUE(RemoveActiveIncludeExclude(empty) == 0u);

    // only the other types, or the disabled filters: nothing is active
    LogFilter others;
    others.messageFilters.push_back(Filter("a", MatchType::Simple, FilterType::Highlight));
    others.messageFilters.push_back(Filter("b", MatchType::Simple, FilterType::Token));
    others.processFilters.push_back(Filter("c.exe", MatchType::Simple, FilterType::Track));
    others.processFilters.push_back(Filter("d.exe", MatchType::Simple, FilterType::Once));
    others.messageFilters.push_back(Filter("off", MatchType::Simple, FilterType::Include, RGB(255, 255, 255), RGB(0, 0, 0), false));
    others.processFilters.push_back(Filter("off.exe", MatchType::Simple, FilterType::Exclude, RGB(255, 255, 255), RGB(0, 0, 0), false));
    EXPECT_TRUE(!HasActiveIncludeExclude(others));
    LogFilter untouched = others;
    EXPECT_TRUE(RemoveActiveIncludeExclude(untouched) == 0u);
    EXPECT_TRUE((SameDefinition(others, untouched)));

    // one active Include or Exclude in either list is enough
    for (auto type : {FilterType::Include, FilterType::Exclude})
    {
        LogFilter inMessages = others;
        inMessages.messageFilters.push_back(Filter("x", MatchType::Simple, type));
        EXPECT_TRUE(HasActiveIncludeExclude(inMessages));
        LogFilter inProcesses = others;
        inProcesses.processFilters.push_back(Filter("x.exe", MatchType::Simple, type));
        EXPECT_TRUE(HasActiveIncludeExclude(inProcesses));
    }

    // removal: both lists, the active Include and Exclude only, the rest keeps its order
    LogFilter filter = others;
    filter.messageFilters.insert(filter.messageFilters.begin() + 1, Filter("inc", MatchType::Simple, FilterType::Include));
    filter.messageFilters.push_back(Filter("exc", MatchType::Regex, FilterType::Exclude));
    filter.processFilters.insert(filter.processFilters.begin(), Filter("p.exe", MatchType::Simple, FilterType::Exclude));
    EXPECT_TRUE(RemoveActiveIncludeExclude(filter) == 3u);
    EXPECT_TRUE(!HasActiveIncludeExclude(filter));
    EXPECT_TRUE((SameDefinition(others, filter)));
}

// the filters added from a context menu live with the view: they are not written in the registry, the others are, without a gap
TEST(DebugViewPlusPlusTest, TemporaryFiltersAreNotSavedInTheRegistry)
{
    const wchar_t* path = L"Software\\DebugViewppTest-TemporaryFilters";
    RegDeleteTreeW(HKEY_CURRENT_USER, path);
    {
        CRegKey reg;
        ASSERT_TRUE(reg.Create(HKEY_CURRENT_USER, path) == ERROR_SUCCESS);

        std::vector<Filter> filters;
        filters.push_back(Filter("kept1", MatchType::Simple, FilterType::Include));
        filters.push_back(Filter("menu", MatchType::Simple, FilterType::Exclude));
        filters.push_back(Filter("kept2", MatchType::Simple, FilterType::Highlight, RGB(1, 2, 3)));
        filters.push_back(Filter("menu2", MatchType::Simple, FilterType::Highlight));
        filters[1].temporary = true;
        filters[3].temporary = true;
        SaveFilterSettings(filters, reg);

        std::vector<Filter> loaded;
        LoadFilterSettings(loaded, reg);
        ASSERT_TRUE(loaded.size() == 2u);
        EXPECT_TRUE(loaded[0].text == "kept1" && loaded[0].filterType == FilterType::Include);
        EXPECT_TRUE(loaded[1].text == "kept2" && loaded[1].bgColor == RGB(1, 2, 3));
        EXPECT_TRUE(!loaded[0].temporary && !loaded[1].temporary);
    }
    RegDeleteTreeW(HKEY_CURRENT_USER, path);
}

// #278: undo and redo of changes of the filters
TEST(DebugViewPlusPlusTest, UndoRedoStackTest)
{
    UndoRedoStack<std::string> history;
    std::string state = "none";
    EXPECT_FALSE(history.CanUndo());
    EXPECT_FALSE(history.CanRedo());
    EXPECT_FALSE(history.Undo(state)); // nothing to undo, nothing changes
    EXPECT_EQ(state, "none");
    EXPECT_FALSE(history.Redo(state));

    // three changes
    history.Push(state);
    state = "exclude A";
    history.Push(state);
    state = "exclude A, include B";
    history.Push(state);
    state = "exclude A, include B, highlight C";

    // undo them one by one
    EXPECT_TRUE(history.Undo(state));
    EXPECT_EQ(state, ("exclude A, include B"));
    EXPECT_TRUE(history.Undo(state));
    EXPECT_EQ(state, "exclude A");
    EXPECT_TRUE(history.CanRedo());

    // and redo one
    EXPECT_TRUE(history.Redo(state));
    EXPECT_EQ(state, ("exclude A, include B"));

    // a new change forgets what could be redone
    history.Push(state);
    state = "exclude A, include B, token D";
    EXPECT_FALSE(history.CanRedo());
    EXPECT_TRUE(history.Undo(state));
    EXPECT_EQ(state, ("exclude A, include B"));
    EXPECT_TRUE(history.Undo(state));
    EXPECT_EQ(state, "exclude A");
    EXPECT_TRUE(history.Undo(state));
    EXPECT_EQ(state, "none");
    EXPECT_FALSE(history.CanUndo());

    // only the last changes are remembered
    UndoRedoStack<int> limited(3);
    int value = 0;
    for (int i = 1; i <= 10; ++i)
    {
        limited.Push(value);
        value = i;
    }
    int undone = 0;
    while (limited.Undo(value))
    {
        ++undone;
    }
    EXPECT_EQ(undone, 3);
    EXPECT_EQ(value, 7); // the state before the last three changes

    history.Clear();
    EXPECT_FALSE(history.CanUndo());
}

// #368: the colors of the dark theme (the colors come from the palette of Colors::Refresh)
TEST(DebugViewPlusPlusTest, DarkThemeColors)
{
    auto brightness = [](COLORREF c) { return (GetRValue(c) * 299 + GetGValue(c) * 587 + GetBValue(c) * 114) / 1000; };

    // the light theme has the system colors, colors are not changed
    Colors::Refresh(ThemeKind::Light);
    const COLORREF lightBackGround = Colors::WindowBackground();
    const COLORREF lightText = Colors::Text();
    EXPECT_EQ(lightBackGround, ::GetSysColor(COLOR_WINDOW));
    EXPECT_EQ((Colors::Adapt(RGB(200, 230, 250))), (RGB(200, 230, 250)));
    EXPECT_EQ((Colors::TextOn(RGB(200, 230, 250))), lightText);

    Colors::Refresh(ThemeKind::Dark);
    EXPECT_LT(brightness(Colors::WindowBackground()), 80);
    EXPECT_GT(brightness(Colors::Text()), 160);
    EXPECT_GT(brightness(Colors::SelectionText()), brightness(Colors::SelectionBackground())); // selected lines can be read (dark: light text on dark background)

    // light colors (random colors for processes and matches are light) are made dark, the text on them is light
    const COLORREF pastel = RGB(250, 240, 200);
    const COLORREF adapted = Colors::Adapt(pastel);
    EXPECT_LT(brightness(adapted), 120);
    EXPECT_GT(GetRValue(adapted), GetBValue(adapted)); // the hue is kept
    EXPECT_GT(brightness(Colors::TextOn(adapted)), 160);

    // the pastels of every hue end up in the same dark band, with light text
    for (int i = 0; i < 50; ++i)
    {
        const COLORREF dark = Colors::Adapt(GetRandomProcessColor());
        EXPECT_GT(brightness(dark), 25) << i;
        EXPECT_LT(brightness(dark), 90) << i;
        EXPECT_GT(brightness(Colors::TextOn(dark)), 160) << i;
    }

    // the text color contrasts with the background, also for the colors that are not adapted (colors of filters)
    EXPECT_EQ((Colors::TextOn(RGB(255, 255, 200))), (RGB(0, 0, 0)));
    EXPECT_GT((brightness(Colors::TextOn(RGB(20, 20, 20)))), 200);
    EXPECT_NE(brightness(Colors::TextOn(Colors::FindHighlightBackground())), brightness(Colors::FindHighlightBackground())); // not unreadable

    // back to the system colors
    Colors::Refresh(ThemeKind::Light);
    EXPECT_EQ(Colors::WindowBackground(), lightBackGround);
    EXPECT_EQ(Colors::Text(), lightText);
}

// sizes are scaled for the monitor (#321)
TEST(DebugViewPlusPlusTest, DpiScaling)
{
    EXPECT_EQ((Win32::ScaleToDpi(16, 96)), 16); // 100%
    EXPECT_EQ((Win32::ScaleToDpi(16, 120)), 20); // 125%
    EXPECT_EQ((Win32::ScaleToDpi(16, 144)), 24); // 150%
    EXPECT_EQ((Win32::ScaleToDpi(100, 192)), 200); // 200%
    EXPECT_EQ((Win32::ScaleToDpi(0, 144)), 0);

    // moving from one monitor to another, and back, gives the same size
    EXPECT_EQ((Win32::ScaleBetweenDpi(60, 96, 144)), 90);
    EXPECT_EQ((Win32::ScaleBetweenDpi(90, 144, 96)), 60);
    EXPECT_EQ((Win32::ScaleBetweenDpi(-12, 96, 144)), -18); // the height of a font is negative
    EXPECT_EQ((Win32::ScaleBetweenDpi(60, 0, 144)), 60); // an unknown DPI does not scale

    const RECT scaled = Win32::ScaleRectBetweenDpi(RECT{10, 20, 70, 80}, 96, 192);
    EXPECT_EQ(scaled.left, 20);
    EXPECT_EQ(scaled.top, 40);
    EXPECT_EQ(scaled.right, 140);
    EXPECT_EQ(scaled.bottom, 160);
    const RECT touching = Win32::ScaleRectBetweenDpi(RECT{0, 0, 33, 33}, 192, 120); // the edges are scaled: rectangles that touch still touch
    EXPECT_EQ(touching.right, Win32::ScaleBetweenDpi(33, 192, 120));

    NONCLIENTMETRICSW metrics = {};
    ASSERT_TRUE(Win32::GetNonClientMetricsForDpi(192, metrics));
    NONCLIENTMETRICSW metrics96 = {};
    ASSERT_TRUE(Win32::GetNonClientMetricsForDpi(96, metrics96));
    EXPECT_LT(metrics.lfMenuFont.lfHeight, metrics96.lfMenuFont.lfHeight); // negative heights: the font is bigger at 192 DPI
    EXPECT_NEAR(metrics.lfMenuFont.lfHeight, 2 * metrics96.lfMenuFont.lfHeight, 1);

    // there is always a DPI, also without a window
    EXPECT_GE(Win32::GetDpiForWindow(nullptr), 48u);
    EXPECT_GE(Win32::GetDpiForWindow(::GetDesktopWindow()), 48u);
}

// SetPrivilege reports if the privilege could be changed, it is not an error when the token does not have the privilege (#412)
TEST(DebugViewPlusPlusTest, SetPrivilegeReportsMissingPrivilege)
{
    // every account has this privilege, and it is enabled by default
    EXPECT_TRUE((Win32::SetPrivilege(SE_CHANGE_NOTIFY_NAME, true)));

    // only the system has this privilege, an administrator does not
    EXPECT_FALSE((Win32::SetPrivilege(SE_TCB_NAME, true)));
}

TEST(DebugViewPlusPlusTest, HandleTest)
{
    static const HANDLE nullHandle = nullptr;

    HANDLE rawHandle = ::OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, GetCurrentProcessId());
    Win32::Handle handle(rawHandle);
    {
        EXPECT_EQ(handle.get(), rawHandle);
        Win32::Handle handle1(std::move(handle));
        EXPECT_EQ(handle.get(), nullHandle);
        EXPECT_EQ(handle1.get(), rawHandle);
        {
            Win32::Handle handle2(std::move(handle1));
            handle2.release();
            EXPECT_EQ(handle2.get(), nullHandle);
        }
        EXPECT_EQ(handle1.get(), nullHandle);
    }

    {
        Win32::Handle handle1;
        {
            HANDLE zero = nullptr;
            Win32::Handle zeroHandle(zero);
            EXPECT_EQ(zeroHandle.get(), nullHandle);
            handle1 = std::move(zeroHandle);
            EXPECT_EQ(zeroHandle.get(), nullHandle);
            EXPECT_EQ(handle1.get(), nullHandle);
        }
        // this scope ensures having a Handle leave scope that had its guts ripped out by std::move
        // will not cause nullpointers or exeptions
    }
}

TEST(DebugViewPlusPlusTest, LineBufferTest1)
{
    TestLineBuffer buffer(64);
    FILETIME ft;
    ft.dwLowDateTime = 42;
    ft.dwHighDateTime = 43;
    buffer.Add(42.0, ft, nullptr, "test", nullptr);

    auto lines = buffer.GetLines();
    auto& line = lines[0];
    EXPECT_EQ(line.time, 42.0);
    EXPECT_EQ(line.systemTime.dwLowDateTime, DWORD(42));
    EXPECT_EQ(line.systemTime.dwHighDateTime, DWORD(43));
    EXPECT_TRUE(buffer.Empty());
}

TEST(DebugViewPlusPlusTest, LineBufferTest2) // this test overflows a GUI test runner with log-output, locking it up temporarily
{
    TestLineBuffer buffer(600);
    Timer timer;
    std::cout << "LineBufferTest2 running..." << std::endl;
    for (int j = 0; j < 100; ++j)
    {
        // SCOPED_TRACE(::testing::Message() << "j: " << j << "\n");

        for (int i = 0; i < 17; ++i)
        {
            // SCOPED_TRACE(::testing::Message() << "i: " << i << "\n");
            FILETIME ft;
            ft.dwLowDateTime = 43;
            ft.dwHighDateTime = 44;
            buffer.Add(42.0, ft, nullptr, "test", nullptr);
        }

        auto lines = buffer.GetLines();
        EXPECT_EQ(lines.size(), 17);
        for (auto& line : lines)
        {
            EXPECT_EQ(line.time, 42.0);
            EXPECT_EQ(line.systemTime.dwLowDateTime, DWORD(43));
            EXPECT_EQ(line.systemTime.dwHighDateTime, DWORD(44));
        }
    }
}

TEST(DebugViewPlusPlusTest, IndexedStorageRandomAccess)
{
    using namespace indexedstorage;

    size_t testSize = 10000;
    auto testMax = testSize - 1;

    std::mt19937 generator;
    std::uniform_int_distribution<size_t> distribution(0, testMax);
    SnappyStorage s;
    for (size_t i = 0; i < testSize; ++i)
        s.Add(GetTestString(i));

    // random access can be somewhat slow in debug-mode, this is expected behaviour
    bool failed = false;
    for (size_t i = 0; i < testSize / 10; ++i)
    {
        size_t j = distribution(generator); // generates number in the range 0..testMax
        if (s[j] != GetTestString(j))
        {
            failed = true;
            break;
        };
    }
    EXPECT_FALSE(failed);
}

TEST(DebugViewPlusPlusTest, IndexedStorageCompression)
{
    using namespace indexedstorage;

    // the memory allocator will mess up test results is < 64 kb is allocated
    // make sure SnappyStorage allocates at least ~500kb for reproducable results

    // this test is indicative only, on average the SnappyStorage should allocate at most 50% of memory compared to a normal vector.
    // since GetTestString returns an overly simpe-to-compress string, it will appear to perform insanely good.

    size_t testSize = 100000;
    VectorStorage v;
    SnappyStorage s;

    size_t m0 = ProcessInfo::GetPrivateBytes();

    for (size_t i = 0; i < testSize; ++i)
        v.Add(GetTestString(i));

    size_t m1 = ProcessInfo::GetPrivateBytes();
    size_t usedByVector = m1 - m0;
    SCOPED_TRACE(::testing::Message() << "VectorStorage requires: " << usedByVector / 1024 << " kB");

    for (size_t i = 0; i < testSize; ++i)
        s.Add(GetTestString(i));

    size_t m2 = ProcessInfo::GetPrivateBytes();
    size_t usedBySnappy = m2 - m1;

    SCOPED_TRACE(::testing::Message() << "SnappyStorage requires: " << usedBySnappy / 1024 << " kB (" << (100 * usedBySnappy) / usedByVector << "%)");
    EXPECT_GT(size_t(0.50 * usedByVector), usedBySnappy);
}

// execute as:
// "DebugviewppTest.exe" --gtest_filter=*LogSourcesReceiveMessages
TEST(DebugViewPlusPlusTest, IndexedStorageDropFront)
{
    using namespace indexedstorage;
    SnappyStorage storage;
    for (int i = 0; i < 1000; ++i)
    {
        storage.Add(std::to_string(i));
    }
    EXPECT_EQ(storage[0], "0"); // block 0 is the block that is read last, it must not be used after it was dropped

    // the block size is 400, so there are 2 complete blocks (0..799), the others are in the block that is being written
    EXPECT_EQ(storage.DropFront(100), 0u);   // not a complete block
    EXPECT_EQ(storage.DropFront(500), 400u); // one block
    EXPECT_EQ(storage[400], "400");
    EXPECT_EQ(storage[799], "799");
    EXPECT_EQ(storage[999], "999");

    EXPECT_EQ(storage.DropFront(100000), 400u); // only the complete blocks that are left
    EXPECT_EQ(storage[800], "800");
    EXPECT_EQ(storage[999], "999");

    // adding continues with the next index
    EXPECT_EQ(storage.Add("next"), 1000u);
    EXPECT_EQ(storage[1000], "next");
}

TEST(DebugViewPlusPlusTest, LogFileHistorySize)
{
    FILETIME time = {};

    // unlimited by default
    LogFile unlimited;
    for (int i = 0; i < 5000; ++i)
    {
        unlimited.Add(Message(i, time, 1, "process", std::to_string(i)));
    }
    EXPECT_EQ(unlimited.BeginIndex(), 0);
    EXPECT_EQ(unlimited.EndIndex(), 5000);
    EXPECT_EQ(unlimited.Count(), 5000);

    // with a history size the oldest messages are removed, the index of the others stays the same
    LogFile logFile;
    logFile.SetHistorySize(1000);
    for (int i = 0; i < 5000; ++i)
    {
        logFile.Add(Message(i, time, 1, "process", std::to_string(i)));
    }
    EXPECT_EQ(logFile.EndIndex(), 5000);
    EXPECT_GE(logFile.Count(), 1000);
    EXPECT_LT(logFile.Count(), 1000 + 400); // messages are removed in blocks of 400
    EXPECT_GT(logFile.BeginIndex(), 0);
    EXPECT_EQ(logFile.BeginIndex(), logFile.EndIndex() - logFile.Count());
    EXPECT_EQ(logFile[logFile.BeginIndex()].text, std::to_string(logFile.BeginIndex()));
    EXPECT_EQ(logFile[4999].text, "4999");
    EXPECT_EQ(logFile[4500].text, "4500");

    // a lower history size removes messages at once
    unlimited.SetHistorySize(500);
    EXPECT_EQ(unlimited.EndIndex(), 5000);
    EXPECT_GE(unlimited.Count(), 500);
    EXPECT_LT(unlimited.Count(), 500 + 400);
    EXPECT_EQ(unlimited[4999].text, "4999");

    // Clear starts again
    logFile.Clear();
    EXPECT_EQ(logFile.BeginIndex(), 0);
    EXPECT_EQ(logFile.EndIndex(), 0);
    logFile.Add(Message(0, time, 1, "process", "again"));
    EXPECT_EQ(logFile[0].text, "again");
}

TEST(DebugViewPlusPlusTest, LogFileTextAndProcessNameMatchTheMessage)
{
    FILETIME time = {};
    LogFile logFile;
    const std::vector<std::string> processes = {"alpha.exe", "beta.exe", "", "gamma.exe"};
    for (int i = 0; i < 1000; ++i) // more than 2 blocks of 400, the last one is not compressed yet
    {
        logFile.Add(Message(i, time, 1 + i % 4, processes[i % 4], i % 7 == 0 ? std::string() : "message " + std::to_string(i)));
    }

    for (int i = logFile.BeginIndex(); i < logFile.EndIndex(); ++i)
    {
        const auto message = logFile[i];
        ASSERT_EQ(std::string(logFile.Text(i)), message.text) << i;
        ASSERT_EQ(logFile.ProcessName(i), message.processName) << i;
    }

    // after the history size removed the oldest blocks, and after Clear (the uid starts again)
    logFile.SetHistorySize(300);
    EXPECT_EQ(logFile.Text(999), "message 999");
    EXPECT_EQ(logFile.ProcessName(999), logFile[999].processName);
    logFile.Clear();
    logFile.Add(Message(0, time, 1, "other.exe", "again"));
    EXPECT_EQ(logFile.Text(0), "again");
    EXPECT_EQ(logFile.ProcessName(0), "other.exe");
}

TEST(DebugViewPlusPlusTest, LogFileTextIsFasterThanBuildingAMessage)
{
    FILETIME time = {};
    LogFile logFile;
    for (int i = 0; i < 100000; ++i)
    {
        logFile.Add(Message(i, time, 1 + i % 20, "process" + std::to_string(i % 20) + ".exe", "a log line of about a hundred characters, with the number " + std::to_string(i) + " in it, like a real one would have"));
    }

    const auto measure = [&](auto read) {
        size_t total = 0;
        const auto start = std::chrono::steady_clock::now();
        for (int i = logFile.BeginIndex(); i < logFile.EndIndex(); ++i)
        {
            total += read(i);
        }
        EXPECT_GT(total, 0u);
        return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count();
    };
    const auto message = measure([&](int i) { const auto m = logFile[i]; return m.text.size() + m.processName.size(); });
    const auto text = measure([&](int i) { return logFile.Text(i).size() + logFile.ProcessName(i).size(); });
    std::cout << "[   INFO   ] 100000 lines: Message " << message << " us, Text and ProcessName " << text << " us" << std::endl;
    EXPECT_LT(text * 2, message); // measured: about 3 times faster
}

TEST(DebugViewPlusPlusTest, QuickFilterAndPatternAnchoredPerLineIsTheSameButFaster)
{
    const std::string unanchored = "(?=.*foo)(?=.*bar)";
    const std::string anchored = "(?m)^" + unanchored;
    const Regex before(unanchored, true);
    const Regex after(anchored, true);

    for (const std::string text : {"foo bar", "BAR then Foo", "foo", "bar", "", "xfoo\nbar foo", "foo\nbar", "bar\nfoo bar\nxx", "foo bar\n", "\nfoo\nbar"})
    {
        EXPECT_EQ(before.Search(text), after.Search(text)) << text;
    }
    EXPECT_TRUE(after.Search("a\nfoo bar"));    // both terms on the second line
    EXPECT_FALSE(after.Search("foo\nbar"));     // on different lines
    EXPECT_TRUE(after.Search("bar foo"));

    const std::string line(100, 'x');
    const auto time = [&](const Regex& re) {
        const auto start = std::chrono::steady_clock::now();
        int found = 0;
        for (int i = 0; i < 20000; ++i)
        {
            found += re.Search(line) ? 1 : 0;
        }
        EXPECT_EQ(0, found);
        return std::chrono::steady_clock::now() - start;
    };
    EXPECT_LT(time(after) * 5, time(before)); // a plain ^ was measured 37 times faster, so this has a wide margin
}

TEST(DebugViewPlusPlusTest, LogSourcesReceiveMessages)
{
    ActiveExecutorClient executor;
    LogSources logsources(executor, false);
    LogSource* logsource;
    executor.Call([&] { logsource = logsources.AddTestSource(); });

    Timer timer;
    logsource->Add(timer.Get(), Win32::GetSystemTimeAsFileTime(), 0, "processname", "message 1");
    logsource->Add(timer.Get(), Win32::GetSystemTimeAsFileTime(), 0, "processname", "message 2");
    logsource->Add(timer.Get(), Win32::GetSystemTimeAsFileTime(), 0, "processname", "message 3");
    SCOPED_TRACE("3 lines added.");

    Lines lines;
    executor.Call([&] { lines = logsources.GetLines(); });
    SCOPED_TRACE(::testing::Message() << "received: " << lines.size() << " lines.");

    EXPECT_EQ(lines.size(), 3);

    for (auto& line : lines)
    {
        SCOPED_TRACE(::testing::Message() << "line: " << line.message);
    }

    const int testsize = 1000;
    SCOPED_TRACE(::testing::Message() << "Write " << testsize << " lines...");
    for (int i = 0; i < testsize; ++i)
    {
        logsource->Add(timer.Get(), Win32::GetSystemTimeAsFileTime(), 0, "processname", "TESTSTRING 1234\n");
    }

    Lines morelines;
    executor.Call([&] { morelines = logsources.GetLines(); });

    SCOPED_TRACE(::testing::Message() << "received: " << morelines.size() << " lines.");
    EXPECT_EQ(morelines.size(), testsize);
}

TEST(DebugViewPlusPlusTest, LogSourcesCharacterPreservation)
{
    ActiveExecutorClient executor;
    LogSources logsources(executor, false);
    LogSource* logsource;
    executor.Call([&] { logsource = logsources.AddTestSource(); });

    Timer timer;
    logsource->Add(timer.Get(), Win32::GetSystemTimeAsFileTime(), 0, "processname", "TrailingSpace ");
    logsource->Add(timer.Get(), Win32::GetSystemTimeAsFileTime(), 0, "processname", "TrailingTab\t");

    Lines lines;
    executor.Call([&] { lines = logsources.GetLines(); });
    EXPECT_EQ(lines.size(), 2);
    EXPECT_EQ(lines[0].message, "TrailingSpace "); // space preserved
    EXPECT_EQ(lines[1].message, "TrailingTab\t");  // tab preserved
}

TEST(DebugViewPlusPlusTest, LogSourcesTabHandling)
{
    ActiveExecutorClient executor;
    LogSources logsources(executor, false);
    LogSource* logsource;
    executor.Call([&] { logsource = logsources.AddTestSource(); });

    Timer timer;
    logsource->Add(timer.Get(), Win32::GetSystemTimeAsFileTime(), 0, "processname", "\tTabPrefix");
    logsource->Add(timer.Get(), Win32::GetSystemTimeAsFileTime(), 0, "processname", "\t\tTwoTabsPrefixed");

    Lines lines;
    executor.Call([&] { lines = logsources.GetLines(); });
    EXPECT_EQ(lines.size(), 2);
    EXPECT_EQ(lines[0].message, "\tTabPrefix");         // space preserved
    EXPECT_EQ(lines[1].message, "\t\tTwoTabsPrefixed"); // space preserved
}

TEST(DebugViewPlusPlusTest, LogSourcesNewLineHandling)
{
    ActiveExecutorClient executor;
    LogSources logsources(executor, false);
    LogSource* logsource;
    executor.Call([&] { logsource = logsources.AddTestSource(); });

    Timer timer;
    logsource->Add(timer.Get(), Win32::GetSystemTimeAsFileTime(), 0, "processname", "NewLinePostfix\n");
    logsource->Add(timer.Get(), Win32::GetSystemTimeAsFileTime(), 0, "processname", "NewLineCarriageReturnPostfix\n\r");
    logsource->Add(timer.Get(), Win32::GetSystemTimeAsFileTime(), 0, "processname", "CarriageReturnNewLinePostfix\r\n");

    Lines lines;
    executor.Call([&] { lines = logsources.GetLines(); });
    EXPECT_EQ(lines.size(), 3);
    EXPECT_EQ(lines[0].message, "NewLinePostfix");
    EXPECT_EQ(lines[1].message, "NewLineCarriageReturnPostfix");
    EXPECT_EQ(lines[2].message, "CarriageReturnNewLinePostfix");
}

std::wstring GetExecutePath()
{
    auto path = absolute(std::filesystem::path(Win32::GetCommandLineArguments()[0]));
    return path.remove_filename().c_str();
}

TEST(DebugViewPlusPlusTest, LogSourceLoopback)
{
    using namespace std::chrono_literals;

    Lines lines;
    auto executor = std::make_unique<ActiveExecutorClient>();
    {
        LogSources logsources(*executor, true);
        executor->Call([&] { logsources.AddDBWinReader(false); });
        executor->Call([&] { logsources.AddTestSource(); });
        executor->Call([&] { logsources.SetAutoNewLine(true); });

        executor->Call([&] { logsources.AddMessage("Test message 1"); });
        executor->Call([&] { logsources.AddMessage("Test message 2"); });
        std::this_thread::sleep_for(200ms);
        executor->Call([&] { lines = logsources.GetLines(); });

        // Abort will remove the source and no messages can be received from remove sources
        executor->Call([&] { logsources.Abort(); });
    }
    executor.reset();

    // the DBWIN reader is active too, other programs may have written to the shared buffer: only count the messages of this test
    const auto count = std::count_if(lines.begin(), lines.end(), [](const Line& line) { return line.message.starts_with("Test message"); });
    EXPECT_EQ(count, 2);
}

// The DBWIN_BUFFER is shared by the whole machine, other programs (Teams, game launchers, ...) send their messages to it as well,
// and those end up between the messages of the test. Only look at the messages of the process that is expected to send them.
Lines OnlyFromProcess(Lines lines, DWORD pid)
{
    lines.erase(std::remove_if(lines.begin(), lines.end(), [pid](const Line& line) { return line.pid != pid; }), lines.end());
    return lines;
}

TEST(DebugViewPlusPlusTest, LogSourceDBWinReader)
{
    using namespace std::chrono_literals;

    auto dbgMsgSrc = std::filesystem::path(GetExecutePath()) / "DbgMsgSrc.exe";
    EXPECT_TRUE(std::filesystem::exists(dbgMsgSrc));
    auto executor = std::make_unique<ActiveExecutorClient>();
    Lines lines;
    DWORD pid = 0;
    {
        LogSources logsources(*executor, true);
        executor->Call([&] { logsources.SetAutoNewLine(true); });
        executor->Call([&] { logsources.AddDBWinReader(false); });
        Win32::Process process(dbgMsgSrc.wstring(), L"-n");
        process.Wait();
        pid = process.GetProcessId();
        executor->Call([&] { logsources.Abort(); });
        executor->Call([&] { lines = logsources.GetLines(); });
    }
    executor.reset();

    lines = OnlyFromProcess(std::move(lines), pid);
    EXPECT_EQ(lines.size(), 1);
}

TEST(DebugViewPlusPlusTest, LogSourceDBWinReader150KLines)
{
    using namespace std::chrono_literals;

    constexpr int amountOfTestLines = 150000;
    auto executor = std::make_unique<ActiveExecutorClient>();
    Lines lines;
    {
        LogSources logsources(*executor, true);
        executor->Call([&] { logsources.SetAutoNewLine(true); });
        executor->Call([&] { logsources.AddDBWinReader(false); });

        for (int i = 0; i < amountOfTestLines; ++i)
        {
            std::string message = stringbuilder() << i << '\n';
            OutputDebugStringA(message.c_str());
        }
        executor->Call([&] { logsources.Abort(); });
        executor->Call([&] { lines = logsources.GetLines(); });
    }
    executor.reset();

    lines = OnlyFromProcess(std::move(lines), ::GetCurrentProcessId());
    for (int i = 0; i < amountOfTestLines; ++i)
    {
        std::string message = stringbuilder() << i;
        if (lines[i].message != message)
        {
            std::print("'{}' is not '{}'\n", lines[i].message, message);
        }
        EXPECT_EQ(lines[i].message, message);
    }
    EXPECT_EQ(lines.size(), amountOfTestLines);
}

TEST(DebugViewPlusPlusTest, LogSourceDBWinReader150KLongerLines)
{
    using namespace std::chrono_literals;

    std::string test_string = "ThisIsALongerTestMessageThisIsALongerTestMessageThisIsALongerTestMessageThisIsALongerTestMessage";
    constexpr int amountOfTestLines = 150000;
    auto executor = std::make_unique<ActiveExecutorClient>();
    Lines lines;
    {
        LogSources logsources(*executor, true);
        executor->Call([&] { logsources.SetAutoNewLine(true); });
        executor->Call([&] { logsources.AddDBWinReader(false); });

        for (int i = 0; i < amountOfTestLines; ++i)
        {
            std::string message = stringbuilder() << i << test_string << test_string << '\n';
            OutputDebugStringA(message.c_str());
        }
        executor->Call([&] { logsources.Abort(); });
        executor->Call([&] { lines = logsources.GetLines(); });
    }
    executor.reset();

    lines = OnlyFromProcess(std::move(lines), ::GetCurrentProcessId());
    for (int i = 0; i < amountOfTestLines; ++i)
    {
        std::string message = stringbuilder() << i << test_string << test_string;
        if (lines[i].message != message)
        {
            std::print("'{}' is not '{}'\n", lines[i].message, message);
        }
        EXPECT_EQ(lines[i].message, message);
    }
    EXPECT_EQ(lines.size(), amountOfTestLines);
}

std::string CreateTestFile()
{
    Timer timer;
    LogFile logFile;
    logFile.Add(Message(timer.Get(), Win32::GetSystemTimeAsFileTime(), 0, "processname", "test message 1"));
    logFile.Add(Message(timer.Get(), Win32::GetSystemTimeAsFileTime(), 0, "processname", "test message 2"));
    logFile.Add(Message(timer.Get(), Win32::GetSystemTimeAsFileTime(), 0, "processname", "test message 3"));
    logFile.Add(Message(0, Win32::GetSystemTimeAsFileTime(), 0, "processname", "message 4 (zero time message)"));
    return SaveLogFile(logFile);
}

std::string AppendToTestFile()
{
    Timer timer;
    LogFile logFile;
    logFile.Add(Message(timer.Get(), Win32::GetSystemTimeAsFileTime(), 0, "processname", "test message appended"));
    return AppendLogFile(logFile);
}

std::vector<size_t> GetNewLineOffsets(const std::string& filename)
{
    std::vector<size_t> result;
    std::ifstream file(filename);
    Line line;
    while (ReadLogFileMessage(file, line))
        result.push_back(static_cast<size_t>(file.tellg()));
    return result;
}

void RemoveLinesFromFile(const std::string& filename, int linesToRemove)
{
    auto offsets = GetNewLineOffsets(filename);
    auto offset = offsets[offsets.size() - 1 - linesToRemove];
    Win32::HFile(GetTestFileName()).resize(offset);
}

// Polls until expectedCount lines have arrived (or the timeout expires), then waits one
// more settle interval and reads again, so that unexpected extra lines (duplicates after a
// resync, for example) are returned too and get caught by the caller's size check.
Lines WaitForLines(ActiveExecutorClient& executor, LogSources& logsources, size_t expectedCount,
                   std::chrono::milliseconds timeout = std::chrono::milliseconds(2000),
                   std::chrono::milliseconds interval = std::chrono::milliseconds(50),
                   std::chrono::milliseconds settle = std::chrono::milliseconds(100))
{
    Lines accumulated;
    auto readMore = [&] {
        Lines batch;
        executor.Call([&] { batch = logsources.GetLines(); });
        accumulated.insert(accumulated.end(),
                           std::make_move_iterator(batch.begin()),
                           std::make_move_iterator(batch.end()));
    };

    const auto startTime = std::chrono::steady_clock::now();
    for (;;)
    {
        readMore();
        if (accumulated.size() >= expectedCount)
            break;

        if (std::chrono::steady_clock::now() - startTime >= timeout)
            return accumulated;

        std::this_thread::sleep_for(interval);
    }

    std::this_thread::sleep_for(settle);
    readMore();
    return accumulated;
}

// #401: a process that sends a message and terminates immediately is only recognizable by its commandline,
// it is logged with the termination message.
TEST(DebugViewPlusPlusTest, LogSourceDBWinReaderLogsCommandLineOnTermination)
{
    using namespace std::chrono_literals;

    auto dbgMsgSrc = std::filesystem::path(GetExecutePath()) / "DbgMsgSrc.exe";
    ASSERT_TRUE(std::filesystem::exists(dbgMsgSrc));
    auto executor = std::make_unique<ActiveExecutorClient>();
    std::string terminationMessage;
    {
        LogSources logsources(*executor, true);
        executor->Call([&] { logsources.SetAutoNewLine(true); });
        executor->Call([&] { logsources.AddDBWinReader(false); });
        Win32::Process(dbgMsgSrc.wstring(), L"-n").Wait();

        for (int attempt = 0; attempt < 40 && terminationMessage.empty(); ++attempt)
        {
            for (const auto& line : WaitForLines(*executor, logsources, 1, 100ms))
            {
                if (line.message.find("has terminated") != std::string::npos)
                {
                    terminationMessage = line.message;
                }
            }
        }
        executor->Call([&] { logsources.Abort(); });
    }
    executor.reset();

    SCOPED_TRACE(terminationMessage);
    EXPECT_NE(terminationMessage.find("command line: "), std::string::npos);
    EXPECT_NE(terminationMessage.find("DbgMsgSrc.exe"), std::string::npos);
    EXPECT_NE(terminationMessage.find(" -n"), std::string::npos);
}

// #349: in session 0 (services) the local and the Global namespace are the same, so a second DBWinReader fails because
// DBWIN_BUFFER already exists. The failure must not break the reader that exists already.
TEST(DebugViewPlusPlusTest, LogSourceSecondDBWinReaderForSameNamespaceFails)
{
    auto executor = std::make_unique<ActiveExecutorClient>();
    LogSources logsources(*executor, true);
    executor->Call([&] { logsources.SetAutoNewLine(true); });
    executor->Call([&] { logsources.AddDBWinReader(false); });

    bool failed = false;
    executor->Call([&] {
        try
        {
            logsources.AddDBWinReader(false);
        }
        catch (const std::runtime_error&)
        {
            failed = true;
        }
    });
    EXPECT_TRUE(failed);

    OutputDebugStringA("still received\n");
    auto lines = WaitForLines(*executor, logsources, 1);
    EXPECT_TRUE((std::any_of(lines.begin(), lines.end(), [](const Line& line) { return line.message == "still received"; })));
    executor->Call([&] { logsources.Abort(); });
}

// A source that was added is only known to LogSources when the listen thread has picked it up, wait for that. Nothing is sent
// to the process as long as the result is 0, so this does not send the Enter more than once.
int SendEnterToProcessReaders(ActiveExecutorClient& executor, LogSources& logsources)
{
    using namespace std::chrono_literals;
    int sent = 0;
    for (int attempt = 0; attempt < 50 && sent == 0; ++attempt)
    {
        executor.Call([&] { sent = logsources.SendEnterToProcessReaders(); });
        if (sent == 0)
        {
            std::this_thread::sleep_for(20ms);
        }
    }
    return sent;
}

// #293: a process that waits for an Enter (or a batch file with 'pause') must be able to get one
TEST(DebugViewPlusPlusTest, LogSourceProcessReaderSendsEnterToStdin)
{
    using namespace std::chrono_literals;

    auto executor = std::make_unique<ActiveExecutorClient>();
    LogSources logsources(*executor, true);
    executor->Call([&] { logsources.SetAutoNewLine(true); });

    // 'set /p' waits until a line is entered
    executor->Call([&] { logsources.AddProcessReader(L"cmd.exe", L"/Q /C \"set /p dummy=& echo got-the-enter\""); });

    EXPECT_EQ((SendEnterToProcessReaders(*executor, logsources)), 1);

    bool received = false;
    for (int attempt = 0; attempt < 40 && !received; ++attempt)
    {
        for (const auto& line : WaitForLines(*executor, logsources, 1, 100ms))
        {
            received |= line.message.find("got-the-enter") != std::string::npos;
        }
    }
    EXPECT_TRUE(received);
    executor->Call([&] { logsources.Abort(); });
}

// every Enter satisfies exactly one 'pause'
TEST(DebugViewPlusPlusTest, LogSourceProcessReaderSingleEnterSatisfiesSinglePause)
{
    using namespace std::chrono_literals;

    const auto batchFile = std::filesystem::temp_directory_path() / "debugviewpp_pause_test.cmd";
    {
        std::ofstream fs(batchFile);
        fs << "echo \"start\"\n"
           << "\n"
           << "pause\n"
           << "\n"
           << "echo \"after pause\n"
           << "\n"
           << "pause\n"
           << "\n"
           << "echo \"got 2x enter\"\n"
           << "\n"
           << "pause\n";
    }
    auto removeBatchFile = make_guard([&] {
        std::error_code ec;
        std::filesystem::remove(batchFile, ec);
    });

    auto executor = std::make_unique<ActiveExecutorClient>();
    LogSources logsources(*executor, true);
    executor->Call([&] { logsources.SetAutoNewLine(true); });
    executor->Call([&] { logsources.AddProcessReader(L"cmd.exe", L"/Q /C \"" + batchFile.wstring() + L"\""); });

    std::vector<std::string> messages;
    auto hasMessage = [&](const std::string& text) {
        return std::any_of(messages.begin(), messages.end(), [&](const std::string& m) { return m.find(text) != std::string::npos; });
    };
    // collects the output for the given time, or until the text appears
    auto collect = [&](const std::string& until, std::chrono::milliseconds maxTime) {
        const auto deadline = std::chrono::steady_clock::now() + maxTime;
        while (std::chrono::steady_clock::now() < deadline && (until.empty() || !hasMessage(until)))
        {
            for (const auto& line : WaitForLines(*executor, logsources, 1, 100ms))
            {
                messages.push_back(line.message);
            }
        }
    };
    auto sendEnter = [&] { return SendEnterToProcessReaders(*executor, logsources); };

    collect("start", 5s);
    EXPECT_TRUE(hasMessage("start"));
    EXPECT_FALSE(hasMessage("after pause")); // waiting at the first pause

    // the first Enter ends the first pause only
    EXPECT_EQ(sendEnter(), 1);
    collect("after pause", 5s);
    EXPECT_TRUE(hasMessage("after pause"));
    collect("", 1500ms); // give it the chance to continue past the second pause, when it should not
    EXPECT_FALSE(hasMessage("got 2x enter"));

    // the second Enter ends the second pause
    EXPECT_EQ(sendEnter(), 1);
    collect("got 2x enter", 5s);
    EXPECT_TRUE(hasMessage("got 2x enter"));

    // the third ends the last pause, so the process ends
    sendEnter();
    collect("", 500ms);
    executor->Call([&] { logsources.Abort(); });
}

TEST(DebugViewPlusPlusTest, LogSourceDBWinReaderDelay)
{
    using namespace std::chrono_literals;

    constexpr int messageCount = 6;
    constexpr auto delay = 50ms;

    auto executor = std::make_unique<ActiveExecutorClient>();
    LogSources logsources(*executor, true);
    executor->Call([&] { logsources.SetAutoNewLine(true); });
    DBWinReader* pReader = nullptr;
    executor->Call([&] { pReader = logsources.AddDBWinReader(false); });
    ASSERT_NE(pReader, nullptr);

    EXPECT_EQ(pReader->GetDelay().count(), 0);
    pReader->SetDelay(delay);
    EXPECT_EQ(pReader->GetDelay().count(), delay.count());

    // OutputDebugString() can only deliver a message once the previous one is released by the reader, the first message
    // is not delayed, so N messages take at least (N - 1) delays.
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < messageCount; ++i)
    {
        OutputDebugStringA("delayed message\n");
    }
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
    EXPECT_GE(elapsed.count(), ((messageCount - 1) * delay - 10ms).count());

    // the messages themselves are all delivered (other programs may send messages too, only count those of this process)
    Lines lines;
    for (int attempt = 0; attempt < 40 && OnlyFromProcess(lines, ::GetCurrentProcessId()).size() < messageCount; ++attempt)
    {
        auto received = WaitForLines(*executor, logsources, 1, 100ms);
        lines.insert(lines.end(), received.begin(), received.end());
    }
    EXPECT_EQ((OnlyFromProcess(lines, ::GetCurrentProcessId()).size()), messageCount);

    // no delay: the sender is not slowed down anymore
    pReader->SetDelay(0ms);
    EXPECT_EQ(pReader->GetDelay().count(), 0);
    const auto startUndelayed = std::chrono::steady_clock::now();
    for (int i = 0; i < messageCount; ++i)
    {
        OutputDebugStringA("undelayed message\n");
    }
    const auto elapsedUndelayed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - startUndelayed);
    EXPECT_LT(elapsedUndelayed.count(), ((messageCount - 1) * delay).count());
    WaitForLines(*executor, logsources, messageCount);

    executor->Call([&] { logsources.Abort(); });
}

// A Dbgview agent can be specified by hostname as well as by IP address (#363), this fake agent implements just enough
// of the protocol (answering the performance frequency request) for the reader to consider itself connected.
TEST(DebugViewPlusPlusTest, LogSourceDbgviewReaderConnectsByHostname)
{
    Win32::TcpListener acceptor(2020);
    std::thread agent([&] {
        Win32::TcpStream socket;
        if (!acceptor.Accept(socket))
        {
            return;
        }

        Read<DWORD>(socket); // the request for the performance frequency
        Write<DWORD>(socket, DWORD(10'000'000));

        // keep the connection open until the reader disconnects
        char buffer[64];
        while (socket.read(buffer, sizeof(buffer)) || socket.gcount() > 0)
        {
        }
    });

    // also releases the agent when the reader never connected, or when the test fails with an exception
    struct StopAgent
    {
        Win32::TcpListener& acceptor;
        std::thread& agent;
        ~StopAgent()
        {
            acceptor.Close();
            agent.join();
        }
    } stopAgent{acceptor, agent};

    auto executor = std::make_unique<ActiveExecutorClient>();
    Lines lines;
    {
        LogSources logsources(*executor, true);
        executor->Call([&] { logsources.SetAutoNewLine(true); });
        executor->Call([&] { logsources.AddDbgviewReader("localhost"); }); // a name, not an IP address
        lines = WaitForLines(*executor, logsources, 2);
        executor->Call([&] { logsources.Abort(); });
    }
    executor.reset();

    bool connected = false;
    for (const auto& line : lines)
    {
        connected |= line.message.find("Connected to Dbgview Agent at localhost") != std::string::npos;
    }
    EXPECT_TRUE(connected);
}

// The receive buffer used to be 2000 bytes: a larger datagram failed the receive, and that ended the thread that reads all sources.
TEST(DebugViewPlusPlusTest, LogSourceUdpReaderReceivesLargeDatagrams)
{
    const std::vector<size_t> sizes = {100, 2000, 2001, 10'000, 65'507}; // 65507 is the largest UDP datagram over IPv4

    Win32::WinsockInitialization wsa;
    auto sender = Win32::WSASocket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    sockaddr_in to = sockaddr_in();
    to.sin_family = AF_INET;
    to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    to.sin_port = htons(2035);

    auto executor = std::make_unique<ActiveExecutorClient>();
    std::vector<size_t> received;
    {
        LogSources logsources(*executor, true);
        executor->Call([&] { logsources.SetAutoNewLine(true); });
        executor->Call([&] { logsources.AddUDPReader(2035); });
        WaitForLines(*executor, logsources, 1); // "Source 'Listening at UDP port 2035' was added."

        // one at a time, so the datagrams do not overflow the socket's receive buffer before they are read
        for (auto size : sizes)
        {
            std::string message(size, 'x');
            EXPECT_NE(::sendto(sender.get(), message.data(), static_cast<int>(message.size()), 0, reinterpret_cast<const sockaddr*>(&to), sizeof(to)), SOCKET_ERROR);
            for (const auto& line : WaitForLines(*executor, logsources, 1))
            {
                received.push_back(line.message.size());
            }
        }
        executor->Call([&] { logsources.Abort(); });
    }
    executor.reset();

    EXPECT_EQ(received, sizes);
}

TEST(DebugViewPlusPlusTest, TcpStreamConnectsByNameAndExchangesData)
{
    Win32::TcpListener listener(2031);
    std::string received;
    std::thread server([&] {
        Win32::TcpStream stream;
        if (listener.Accept(stream))
        {
            std::getline(stream, received);
            stream << "pong\n";
        }
    });

    Win32::TcpStream client;
    EXPECT_TRUE((client.Connect("localhost", 2031))); // a name, not an IP address
    client << "ping\n";
    std::string reply;
    std::getline(client, reply);
    server.join();

    EXPECT_EQ(received, "ping");
    EXPECT_EQ(reply, "pong");

    // the server is gone: the end of the stream
    char c;
    client.read(&c, 1);
    EXPECT_TRUE(client.eof());
}

TEST(DebugViewPlusPlusTest, TcpStreamConnectFailureHasMessage)
{
    Win32::TcpStream client;
    EXPECT_FALSE((client.Connect("127.0.0.1", 2032))); // nobody listens
    EXPECT_FALSE(client);
    EXPECT_FALSE(client.ErrorMessage().empty());

    Win32::TcpStream unknown;
    EXPECT_FALSE((unknown.Connect("no-such-host.invalid", 2032)));
    EXPECT_FALSE(unknown.ErrorMessage().empty());
}

TEST(DebugViewPlusPlusTest, TcpStreamCloseWakesUpBlockedRead)
{
    using namespace std::chrono_literals;

    Win32::TcpListener listener(2033);
    Win32::TcpStream server;
    std::thread accepter([&] { listener.Accept(server); });

    Win32::TcpStream client;
    ASSERT_TRUE((client.Connect("127.0.0.1", 2033)));
    accepter.join();

    std::atomic<bool> readReturned{false};
    std::thread reader([&] {
        char c;
        client.read(&c, 1); // the server never sends anything
        readReturned = true;
    });

    std::this_thread::sleep_for(200ms);
    EXPECT_FALSE(readReturned);
    client.Close();
    reader.join();
    EXPECT_TRUE(readReturned);
    EXPECT_TRUE(client.eof());
}

TEST(DebugViewPlusPlusTest, TcpListenerCloseWakesUpAccept)
{
    Win32::TcpListener listener(2034);
    Win32::TcpStream stream;
    bool accepted = true;
    std::thread accepter([&] { accepted = listener.Accept(stream); });
    listener.Close();
    accepter.join();
    EXPECT_FALSE(accepted);
}

TEST(DebugViewPlusPlusTest, SendBroadcastDoesNotThrow)
{
    EXPECT_NO_THROW(Win32::SendBroadcast(2035, "broadcast test\n"));
}

TEST(DebugViewPlusPlusTest, LogSourceAnyFileReader)
{
    using namespace std::chrono_literals;
    auto executor = std::make_unique<ActiveExecutorClient>();
    LogSources logsources(*executor, true);
    auto filename = CreateTestFile();
    executor->Call([&] { logsources.SetAutoNewLine(true); });
    executor->Call([&] { logsources.AddAnyFileReader(WStr(filename), true); });

    auto lines = WaitForLines(*executor, logsources, 5);
    EXPECT_EQ(lines.size(), 5);
}

TEST(DebugViewPlusPlusTest, LogSourceAnyFileReaderResychronizeShrinkingFile)
{
    using namespace std::chrono_literals;
    auto executor = std::make_unique<ActiveExecutorClient>();
    LogSources logsources(*executor, true);
    auto filename = CreateTestFile();
    executor->Call([&] { logsources.SetAutoNewLine(true); });
    executor->Call([&] { logsources.AddAnyFileReader(WStr(filename), true); });

    auto lines = WaitForLines(*executor, logsources, 5);
    EXPECT_EQ(lines.size(), 5);

    RemoveLinesFromFile(GetTestFileName(), 2);
    auto shrinkLines = WaitForLines(*executor, logsources, 1);
    EXPECT_EQ(shrinkLines.size(), 1);
    if (!shrinkLines.empty())
    {
        EXPECT_NE(shrinkLines.at(0).message.find("file shrank"), std::string::npos);
    }

    AppendToTestFile();
    AppendToTestFile();
    AppendToTestFile();

    auto appendLines = WaitForLines(*executor, logsources, 3);
    EXPECT_EQ(appendLines.size(), 3);
}

// a followed file can be renamed (log rotation) and deleted by its writer or the user while it is open.
TEST(DebugViewPlusPlusTest, LogSourceAnyFileReaderAllowsRenameAndDelete)
{
    namespace fs = std::filesystem;
    const auto dir = fs::temp_directory_path() / "DebugViewppTest_RenameDelete";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const auto file = dir / "followed.log";
    const auto rotated = dir / "followed.log.1";
    {
        std::ofstream out(file);
        out << "first line\nsecond line\n";
    }

    {
        auto executor = std::make_unique<ActiveExecutorClient>();
        LogSources logsources(*executor, true);
        executor->Call([&] { logsources.SetAutoNewLine(true); });
        AnyFileReader* pReader = nullptr;
        executor->Call([&] { pReader = logsources.AddAnyFileReader(file.wstring(), true); });
        ASSERT_NE(pReader, nullptr);
        EXPECT_GE(WaitForLines(*executor, logsources, 2).size(), 2u); // the reader's own message may come too

        std::error_code ec;
        fs::rename(file, rotated, ec);
        EXPECT_FALSE(ec) << ec.message();
        EXPECT_TRUE(fs::exists(rotated));

        ec.clear();
        fs::remove(rotated, ec);
        EXPECT_FALSE(ec) << ec.message();
        EXPECT_FALSE(fs::exists(rotated));
    }
    std::error_code ignored;
    fs::remove_all(dir, ignored);
}

// a loaded file (not followed) shows its last line even without a trailing newline, the reader ends by itself and
// releases the file; a followed file keeps the incomplete line pending.
TEST(DebugViewPlusPlusTest, LogSourceAnyFileReaderNotFollowedShowsLastLineAndEnds)
{
    namespace fs = std::filesystem;
    using namespace std::chrono_literals;
    const auto dir = fs::temp_directory_path() / "DebugViewppTest_NotFollowed";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const auto file = dir / "loaded.log";
    {
        std::ofstream out(file, std::ios::binary);
        out << "first line\nlast line without newline";
    }

    {
        auto executor = std::make_unique<ActiveExecutorClient>();
        LogSources logsources(*executor, true);
        executor->Call([&] { logsources.SetAutoNewLine(true); });
        AnyFileReader* pReader = nullptr;
        executor->Call([&] { pReader = logsources.AddAnyFileReader(file.wstring(), false); });
        ASSERT_NE(pReader, nullptr);

        for (int i = 0; i < 100 && !pReader->AtEnd(); ++i)
            std::this_thread::sleep_for(50ms);
        EXPECT_TRUE(pReader->AtEnd());

        Lines lines;
        executor->Call([&] { lines = logsources.GetLines(); });
        bool hasFirst = false;
        bool hasLast = false;
        for (const auto& line : lines)
        {
            hasFirst |= line.message == "first line";
            hasLast |= line.message == "last line without newline";
        }
        EXPECT_TRUE(hasFirst);
        EXPECT_TRUE(hasLast);

        // an exclusive open only succeeds when the reader released the file
        HANDLE exclusive = CreateFileW(file.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        EXPECT_NE(exclusive, INVALID_HANDLE_VALUE);
        if (exclusive != INVALID_HANDLE_VALUE)
            CloseHandle(exclusive);

        std::error_code ec;
        fs::rename(file, dir / "renamed.log", ec);
        EXPECT_FALSE(ec) << ec.message();
        fs::remove(dir / "renamed.log", ec);
        EXPECT_FALSE(ec) << ec.message();
    }

    // followed: the incomplete last line is waiting for the rest of the line
    {
        std::ofstream out(file, std::ios::binary);
        out << "first line\nincomplete";
    }
    {
        auto executor = std::make_unique<ActiveExecutorClient>();
        LogSources logsources(*executor, true);
        executor->Call([&] { logsources.SetAutoNewLine(true); });
        AnyFileReader* pReader = nullptr;
        executor->Call([&] { pReader = logsources.AddAnyFileReader(file.wstring(), true); });
        ASSERT_NE(pReader, nullptr);
        std::this_thread::sleep_for(700ms);
        EXPECT_FALSE(pReader->AtEnd());
        Lines lines;
        executor->Call([&] { lines = logsources.GetLines(); });
        bool sawFirstLine = false;
        for (const auto& line : lines)
        {
            sawFirstLine |= line.message == "first line";
            EXPECT_NE(line.message, "incomplete");
        }
        // without it the test would also pass when the reader produced nothing at all
        EXPECT_TRUE(sawFirstLine);
    }
    std::error_code ignored;
    fs::remove_all(dir, ignored);
}

TEST(DebugViewPlusPlusTest, ProcessInfoGetUidIsStablePerPidAndName)
{
    ProcessInfo info;
    const auto a = info.GetUid(10, L"a.exe");
    EXPECT_EQ(info.GetUid(10, L"a.exe"), a);
    const auto b = info.GetUid(10, L"b.exe");
    const auto c = info.GetUid(11, L"a.exe");
    EXPECT_NE(a, b);
    EXPECT_NE(a, c);
    EXPECT_NE(b, c);
    EXPECT_EQ(a, 0u);
    EXPECT_EQ(b, 1u);
    EXPECT_EQ(c, 2u);

    auto props = info.GetProcessProperties(11, L"a.exe");
    EXPECT_EQ(props.uid, c);
    EXPECT_EQ(props.pid, 11u);
    EXPECT_EQ(props.name, L"a.exe");

    info.Clear();
    const auto again = info.GetUid(10, L"a.exe");
    EXPECT_EQ(again, 0u);
    EXPECT_EQ(info.GetProcessProperties(again).name, L"a.exe");
    EXPECT_EQ(info.GetProcessProperties(10, L"a.exe").uid, again);
}

TEST(DebugViewPlusPlusTest, ProcessInfoTerminateKillsOnlyTheExpectedProcess)
{
    std::wstring commandLine = L"ping.exe -n 60 127.0.0.1";
    STARTUPINFOW startup = {sizeof(startup)};
    PROCESS_INFORMATION pi = {};
    ASSERT_TRUE(::CreateProcessW(nullptr, commandLine.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &pi));
    Win32::Handle process(pi.hProcess);
    Win32::Handle thread(pi.hThread);

    EXPECT_EQ(ProcessInfo::Terminate(0, L"ping.exe"), TerminateResult::Refused);
    EXPECT_EQ(ProcessInfo::Terminate(::GetCurrentProcessId(), L"anything.exe"), TerminateResult::Refused);

    // a reused pid: the name differs, the process must be left alone
    EXPECT_EQ(ProcessInfo::Terminate(pi.dwProcessId, L"notepad.exe"), TerminateResult::NameMismatch);
    EXPECT_EQ(::WaitForSingleObject(process.get(), 0), static_cast<DWORD>(WAIT_TIMEOUT));

    EXPECT_EQ(ProcessInfo::Terminate(pi.dwProcessId, L"PING.EXE"), TerminateResult::Terminated);
    EXPECT_EQ(::WaitForSingleObject(process.get(), 5000), static_cast<DWORD>(WAIT_OBJECT_0));
    DWORD exitCode = 0;
    ASSERT_TRUE(::GetExitCodeProcess(process.get(), &exitCode));
    EXPECT_EQ(exitCode, 1u);

    // already gone (our handle still holds the process object, so the pid can be opened but is signaled)
    EXPECT_EQ(ProcessInfo::Terminate(pi.dwProcessId, L"ping.exe"), TerminateResult::NotRunning);
}

TEST(DebugViewPlusPlusTest, ProcessInfoGetUidScalesWithManyDistinctSources)
{
    ProcessInfo info;
    const auto start = std::chrono::steady_clock::now();
    for (DWORD i = 0; i < 100000; ++i)
    {
        EXPECT_EQ(info.GetUid(1, L"[UDP 10.0.0.1:" + std::to_wstring(i) + L"]"), i);
    }
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    std::cout << "100000 distinct (pid, name) pairs: " << ms << " ms\n";
    EXPECT_LT(ms, 5000);
}

static void WriteBytes(const std::filesystem::path& file, const std::string& bytes, std::ios::openmode mode = std::ios::trunc)
{
    std::ofstream out(file, std::ios::binary | mode);
    out << bytes;
}

static std::string Utf16LE(const std::u16string& text)
{
    std::string bytes;
    for (auto c : text)
    {
        bytes.push_back(static_cast<char>(c & 0xff));
        bytes.push_back(static_cast<char>(c >> 8));
    }
    return bytes;
}

// collects the messages of the log source until the predicate is satisfied (or 5 s have passed)
template <typename Predicate>
static std::vector<std::string> CollectMessages(ActiveExecutorClient& executor, LogSources& logsources, Predicate done)
{
    using namespace std::chrono_literals;
    std::vector<std::string> messages;
    for (int i = 0; i < 100 && !done(messages); ++i)
    {
        std::this_thread::sleep_for(50ms);
        Lines lines;
        executor.Call([&] { lines = logsources.GetLines(); });
        for (const auto& line : lines)
        {
            messages.push_back(line.message);
        }
    }
    return messages;
}

static bool Contains(const std::vector<std::string>& messages, const std::string& message)
{
    return std::find(messages.begin(), messages.end(), message) != messages.end();
}

// UTF-16 LE with BOM: all lines are read (also the last one without newline and a character outside the BMP), no BOM in the text
TEST(DebugViewPlusPlusTest, BinaryFileReaderUtf16LoadedNotFollowed)
{
    namespace fs = std::filesystem;
    const auto dir = fs::temp_directory_path() / "DebugViewppTest_Utf16";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const auto file = dir / "utf16.log";
    WriteBytes(file, std::string("\xff\xfe", 2) + Utf16LE(u"first line é€\r\nsmiley \U0001F600 done\r\nlast line without newline"));

    {
        auto executor = std::make_unique<ActiveExecutorClient>();
        LogSources logsources(*executor, true);
        executor->Call([&] { logsources.SetAutoNewLine(true); });
        BinaryFileReader* pReader = nullptr;
        executor->Call([&] { pReader = logsources.AddBinaryFileReader(file.wstring(), false); });
        ASSERT_NE(pReader, nullptr);

        auto messages = CollectMessages(*executor, logsources, [](const auto& m) { return Contains(m, "last line without newline"); });
        EXPECT_TRUE(Contains(messages, "first line \xC3\xA9\xE2\x82\xAC"));
        EXPECT_TRUE(Contains(messages, "smiley \xF0\x9F\x98\x80 done")) << "character outside the BMP";
        EXPECT_TRUE(Contains(messages, "last line without newline"));
        for (const auto& m : messages)
        {
            EXPECT_EQ(m.find("\xEF\xBB\xBF"), std::string::npos) << "BOM in the text";
            EXPECT_EQ(m.find('\r'), std::string::npos);
        }
        for (int i = 0; i < 100 && !pReader->AtEnd(); ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        EXPECT_TRUE(pReader->AtEnd());
    }
    std::error_code ignored;
    fs::remove_all(dir, ignored);
}

TEST(DebugViewPlusPlusTest, BinaryFileReaderUtf8BomIsNotShown)
{
    namespace fs = std::filesystem;
    const auto dir = fs::temp_directory_path() / "DebugViewppTest_Utf8Bom";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const auto file = dir / "utf8.log";
    WriteBytes(file, "\xEF\xBB\xBF" "first \xC3\xA9\r\nsecond");

    {
        auto executor = std::make_unique<ActiveExecutorClient>();
        LogSources logsources(*executor, true);
        executor->Call([&] { logsources.SetAutoNewLine(true); });
        executor->Call([&] { logsources.AddBinaryFileReader(file.wstring(), false); });

        auto messages = CollectMessages(*executor, logsources, [](const auto& m) { return Contains(m, "second"); });
        EXPECT_TRUE(Contains(messages, "first \xC3\xA9"));
        EXPECT_TRUE(Contains(messages, "second"));
        for (const auto& m : messages)
        {
            EXPECT_EQ(m.find("\xEF\xBB\xBF"), std::string::npos) << "BOM in the text";
        }
    }
    std::error_code ignored;
    fs::remove_all(dir, ignored);
}

TEST(DebugViewPlusPlusTest, BinaryFileReaderUtf16IsFollowed)
{
    namespace fs = std::filesystem;
    const auto dir = fs::temp_directory_path() / "DebugViewppTest_Utf16Follow";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const auto file = dir / "utf16follow.log";
    WriteBytes(file, std::string("\xff\xfe", 2) + Utf16LE(u"before\r\n"));

    {
        auto executor = std::make_unique<ActiveExecutorClient>();
        LogSources logsources(*executor, true);
        executor->Call([&] { logsources.SetAutoNewLine(true); });
        BinaryFileReader* pReader = nullptr;
        executor->Call([&] { pReader = logsources.AddBinaryFileReader(file.wstring(), true); });
        ASSERT_NE(pReader, nullptr);

        auto messages = CollectMessages(*executor, logsources, [](const auto& m) { return Contains(m, "before"); });
        EXPECT_TRUE(Contains(messages, "before"));

        WriteBytes(file, Utf16LE(u"appended 1\r\nappended 2\r\n"), std::ios::app);
        auto more = CollectMessages(*executor, logsources, [](const auto& m) { return Contains(m, "appended 2"); });
        EXPECT_TRUE(Contains(more, "appended 1"));
        EXPECT_TRUE(Contains(more, "appended 2"));
        EXPECT_FALSE(pReader->AtEnd());

        // the followed file can still be renamed and deleted
        std::error_code ec;
        fs::rename(file, dir / "renamed.log", ec);
        EXPECT_FALSE(ec) << ec.message();
    }
    std::error_code ignored;
    fs::remove_all(dir, ignored);
}

// a file that is still empty (for example one that was just created by the program that is going to write to it) is
// tailed until content appears, like any other file.
TEST(DebugViewPlusPlusTest, LogSourceAnyFileReaderEmptyFile)
{
    using namespace std::chrono_literals;

    auto executor = std::make_unique<ActiveExecutorClient>();
    LogSources logsources(*executor, true);
    auto filename = GetTestFileName();
    {
        std::ofstream fs(filename, std::ofstream::trunc); // empty
    }
    executor->Call([&] { logsources.SetAutoNewLine(true); });
    AnyFileReader* pReader = nullptr;
    executor->Call([&] { pReader = logsources.AddAnyFileReader(WStr(filename), true); });
    ASSERT_NE(pReader, nullptr);

    // nothing to read yet
    std::this_thread::sleep_for(300ms);
    Lines lines;
    executor->Call([&] { lines = logsources.GetLines(); });
    for (const auto& line : lines)
    {
        EXPECT_EQ(line.message.find("Unable"), std::string::npos);
    }

    {
        std::ofstream fs(filename, std::ofstream::app);
        fs << "first line\n";
        fs << "second line\n";
    }

    // the messages of the reader itself (started tailing... ) are part of the lines too
    auto received = WaitForLines(*executor, logsources, 2);
    std::vector<std::string> messages;
    for (const auto& line : lines)
    {
        messages.push_back(line.message);
    }
    for (const auto& line : received)
    {
        messages.push_back(line.message);
    }
    EXPECT_EQ((std::count(messages.begin(), messages.end(), "first line")), 1);
    EXPECT_EQ((std::count(messages.begin(), messages.end(), "second line")), 1);
    executor->Call([&] { logsources.Abort(); });
}

// when the first line turns out to be the header of a DebugView++ logfile, the file is read as such
TEST(DebugViewPlusPlusTest, LogSourceAnyFileReaderEmptyFileBecomesDebugViewLogfile)
{
    using namespace std::chrono_literals;

    auto executor = std::make_unique<ActiveExecutorClient>();
    LogSources logsources(*executor, true);
    auto filename = GetTestFileName();
    {
        std::ofstream fs(filename, std::ofstream::trunc); // empty
    }
    executor->Call([&] { logsources.SetAutoNewLine(true); });
    executor->Call([&] { logsources.AddAnyFileReader(WStr(filename), true); });

    CreateTestFile(); // writes a DebugView++ logfile, starting with the identification header, into the file

    Lines lines;
    auto hasLastMessage = [&] {
        return std::any_of(lines.begin(), lines.end(), [](const Line& line) { return line.message == "message 4 (zero time message)"; });
    };
    for (int attempt = 0; attempt < 40 && !hasLastMessage(); ++attempt)
    {
        auto received = WaitForLines(*executor, logsources, 1, 100ms);
        lines.insert(lines.end(), received.begin(), received.end());
    }

    std::vector<std::string> messages;
    for (const auto& line : lines)
    {
        messages.push_back(line.message);
    }
    EXPECT_EQ((std::count(messages.begin(), messages.end(), "test message 1")), 1);
    EXPECT_EQ((std::count(messages.begin(), messages.end(), "test message 3")), 1);
    EXPECT_EQ((std::count(messages.begin(), messages.end(), "message 4 (zero time message)")), 1);
    // the header is not shown as a message
    for (const auto& message : messages)
    {
        EXPECT_EQ(message.find("File Identification Header"), std::string::npos);
    }
    executor->Call([&] { logsources.Abort(); });
}

std::string GetTestFileAsString()
{
    std::ifstream file(GetTestFileName());
    std::stringstream ss;
    ss << file.rdbuf();
    return ss.str();
}

TEST(DebugViewPlusPlusTest, DISABLED_LogSourceAnyFileReaderRewriteByteByByte)
{
    using namespace std::chrono_literals;
    auto executor = std::make_unique<ActiveExecutorClient>();
    LogSources logsources(*executor, true);
    auto filename = CreateTestFile();
    executor->Call([&] { logsources.SetAutoNewLine(true); });
    executor->Call([&] { logsources.AddAnyFileReader(WStr(filename), true); });
    std::this_thread::sleep_for(200ms);

    {
        Lines lines;
        executor->Call([&] { lines = logsources.GetLines(); });
        EXPECT_EQ(lines.size(), 5);
    }
    auto content = GetTestFileAsString();

    {
        std::ofstream fs;
        fs.open(GetTestFileName(), std::ofstream::trunc);
        fs.close();
    }
    std::this_thread::sleep_for(100ms);
    for (char c : content)
    {
        std::ofstream fs;
        fs.open(GetTestFileName(), std::ofstream::app);
        fs << c;
        // just flushing the fstream doesn't force a trigger of Find....ChangeNotification, but closing the fstream does the trick
        fs.flush();
        fs.close();
        Sleep(20);
    }

    std::this_thread::sleep_for(200ms);
    Lines lines;
    executor->Call([&] { lines = logsources.GetLines(); });
    for (auto& line : lines)
    {
        EXPECT_EQ(line.message.find("xception"), std::string::npos);
        // std::cout << line.message << std::endl;
    }
    EXPECT_EQ(lines.size(), 6);
    EXPECT_EQ(lines.at(0).message.back(), '0'); // line ends in '...offset 0'
    EXPECT_EQ(lines.at(1).message, ("File Identification Header, DebugView++ Format Version 1"));
    EXPECT_EQ(lines.at(2).message, "test message 1");
    EXPECT_EQ(lines.at(3).message, "test message 2");
    EXPECT_EQ(lines.at(4).message, "test message 3");
    EXPECT_EQ(lines.at(5).message, "message 4 (zero time message)");
}

std::string CreateAsciiTestFile()
{
    auto filename = GetTestFileName();
    std::ofstream fs;
    fs.open(filename, std::ofstream::trunc);
    fs << "This is the first line\n";
    fs << "\n"; // empty line
    fs << "This is the last line\n";
    return filename;
}

TEST(DebugViewPlusPlusTest, LogSourceAnyFileReaderEmptyLines)
{
    using namespace std::chrono_literals;
    auto executor = std::make_unique<ActiveExecutorClient>();
    LogSources logsources(*executor, true);
    auto filename = CreateAsciiTestFile();
    executor->Call([&] { logsources.SetAutoNewLine(true); });
    executor->Call([&] { logsources.AddAnyFileReader(WStr(filename), true); });

    {
        auto lines = WaitForLines(*executor, logsources, 4);
        EXPECT_EQ(lines.size(), 4);
        EXPECT_NE(lines.at(0).message.find("tailing"), std::string::npos);
        EXPECT_NE(lines.at(1).message.find("first"), std::string::npos);
        EXPECT_EQ(lines.at(2).message, "") << "The expected newline is gone!";
        EXPECT_NE(lines.at(3).message.find("last"), std::string::npos);
        for (auto& line : lines)
        {
            EXPECT_EQ(line.message.find("xception"), std::string::npos);
            std::cout << line.message << std::endl;
        }
    }
}

TEST(DebugViewPlusPlusTest, LogSourceLoopbackOrdering)
{
    using namespace std::chrono_literals;
    auto executor = std::make_unique<ActiveExecutorClient>();
    LogSources logsources(*executor, true);
    auto filename = CreateAsciiTestFile();
    executor->Call([&] { logsources.SetAutoNewLine(true); });
    executor->Call([&] { logsources.AddMessage("Loopback message 1"); });
    executor->Call([&] { logsources.AddMessage("Loopback message 2"); });
    executor->Call([&] { logsources.AddMessage("Loopback message 3"); });
    executor->Call([&] { logsources.AddAnyFileReader(WStr(filename), true); });

    auto lines = WaitForLines(*executor, logsources, 7);

    EXPECT_EQ(lines.at(0).message, "Loopback message 1");
    EXPECT_EQ(lines.at(1).message, "Loopback message 2");
    EXPECT_EQ(lines.at(2).message, "Loopback message 3");
    EXPECT_NE(lines.at(3).message.find("tailing"), std::string::npos);
    EXPECT_NE(lines.at(4).message.find("first"), std::string::npos);
    EXPECT_EQ(lines.at(5).message, "") << "The expected newline is gone!";
    EXPECT_NE(lines.at(6).message.find("last"), std::string::npos);
    for (auto& line : lines)
    {
        std::cout << line.message << std::endl;
    }
}

#pragma warning(disable : 4996)

#ifndef _HAS_CXX17

std::string CreateUTF16LETestFile(int linecount)
{
    auto filename = GetTestFileName();
    std::wfstream fs;
    fs.imbue(std::locale(fs.getloc(), new std::codecvt_utf16<wchar_t, 0x10ffff, std::little_endian>));
    fs.open(filename, std::ios::binary | std::ios::trunc | std::ios::in | std::ios::out);
    for (int i = 0; i < linecount; ++i)
    {
        fs << "This is line number [" << i + 1 << "]\n";
    }
    fs.close();
    return filename;
}

TEST(DebugViewPlusPlusTest, LoadUTF16LE)
{
    using namespace std::chrono_literals;
    auto executor = std::make_unique<ActiveExecutorClient>();
    LogSources logsources(*executor, true);
    int lineCount = 65000;
    auto filename = CreateUTF16LETestFile(lineCount);
    executor->Call([&] { logsources.SetAutoNewLine(true); });
    executor->Call([&] { logsources.AddAnyFileReader(WStr(filename), true); });

    // assumption: should be done in 4 seconds, even in debug mode
    size_t totalLines = 0;
    for (int i = 0; i < 20; ++i)
    {
        std::this_thread::sleep_for(200ms);
        Lines lines;
        executor->Call([&] { lines = logsources.GetLines(); });
        totalLines += lines.size();
    }

    // (lineCount + 1) because the first line looks like: "Started tailing ....txt identified as '...'
    EXPECT_EQ(totalLines, (lineCount + 1));
}

#endif

// add test simulating MFC application behaviour (pressing pause/unpause lots of times during significant incomming messages)


namespace DarkThemeTest {

// --- ResolveThemeKind ---
TEST(DarkThemeTest, Resolve_Auto_Light)
{
    ThemeEnvironment env{false, false};
    EXPECT_TRUE(ResolveThemeKind(ThemeOverride::Auto, env) == ThemeKind::Light);
}
TEST(DarkThemeTest, Resolve_Auto_Dark)
{
    ThemeEnvironment env{false, true};
    EXPECT_TRUE(ResolveThemeKind(ThemeOverride::Auto, env) == ThemeKind::Dark);
}
TEST(DarkThemeTest, Resolve_ForceDark_SystemLight)
{
    ThemeEnvironment env{false, false};
    EXPECT_TRUE(ResolveThemeKind(ThemeOverride::ForceDark, env) == ThemeKind::Dark);
}
TEST(DarkThemeTest, Resolve_ForceLight_SystemDark)
{
    ThemeEnvironment env{false, true};
    EXPECT_TRUE(ResolveThemeKind(ThemeOverride::ForceLight, env) == ThemeKind::Light);
}
TEST(DarkThemeTest, Resolve_HighContrast_Wins_ForceDark)
{
    ThemeEnvironment env{true, false};
    EXPECT_TRUE(ResolveThemeKind(ThemeOverride::ForceDark, env) == ThemeKind::HighContrast);
}
TEST(DarkThemeTest, Resolve_HighContrast_Wins_ForceLight)
{
    ThemeEnvironment env{true, true};
    EXPECT_TRUE(ResolveThemeKind(ThemeOverride::ForceLight, env) == ThemeKind::HighContrast);
}
TEST(DarkThemeTest, Resolve_HighContrast_Wins_Auto)
{
    ThemeEnvironment env{true, false};
    EXPECT_TRUE(ResolveThemeKind(ThemeOverride::Auto, env) == ThemeKind::HighContrast);
}

// --- NativeProcessMode ---
TEST(DarkThemeTest, NativeMode_ForceDark_ForceDark)
{
    // a light Windows with the Dark theme forced: the popup menus follow the process mode
    ThemeEnvironment env{false, false};
    EXPECT_TRUE(ResolveNativeProcessMode(ThemeOverride::ForceDark, env) == NativeProcessMode::ForceDark);
}
TEST(DarkThemeTest, NativeMode_Auto_AllowDark)
{
    ThemeEnvironment env{false, true};
    EXPECT_TRUE(ResolveNativeProcessMode(ThemeOverride::Auto, env) == NativeProcessMode::AllowDark);
}
TEST(DarkThemeTest, NativeMode_ForceLight_ForceLight)
{
    ThemeEnvironment env{false, true};
    EXPECT_TRUE(ResolveNativeProcessMode(ThemeOverride::ForceLight, env) == NativeProcessMode::ForceLight);
}
TEST(DarkThemeTest, NativeMode_HighContrast_Default)
{
    ThemeEnvironment env{true, true};
    EXPECT_TRUE(ResolveNativeProcessMode(ThemeOverride::ForceDark, env) == NativeProcessMode::Default);
}
TEST(DarkThemeTest, NativeMode_Auto_HighContrast_Default)
{
    ThemeEnvironment env{true, false};
    EXPECT_TRUE(ResolveNativeProcessMode(ThemeOverride::Auto, env) == NativeProcessMode::Default);
}
TEST(DarkThemeTest, NativeMode_ForceLight_HighContrast_Default)
{
    ThemeEnvironment env{true, true};
    EXPECT_TRUE(ResolveNativeProcessMode(ThemeOverride::ForceLight, env) == NativeProcessMode::Default);
}

// --- ParseThemeOverride ---
TEST(DarkThemeTest, Parse_ValidValues)
{
    EXPECT_TRUE(ParseThemeOverride(0) == ThemeOverride::Auto);
    EXPECT_TRUE(ParseThemeOverride(1) == ThemeOverride::ForceDark);
    EXPECT_TRUE(ParseThemeOverride(2) == ThemeOverride::ForceLight);
}
TEST(DarkThemeTest, Parse_InvalidFallsToAuto)
{
    EXPECT_TRUE(ParseThemeOverride(3)           == ThemeOverride::Auto);
    EXPECT_TRUE(ParseThemeOverride(0xFFFFFFFF)  == ThemeOverride::Auto);
}

// --- ResolveThemeRefresh (logique de décision partagée par ThemeManager::RequestRefresh
// et ThemeManager::ConsumeRefresh — extraite en fonction pure pour être testable ici) ---
TEST(DarkThemeTest, RefreshDecision_NoOp_WhenNothingChanges)
{
    ThemeEnvironment env{false, false}; // Auto, système clair
    auto decision = ResolveThemeRefresh(ThemeOverride::Auto, ThemeKind::Light, env, ThemeRefreshReason::UserOverrideChanged);
    EXPECT_TRUE(decision.kind == ThemeKind::Light);
    EXPECT_TRUE(!decision.needsPalette);
}
TEST(DarkThemeTest, RefreshDecision_SystemColorsChanged_ForcesPaletteEvenIfKindUnchanged)
{
    ThemeEnvironment env{false, false};
    // Le kind courant correspond déjà au kind résolu : seul le flag SystemColorsChanged
    // doit forcer needsPalette=true (comportement préservé tel quel, pas "corrigé").
    auto decision = ResolveThemeRefresh(ThemeOverride::Auto, ThemeKind::Light, env, ThemeRefreshReason::SystemColorsChanged);
    EXPECT_TRUE(decision.kind == ThemeKind::Light);
    EXPECT_TRUE(decision.needsPalette);
}
TEST(DarkThemeTest, RefreshDecision_NativeThemeChanged_ForcesPaletteEvenIfKindUnchanged)
{
    ThemeEnvironment env{false, true}; // Auto, système sombre
    // WM_THEMECHANGED (rechargement du moteur de styles visuels uxtheme) peut survenir
    // sans que AppsUseLightTheme/high-contrast n'ait changé (ex. service de thème qui
    // termine son initialisation après logon, reprise de veille, reconnexion RDP) : le
    // ListView/Header peut alors avoir perdu son thème "DarkMode_Explorer"/SetBkColor
    // côté OS. Comme SystemColorsChanged, ce flag doit à lui seul forcer needsPalette=true.
    auto decision = ResolveThemeRefresh(ThemeOverride::Auto, ThemeKind::Dark, env, ThemeRefreshReason::NativeThemeChanged);
    EXPECT_TRUE(decision.kind == ThemeKind::Dark);
    EXPECT_TRUE(decision.needsPalette);
}
TEST(DarkThemeTest, RefreshDecision_HighContrast_TransitionBackToForceDark)
{
    // HC s'active : gagne sur la préférence ForceDark
    ThemeEnvironment hcOn{true, false};
    auto decisionOn = ResolveThemeRefresh(ThemeOverride::ForceDark, ThemeKind::Light, hcOn, ThemeRefreshReason::HighContrastChanged);
    EXPECT_TRUE(decisionOn.kind == ThemeKind::HighContrast);

    // HC se désactive : retour à la cible de ForceDark — la préférence elle-même n'a
    // jamais été mutée par cette fonction (passée par valeur à chaque appel).
    ThemeEnvironment hcOff{false, false};
    auto decisionOff = ResolveThemeRefresh(ThemeOverride::ForceDark, decisionOn.kind, hcOff, ThemeRefreshReason::HighContrastChanged);
    EXPECT_TRUE(decisionOff.kind == ThemeKind::Dark);
    EXPECT_TRUE(decisionOff.needsPalette);
}

// --- ContrastRatio ---
TEST(DarkThemeTest, Contrast_BlackOnWhite_Is21)
{
    EXPECT_TRUE(ContrastRatio(RGB(0,0,0), RGB(255,255,255)) >= 20.9);
}
TEST(DarkThemeTest, Contrast_SameColor_Is1)
{
    double r = ContrastRatio(RGB(128,128,128), RGB(128,128,128));
    EXPECT_TRUE(r >= 0.99); EXPECT_TRUE(r <= 1.01);
}

// --- Dark palette contrasts ≥ 4.5:1 ---
TEST(DarkThemeTest, DarkPalette_AllTextPairs)
{
    SystemColors sys{};
    auto p = BuildThemePalette(ThemeKind::Dark, sys);
    constexpr double k = 4.5;
    EXPECT_TRUE(ContrastRatio(p.text,              p.windowBackground)        >= k);
    EXPECT_TRUE(ContrastRatio(p.selectionText,     p.selectionBackground)     >= k);
    EXPECT_TRUE(ContrastRatio(p.findText,          p.findBackground)          >= k);
    EXPECT_TRUE(ContrastRatio(p.dragSelectionText, p.dragSelectionBackground) >= k);
    EXPECT_TRUE(ContrastRatio(p.quickFilterText,   p.quickFilterBackground)   >= k);
    EXPECT_TRUE(ContrastRatio(p.regexErrorText,    p.regexErrorBackground)    >= k);
}
TEST(DarkThemeTest, DarkPalette_Separator_3to1)
{
    SystemColors sys{};
    auto p = BuildThemePalette(ThemeKind::Dark, sys);
    EXPECT_TRUE(ContrastRatio(p.separator, p.windowBackground) >= 3.0);
}

// --- Light palette contrasts ---
TEST(DarkThemeTest, LightPalette_HardcodedPairs)
{
    SystemColors sys{};
    auto p = BuildThemePalette(ThemeKind::Light, sys);
    constexpr double k = 4.5;
    EXPECT_TRUE(ContrastRatio(p.findText,          p.findBackground)          >= k);
    EXPECT_TRUE(ContrastRatio(p.dragSelectionText, p.dragSelectionBackground) >= k);
    EXPECT_TRUE(ContrastRatio(p.quickFilterText,   p.quickFilterBackground)   >= k);
    EXPECT_TRUE(ContrastRatio(p.regexErrorText,    p.regexErrorBackground)    >= k);
}

// --- HighContrast palette uses SystemColors ---
TEST(DarkThemeTest, HCPalette_UsesInjectedColors)
{
    SystemColors sys{};
    sys.highlight     = RGB(0, 0, 200);
    sys.highlightText = RGB(255, 255, 0);
    sys.window        = RGB(0, 0, 0);
    auto p = BuildThemePalette(ThemeKind::HighContrast, sys);
    EXPECT_TRUE(p.windowBackground == sys.window);
    EXPECT_TRUE(p.findBackground   == sys.highlight);
    EXPECT_TRUE(p.findText         == sys.highlightText);
    EXPECT_TRUE(p.regexErrorBackground == sys.highlight);
}

// --- BuildThemePalette determinism ---
TEST(DarkThemeTest, LegacyDarkThemeValueIsMigrated)
{
    EXPECT_TRUE(ResolveStoredThemeOverride(std::nullopt, 1u) == ThemeOverride::ForceDark);
    EXPECT_TRUE(ResolveStoredThemeOverride(std::nullopt, 0u) == ThemeOverride::Auto);
    EXPECT_TRUE(ResolveStoredThemeOverride(std::nullopt, std::nullopt) == ThemeOverride::Auto);
    // an override that is stored already wins over the legacy value
    EXPECT_TRUE(ResolveStoredThemeOverride(2u, 1u) == ThemeOverride::ForceLight);
    EXPECT_TRUE(ResolveStoredThemeOverride(0u, 1u) == ThemeOverride::Auto);
}
TEST(DarkThemeTest, BuildThemePalette_IsDeterministic)
{
    SystemColors sys{};
    auto p1 = BuildThemePalette(ThemeKind::Dark, sys);
    auto p2 = BuildThemePalette(ThemeKind::Dark, sys);
    EXPECT_TRUE(p1.windowBackground == p2.windowBackground);
    EXPECT_TRUE(p1.text             == p2.text);
}

} // namespace DarkThemeTest

namespace ToolbarIconSetTest {

namespace fs = std::filesystem;

// Unique temp directory removed on destruction.
struct TempDir
{
    fs::path path;
    TempDir()
    {
        std::random_device rd;
        path = fs::temp_directory_path() / (L"dvpp-iconset-" + std::to_wstring(rd()) + L"-" + std::to_wstring(rd()));
        fs::create_directories(path);
    }
    ~TempDir()
    {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
    fs::path Dir(const std::wstring& name) const
    {
        auto p = path / name;
        fs::create_directories(p);
        return p;
    }
    fs::path File(const std::wstring& name) const
    {
        auto p = path / name;
        std::ofstream(p).put('x');
        return p;
    }
};

TEST(ToolbarIconSetTest, IsValidSetName_AcceptsAndRejects)
{
    using ToolbarIconSet::IsValidSetName;
    EXPECT_TRUE(IsValidSetName(L"Flat"));
    EXPECT_TRUE(IsValidSetName(L"My Set (v2)+1_a-b.c"));
    EXPECT_TRUE(!IsValidSetName(L""));
    EXPECT_TRUE(!IsValidSetName(L"."));
    EXPECT_TRUE(!IsValidSetName(L".."));
    EXPECT_TRUE(!IsValidSetName(L".import-123"));
    EXPECT_TRUE(!IsValidSetName(L"abc."));
    EXPECT_TRUE(!IsValidSetName(L"abc "));
    EXPECT_TRUE(!IsValidSetName(L"a/b"));
    EXPECT_TRUE(!IsValidSetName(L"a\\b"));
    EXPECT_TRUE(!IsValidSetName(L"C:x"));
    EXPECT_TRUE(!IsValidSetName(L"a&b"));
    EXPECT_TRUE(!IsValidSetName(L"Ic\u00F4nes"));
    EXPECT_TRUE(!IsValidSetName(L"NUL"));
    EXPECT_TRUE(!IsValidSetName(L"nul"));
    EXPECT_TRUE(!IsValidSetName(L"CON.txt"));
    EXPECT_TRUE(!IsValidSetName(L"com1"));
    EXPECT_TRUE(!IsValidSetName(L"LPT9.x"));
    EXPECT_TRUE(IsValidSetName(L"COM0"));
    EXPECT_TRUE(IsValidSetName(L"console"));
    EXPECT_TRUE(!IsValidSetName(L"COM\u00B9"));
    EXPECT_TRUE(IsValidSetName(std::wstring(64, L'a')));
    EXPECT_TRUE(!IsValidSetName(std::wstring(65, L'a')));
}

TEST(ToolbarIconSetTest, ListSets_FiltersSortsAndDedups)
{
    TempDir a, b;
    a.Dir(L"zeta");
    a.Dir(L"Alpha");
    a.File(L"afile");
    a.Dir(L"NUL");          // invalid name
    a.Dir(L".import-guid"); // temp import folder
    a.Dir(L"Ic\u00F4nes");  // non ASCII
    b.Dir(L"alpha");        // duplicate of Alpha, different case
    b.Dir(L"Beta");
    auto sets = ToolbarIconSet::ListSets({a.path, b.path});
    std::vector<std::wstring> expected{L"Alpha", L"Beta", L"zeta"};
    EXPECT_TRUE((sets == expected));
}

TEST(ToolbarIconSetTest, ListSets_MissingRootIsIgnored)
{
    TempDir a;
    a.Dir(L"one");
    auto sets = ToolbarIconSet::ListSets({a.path / L"does-not-exist", a.path});
    EXPECT_TRUE(sets.size() == 1u);
    EXPECT_TRUE(ToolbarIconSet::ListSets({}).empty());
}

TEST(ToolbarIconSetTest, ListSets_CapsAt64)
{
    TempDir a;
    for (int i = 0; i < 70; ++i)
        a.Dir(L"set" + std::to_wstring(1000 + i));
    EXPECT_TRUE(ToolbarIconSet::ListSets({a.path}).size() == ToolbarIconSet::kMaxSets);
}

TEST(ToolbarIconSetTest, ResolveSetDir_LocalWinsAndFileDoesNotMask)
{
    TempDir local, profile;
    local.Dir(L"Both");
    profile.Dir(L"Both");
    profile.Dir(L"OnlyProfile");
    local.File(L"OnlyProfile"); // a plain file must not hide the profile folder
    auto both = ToolbarIconSet::ResolveSetDir({local.path, profile.path}, L"Both");
    ASSERT_TRUE(both.has_value());
    EXPECT_TRUE((*both == local.path / L"Both"));
    auto onlyProfile = ToolbarIconSet::ResolveSetDir({local.path, profile.path}, L"OnlyProfile");
    ASSERT_TRUE(onlyProfile.has_value());
    EXPECT_TRUE((*onlyProfile == profile.path / L"OnlyProfile"));
    EXPECT_TRUE(!ToolbarIconSet::ResolveSetDir({local.path, profile.path}, L"missing").has_value());
}

TEST(ToolbarIconSetTest, ResolveSetDir_RejectsInvalidNames)
{
    TempDir a;
    a.Dir(L"ok");
    for (const std::wstring bad : {L"", L"..", L".", L"C:x", L"NUL", L"CON.txt", L"a/b", L"a\\b", L"abc.", L"abc ", L".hidden"})
        EXPECT_TRUE(!ToolbarIconSet::ResolveSetDir({a.path}, bad).has_value());
    EXPECT_TRUE(!ToolbarIconSet::ResolveSetDir({a.path}, std::wstring(65, L'a')).has_value());
}

TEST(ToolbarIconSetTest, ResolveIcon_FileOnly)
{
    TempDir a;
    auto set = a.Dir(L"s");
    std::ofstream(set / L"ID_FILE_OPEN.ico").put('x');
    fs::create_directories(set / L"ID_FILE_SAVE_LOG.ico"); // a directory, not a file
    EXPECT_TRUE(ToolbarIconSet::ResolveIcon(set, L"ID_FILE_OPEN").has_value());
    EXPECT_TRUE(!ToolbarIconSet::ResolveIcon(set, L"ID_FILE_SAVE_LOG").has_value());
    EXPECT_TRUE(!ToolbarIconSet::ResolveIcon(set, L"ID_VIEW_COPY").has_value());
}

TEST(ToolbarIconSetTest, ResolveIcon_ApplicationIconIsOptional)
{
    TempDir a;
    auto withIcon = a.Dir(L"with");
    std::ofstream(withIcon / (std::wstring(kApplicationIconName) + L".ico")).put('x');
    EXPECT_TRUE(ToolbarIconSet::ResolveIcon(withIcon, kApplicationIconName).has_value());
    EXPECT_TRUE(!ToolbarIconSet::ResolveIcon(a.Dir(L"without"), kApplicationIconName).has_value());
    EXPECT_TRUE(IconNameForCommand(128) == nullptr); // IDR_MAINFRAME is not a command: it stays out of the tables
}

TEST(ToolbarIconSetTest, ValidateNewSetName_Results)
{
    using ToolbarIconSet::NameCheck;
    TempDir local, profile;
    local.Dir(L"Taken");
    profile.Dir(L"OnProfile");
    local.File(L"AFile");
    auto roots = ToolbarIconSet::Roots{local.path, profile.path};
    EXPECT_TRUE((ToolbarIconSet::ValidateNewSetName(L"Fresh", roots) == NameCheck::Ok));
    EXPECT_TRUE((ToolbarIconSet::ValidateNewSetName(L"NUL", roots) == NameCheck::Invalid));
    EXPECT_TRUE((ToolbarIconSet::ValidateNewSetName(L"", roots) == NameCheck::Invalid));
    EXPECT_TRUE((ToolbarIconSet::ValidateNewSetName(L"taken", roots) == NameCheck::AlreadyExists));
    EXPECT_TRUE((ToolbarIconSet::ValidateNewSetName(L"ONPROFILE", roots) == NameCheck::AlreadyExists));
    EXPECT_TRUE((ToolbarIconSet::ValidateNewSetName(L"afile", roots) == NameCheck::AlreadyExists)); // a file of that name blocks the folder
}

TEST(ToolbarIconSetTest, ValidateNewSetName_PathTooLong)
{
    using ToolbarIconSet::NameCheck;
    TempDir a;
    // A root so long that <root>\<64-char name>\ID_VIEW_PREVIOUS_BOOKMARK.ico exceeds 240 characters while a 1-char name still fits (the path need not exist).
    fs::path longRoot = a.path;
    while (longRoot.native().size() < 180)
        longRoot /= L"deep-folder-name";
    auto roots = ToolbarIconSet::Roots{longRoot};
    EXPECT_TRUE((ToolbarIconSet::ValidateNewSetName(std::wstring(64, L'a'), roots) == NameCheck::Invalid));
    EXPECT_TRUE((ToolbarIconSet::ValidateNewSetName(L"a", roots) == NameCheck::Ok));
}

void Touch(const fs::path& dir, const std::wstring& file)
{
    fs::create_directories(dir);
    std::ofstream(dir / file).put('x');
}

TEST(ToolbarIconSetTest, ResolveVariantDir_SimpleSetIsUsedInEveryMode)
{
    TempDir a;
    auto set = a.Dir(L"s");
    Touch(set, L"ID_FILE_OPEN.ico");
    Touch(set / L"other", L"ID_FILE_OPEN.ico"); // a sub-folder that is neither dark nor light changes nothing
    for (auto kind : {ThemeKind::Light, ThemeKind::Dark, ThemeKind::HighContrast})
    {
        auto r = ToolbarIconSet::ResolveVariantDir(set, kind);
        ASSERT_TRUE(r.has_value());
        EXPECT_TRUE((*r == set));
    }
}

TEST(ToolbarIconSetTest, ResolveVariantDir_DualSetPicksTheVariantOfTheMode)
{
    TempDir a;
    auto set = a.Dir(L"s");
    Touch(set / L"dark", L"ID_FILE_OPEN.ico");
    Touch(set / L"light", L"ID_FILE_OPEN.ico");
    auto dark = ToolbarIconSet::ResolveVariantDir(set, ThemeKind::Dark);
    auto light = ToolbarIconSet::ResolveVariantDir(set, ThemeKind::Light);
    ASSERT_TRUE(dark.has_value() && light.has_value());
    EXPECT_TRUE((*dark == set / L"dark"));
    EXPECT_TRUE((*light == set / L"light"));
}

TEST(ToolbarIconSetTest, ResolveVariantDir_FolderNamesAreCaseInsensitive)
{
    TempDir a;
    auto set = a.Dir(L"s");
    Touch(set / L"DARK", L"ID_FILE_OPEN.ico");
    Touch(set / L"Light", L"ID_FILE_OPEN.ico");
    auto dark = ToolbarIconSet::ResolveVariantDir(set, ThemeKind::Dark);
    auto light = ToolbarIconSet::ResolveVariantDir(set, ThemeKind::Light);
    ASSERT_TRUE(dark.has_value() && light.has_value());
    EXPECT_TRUE((dark->filename() == L"DARK"));
    EXPECT_TRUE((light->filename() == L"Light"));
}

TEST(ToolbarIconSetTest, ResolveVariantDir_MissingVariantMeansBuiltInIcons)
{
    TempDir a;
    auto onlyDark = a.Dir(L"d");
    Touch(onlyDark / L"dark", L"ID_FILE_OPEN.ico");
    EXPECT_TRUE(ToolbarIconSet::ResolveVariantDir(onlyDark, ThemeKind::Dark).has_value());
    EXPECT_TRUE(!ToolbarIconSet::ResolveVariantDir(onlyDark, ThemeKind::Light).has_value());
    auto onlyLight = a.Dir(L"l");
    Touch(onlyLight / L"light", L"ID_FILE_OPEN.ico");
    EXPECT_TRUE(ToolbarIconSet::ResolveVariantDir(onlyLight, ThemeKind::Light).has_value());
    EXPECT_TRUE(!ToolbarIconSet::ResolveVariantDir(onlyLight, ThemeKind::Dark).has_value());
}

TEST(ToolbarIconSetTest, ResolveVariantDir_DualSetInHighContrastMeansBuiltInIcons)
{
    TempDir a;
    auto set = a.Dir(L"s");
    Touch(set / L"dark", L"ID_FILE_OPEN.ico");
    Touch(set / L"light", L"ID_FILE_OPEN.ico");
    EXPECT_TRUE(!ToolbarIconSet::ResolveVariantDir(set, ThemeKind::HighContrast).has_value());
}

TEST(ToolbarIconSetTest, ResolveVariantDir_RootIconsAreIgnoredOnceAVariantFolderExists)
{
    TempDir a;
    auto set = a.Dir(L"s");
    Touch(set, L"ID_FILE_OPEN.ico");
    Touch(set / L"dark", L"ID_FILE_OPEN.ico");
    auto light = ToolbarIconSet::ResolveVariantDir(set, ThemeKind::Light);
    EXPECT_TRUE(!light.has_value()); // not the root icons
    auto dark = ToolbarIconSet::ResolveVariantDir(set, ThemeKind::Dark);
    ASSERT_TRUE(dark.has_value());
    EXPECT_TRUE((*dark == set / L"dark"));
}

TEST(ToolbarIconSetTest, ResolveVariantDir_AFileNamedDarkDoesNotMakeADualSet)
{
    TempDir a;
    auto set = a.Dir(L"s");
    Touch(set, L"ID_FILE_OPEN.ico");
    a.File(L"s\\dark");
    auto r = ToolbarIconSet::ResolveVariantDir(set, ThemeKind::Light);
    ASSERT_TRUE(r.has_value());
    EXPECT_TRUE((*r == set));
}

TEST(ToolbarIconSetTest, DualSetWithoutRootIcons_IsListedAndResolvable)
{
    TempDir a;
    Touch(a.path / L"Dual" / L"dark", L"ID_FILE_OPEN.ico");
    auto sets = ToolbarIconSet::ListSets({a.path});
    ASSERT_TRUE(sets.size() == 1u);
    EXPECT_TRUE((sets[0] == L"Dual"));
    auto dir = ToolbarIconSet::ResolveSetDir({a.path}, L"Dual");
    ASSERT_TRUE(dir.has_value());
    EXPECT_TRUE((*dir == a.path / L"Dual"));
}

} // namespace ToolbarIconSetTest

namespace IconSetImporterTest {

namespace fs = std::filesystem;
using ToolbarIconSetTest::TempDir;

struct ArcEntry
{
    std::wstring name;
    std::vector<unsigned char> data;
};

std::vector<unsigned char> IcoBytes(std::size_t size = 40, unsigned char fill = 7)
{
    std::vector<unsigned char> data(size, fill);
    data[0] = 0;
    data[1] = 0;
    data[2] = 1;
    data[3] = 0;
    return data;
}

std::string WideToUtf8(const std::wstring& text)
{
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string result(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), result.data(), size, nullptr, nullptr);
    return result;
}

// Writes a ZIP or 7z archive with libarchive's writer.
void WriteArchive(const fs::path& path, bool sevenZip, const std::vector<ArcEntry>& entries, bool encrypt = false)
{
    archive* a = archive_write_new();
    ASSERT_TRUE(a != nullptr);
    if (sevenZip)
    {
        archive_write_set_format_7zip(a);
    }
    else
    {
        archive_write_set_format_zip(a);
        archive_write_set_options(a, "zip:hdrcharset=UTF-8");
    }
    if (encrypt)
    {
        ASSERT_TRUE(archive_write_set_options(a, "zip:encryption=zipcrypt") == ARCHIVE_OK);
        ASSERT_TRUE(archive_write_set_passphrase(a, "secret") == ARCHIVE_OK);
    }
    ASSERT_TRUE(archive_write_open_filename_w(a, path.c_str()) == ARCHIVE_OK);
    for (const auto& e : entries)
    {
        archive_entry* entry = archive_entry_new();
        const auto utf8Name = WideToUtf8(e.name);
        archive_entry_update_pathname_utf8(entry, utf8Name.c_str());
        archive_entry_set_size(entry, static_cast<la_int64_t>(e.data.size()));
        archive_entry_set_filetype(entry, AE_IFREG);
        archive_entry_set_perm(entry, 0644);
        ASSERT_TRUE(archive_write_header(a, entry) == ARCHIVE_OK);
        if (!e.data.empty())
            archive_write_data(a, e.data.data(), e.data.size());
        archive_entry_free(entry);
    }
    archive_write_close(a);
    archive_write_free(a);
}

const std::vector<std::wstring>& Expected()
{
    static const std::vector<std::wstring> names = {L"ID_FILE_OPEN",  L"ID_FILE_SAVE_LOG",  L"ID_VIEW_COPY",       L"ID_LOG_CLEAR",
                                                    L"ID_LOG_PAUSE", L"ID_LOG_DISPLAY_PAUSE", L"ID_VIEW_SCROLL",   L"ID_VIEW_TIME",
                                                    L"ID_OPTIONS_FONT", L"ID_VIEW_FILTER",   L"ID_OPTIONS_LINKVIEWS", L"ID_VIEW_BOOKMARK",
                                                    L"ID_VIEW_PREVIOUS_BOOKMARK", L"ID_VIEW_NEXT_BOOKMARK", L"ID_VIEW_CLEAR_BOOKMARKS"};
    return names;
}

std::vector<ArcEntry> FullSet(const std::wstring& prefix = L"")
{
    std::vector<ArcEntry> entries;
    for (const auto& n : Expected())
        entries.push_back({prefix + n + L".ico", IcoBytes()});
    return entries;
}

bool NoTempFolders(const fs::path& root)
{
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(root, ec))
        if (e.path().filename().wstring().rfind(L".import-", 0) == 0)
            return false;
    return true;
}

struct ImporterFixture : ::testing::Test
{
    TempDir local;
    TempDir profile;
    TempDir work;
    std::atomic<bool> cancel{false};
    ToolbarIconSet::Roots roots{local.path / L"res", profile.path};
    ImportResult Import(const fs::path& archive, const std::wstring& name = L"Imported")
    {
        return ImportArchive(archive, roots, name, Expected(), cancel);
    }
};

TEST_F(ImporterFixture, Zip_FullSet_IsImportedInLocalRoot)
{
    const auto zip = work.path / L"a.zip";
    WriteArchive(zip, false, FullSet());
    const auto r = Import(zip);
    ASSERT_TRUE(r.ok) << WideToUtf8(r.error);
    EXPECT_TRUE(r.imported == 15u);
    EXPECT_TRUE(r.missing.empty());
    EXPECT_TRUE((r.rootUsed == roots[0]));
    EXPECT_TRUE(fs::is_regular_file(local.path / L"res" / L"Imported" / L"ID_FILE_OPEN.ico"));
    EXPECT_TRUE(NoTempFolders(roots[0]));
}

TEST_F(ImporterFixture, Zip_RenameBlockedForAWhile_IsRetried)
{
    const auto zip = work.path / L"a.zip";
    WriteArchive(zip, false, FullSet());
    std::atomic<bool> stop{false};
    std::atomic<std::chrono::steady_clock::rep> heldAt{0}; // when the folder was opened, 0 = never
    // Plays the virus scanner: opens the temporary folder without FILE_SHARE_DELETE (so the rename fails) and releases it after 300 ms.
    std::thread blocker([&] {
        HANDLE h = INVALID_HANDLE_VALUE;
        while (!stop && h == INVALID_HANDLE_VALUE)
        {
            std::error_code ec;
            for (fs::directory_iterator it(roots[0], ec), end; !ec && it != end && h == INVALID_HANDLE_VALUE; it.increment(ec))
            {
                h = ::CreateFileW(it->path().c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
            }
        }
        if (h != INVALID_HANDLE_VALUE)
        {
            heldAt = std::chrono::steady_clock::now().time_since_epoch().count();
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            ::CloseHandle(h);
        }
    });
    const auto start = std::chrono::steady_clock::now();
    const auto r = Import(zip);
    const auto end = std::chrono::steady_clock::now();
    stop = true;
    blocker.join();
    // The blocker polls: when it opened the folder after the rename (the import is quick) nothing was tested, which is not a failure of the code.
    const auto heldSince = std::chrono::steady_clock::time_point(std::chrono::steady_clock::duration(heldAt.load()));
    if (heldAt == 0 || (r.ok && end - heldSince < std::chrono::milliseconds(250)))
    {
        GTEST_SKIP() << "the blocker was too slow to hold the folder before the rename";
    }
    ASSERT_TRUE(r.ok) << WideToUtf8(r.error) << " import ms=" << std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count() << " held for ms=" << std::chrono::duration_cast<std::chrono::milliseconds>(end - heldSince).count(); // the rename waited for the release instead of failing
    EXPECT_TRUE(fs::is_regular_file(r.setDir / L"ID_FILE_OPEN.ico"));
    EXPECT_TRUE(NoTempFolders(roots[0]));
}

TEST_F(ImporterFixture, SevenZip_PartialSet_ReportsMissing)
{
    const auto z = work.path / L"a.7z";
    WriteArchive(z, true, {{L"ID_FILE_OPEN.ico", IcoBytes()}, {L"id_view_copy.ICO", IcoBytes()}, {L"readme.txt", {1, 2, 3}}});
    const auto r = Import(z);
    ASSERT_TRUE(r.ok) << WideToUtf8(r.error);
    EXPECT_TRUE(r.imported == 2u);
    EXPECT_TRUE(r.missing.size() == 13u);
    EXPECT_TRUE(fs::is_regular_file(r.setDir / L"ID_VIEW_COPY.ico")); // canonical name casing
}

TEST_F(ImporterFixture, TrapPaths_OnlyBaseNamesAreUsed)
{
    const auto zip = work.path / L"a.zip";
    WriteArchive(zip, false, {{L"../../evil.ico", IcoBytes()}, {L"C:\\x\\ID_FILE_OPEN.ico", IcoBytes()}, {L"sub/dir/ID_VIEW_COPY.ico", IcoBytes()}});
    const auto r = Import(zip);
    ASSERT_TRUE(r.ok) << WideToUtf8(r.error);
    EXPECT_TRUE(r.imported == 2u);
    EXPECT_TRUE(!fs::exists(local.path / L"evil.ico"));
    EXPECT_TRUE(!fs::exists(local.path / L"res" / L"evil.ico"));
    EXPECT_TRUE(!fs::exists(work.path.parent_path() / L"evil.ico"));
}

TEST_F(ImporterFixture, OversizedAndNonIcoEntries_AreIgnored)
{
    const auto zip = work.path / L"a.zip";
    std::vector<unsigned char> notIco(40, 9);
    WriteArchive(zip, false, {{L"ID_FILE_OPEN.ico", IcoBytes(2 * 1024 * 1024)}, {L"ID_VIEW_COPY.ico", notIco}, {L"ID_LOG_CLEAR.ico", IcoBytes()}});
    const auto r = Import(zip);
    ASSERT_TRUE(r.ok) << WideToUtf8(r.error);
    EXPECT_TRUE(r.imported == 1u);
    EXPECT_TRUE(fs::is_regular_file(r.setDir / L"ID_LOG_CLEAR.ico"));
}

TEST_F(ImporterFixture, Duplicates_FirstWins)
{
    const auto zip = work.path / L"a.zip";
    WriteArchive(zip, false, {{L"a/ID_FILE_OPEN.ico", IcoBytes(40, 1)}, {L"b/ID_FILE_OPEN.ico", IcoBytes(60, 2)}});
    const auto r = Import(zip);
    ASSERT_TRUE(r.ok) << WideToUtf8(r.error);
    EXPECT_TRUE(fs::file_size(r.setDir / L"ID_FILE_OPEN.ico") == 40u);
}

TEST_F(ImporterFixture, NoRecognizedIcon_IsAnErrorAndCreatesNothing)
{
    const auto zip = work.path / L"a.zip";
    WriteArchive(zip, false, {{L"readme.txt", {1, 2, 3}}});
    const auto r = Import(zip);
    EXPECT_TRUE(!r.ok);
    EXPECT_TRUE(!fs::exists(roots[0] / L"Imported"));
    EXPECT_TRUE(!fs::exists(roots[1] / L"Imported"));
}

TEST_F(ImporterFixture, EmptyArchive_And_Garbage_AreErrors)
{
    const auto empty = work.path / L"empty.zip";
    WriteArchive(empty, false, {});
    EXPECT_TRUE(!Import(empty).ok);
    const auto garbage = work.path / L"garbage.zip";
    std::ofstream(garbage, std::ios::binary) << "this is not an archive at all, just text";
    EXPECT_TRUE(!Import(garbage).ok);
    EXPECT_TRUE(!Import(work.path / L"does-not-exist.zip").ok);
}

TEST_F(ImporterFixture, EncryptedZip_IsAnError)
{
    const auto zip = work.path / L"enc.zip";
    WriteArchive(zip, false, FullSet(), true);
    const auto r = Import(zip);
    EXPECT_TRUE(!r.ok);
    EXPECT_TRUE((r.error.find(L"ncrypted") != std::wstring::npos));
    EXPECT_TRUE(!fs::exists(roots[0] / L"Imported"));
    EXPECT_TRUE(NoTempFolders(roots[0]));
}

TEST_F(ImporterFixture, ManyEntries_EarlyStopAndLimit)
{
    // the complete set first, then lots of junk: success, the scan stops as soon as everything is found
    auto head = FullSet();
    for (int i = 0; i < 1500; ++i)
        head.push_back({L"junk" + std::to_wstring(i) + L".txt", {1}});
    const auto zipHead = work.path / L"head.zip";
    WriteArchive(zipHead, false, head);
    const auto ok = Import(zipHead, L"Head");
    ASSERT_TRUE(ok.ok) << WideToUtf8(ok.error);
    EXPECT_TRUE(ok.imported == 15u);

    // more than 1000 junk entries before the icons: the icons are never reached, which is not an exception
    std::vector<ArcEntry> tail;
    for (int i = 0; i < 1100; ++i)
        tail.push_back({L"junk" + std::to_wstring(i) + L".txt", {1}});
    for (auto& e : FullSet())
        tail.push_back(std::move(e));
    const auto zipTail = work.path / L"tail.zip";
    WriteArchive(zipTail, false, tail);
    const auto none = Import(zipTail, L"Tail");
    EXPECT_TRUE(!none.ok);
    EXPECT_TRUE(!fs::exists(roots[0] / L"Tail"));
}

TEST_F(ImporterFixture, NonAsciiEntryNames_DoNotBreakTheImport)
{
    for (bool sevenZip : {false, true})
    {
        auto entries = FullSet();
        entries.insert(entries.begin(), {L"Ic\u00F4ne \u00E9t\u00E9.ico", IcoBytes()});
        entries.insert(entries.begin(), {L"\u65E5\u672C\u8A9E/ID_FILE_OPEN.ico", IcoBytes()});
        const auto arc = work.path / (sevenZip ? L"u.7z" : L"u.zip");
        WriteArchive(arc, sevenZip, entries);
        const auto r = Import(arc, sevenZip ? L"U7" : L"UZ");
        ASSERT_TRUE(r.ok) << WideToUtf8(r.error);
        EXPECT_TRUE(r.imported == 15u);
    }
}

TEST_F(ImporterFixture, LocalRootNotCreatable_FallsBackToProfile)
{
    const auto blocker = local.File(L"blocker"); // a file: nothing can be created below it
    roots[0] = blocker / L"res";
    const auto zip = work.path / L"a.zip";
    WriteArchive(zip, false, FullSet());
    const auto r = Import(zip);
    ASSERT_TRUE(r.ok) << WideToUtf8(r.error);
    EXPECT_TRUE((r.rootUsed == profile.path));
    EXPECT_TRUE(fs::is_directory(profile.path / L"Imported"));
}

TEST_F(ImporterFixture, InvalidOrTakenName_IsRefused)
{
    const auto zip = work.path / L"a.zip";
    WriteArchive(zip, false, FullSet());
    EXPECT_TRUE(!Import(zip, L"NUL").ok);
    EXPECT_TRUE(!Import(zip, L"..").ok);
    profile.Dir(L"Taken");
    EXPECT_TRUE(!Import(zip, L"taken").ok);
}

TEST_F(ImporterFixture, Cancel_StopsBeforeWriting)
{
    const auto zip = work.path / L"a.zip";
    WriteArchive(zip, false, FullSet());
    cancel = true;
    const auto r = Import(zip);
    EXPECT_TRUE(!r.ok);
    EXPECT_TRUE(!fs::exists(roots[0] / L"Imported"));
}

TEST_F(ImporterFixture, StaleTempFolders_AreRemovedByTheNextImport)
{
    fs::create_directories(roots[0]);
    const auto stale = roots[0] / L".import-stale";
    const auto fresh = roots[0] / L".import-fresh";
    fs::create_directories(stale);
    fs::create_directories(fresh);
    fs::last_write_time(stale, fs::file_time_type::clock::now() - std::chrono::hours(48));
    const auto zip = work.path / L"a.zip";
    WriteArchive(zip, false, FullSet());
    ASSERT_TRUE(Import(zip).ok);
    EXPECT_TRUE(!fs::exists(stale));
    EXPECT_TRUE(fs::exists(fresh));
}

std::vector<ArcEntry> FullSetIn(const std::wstring& folder)
{
    return FullSet(folder + L"/");
}

TEST_F(ImporterFixture, Variants_DarkAndLightGoToTheirSubfolders)
{
    auto entries = FullSetIn(L"dark");
    for (auto& e : FullSetIn(L"light"))
        entries.push_back(std::move(e));
    const auto zip = work.path / L"a.zip";
    WriteArchive(zip, false, entries);
    const auto r = Import(zip);
    ASSERT_TRUE(r.ok) << WideToUtf8(r.error);
    EXPECT_TRUE(r.imported == 30u);
    EXPECT_TRUE(r.missing.empty());
    EXPECT_TRUE(fs::is_regular_file(r.setDir / L"dark" / L"ID_FILE_OPEN.ico"));
    EXPECT_TRUE(fs::is_regular_file(r.setDir / L"light" / L"ID_VIEW_COPY.ico"));
    EXPECT_TRUE(!fs::exists(r.setDir / L"ID_FILE_OPEN.ico"));
    EXPECT_TRUE(NoTempFolders(roots[0]));
}

TEST_F(ImporterFixture, Variants_WrapperFolderCaseAndBackslashes)
{
    const auto zip = work.path / L"a.7z";
    WriteArchive(zip, true,
                 {{L"MySet\\DARK\\ID_FILE_OPEN.ico", IcoBytes()}, {L"MySet/Light/ID_FILE_OPEN.ico", IcoBytes()}, {L"MySet/ID_VIEW_COPY.ico", IcoBytes()}});
    const auto r = Import(zip);
    ASSERT_TRUE(r.ok) << WideToUtf8(r.error);
    EXPECT_TRUE(r.imported == 3u);
    EXPECT_TRUE(fs::is_regular_file(r.setDir / L"dark" / L"ID_FILE_OPEN.ico"));
    EXPECT_TRUE(fs::is_regular_file(r.setDir / L"light" / L"ID_FILE_OPEN.ico"));
    EXPECT_TRUE(fs::is_regular_file(r.setDir / L"ID_VIEW_COPY.ico")); // under a wrapper only: root
}

TEST_F(ImporterFixture, Variants_TraversalAndAbsolutePathsAreRejected)
{
    const auto zip = work.path / L"a.zip";
    WriteArchive(zip, false,
                 {{L"../dark/ID_FILE_OPEN.ico", IcoBytes()},
                  {L"w/../dark/ID_VIEW_COPY.ico", IcoBytes()},
                  {L"/dark/ID_LOG_CLEAR.ico", IcoBytes()},
                  {L"C:\\dark\\ID_LOG_PAUSE.ico", IcoBytes()},
                  {L"a/b/dark/ID_VIEW_TIME.ico", IcoBytes()},
                  {L"dark/ID_VIEW_SCROLL.ico", IcoBytes()}});
    const auto r = Import(zip);
    ASSERT_TRUE(r.ok) << WideToUtf8(r.error);
    EXPECT_TRUE(r.imported == 1u);
    EXPECT_TRUE(fs::is_regular_file(r.setDir / L"dark" / L"ID_VIEW_SCROLL.ico"));
    EXPECT_TRUE(!fs::exists(r.setDir / L"ID_FILE_OPEN.ico"));
    EXPECT_TRUE(!fs::exists(local.path / L"dark"));
    EXPECT_TRUE(!fs::exists(roots[0] / L"dark"));
}

TEST_F(ImporterFixture, Variants_FirstFileOfTheSameNameAndVariantWins)
{
    const auto zip = work.path / L"a.zip";
    WriteArchive(zip, false,
                 {{L"dark/ID_FILE_OPEN.ico", IcoBytes(40, 1)},
                  {L"x/dark/ID_FILE_OPEN.ico", IcoBytes(60, 2)},
                  {L"light/ID_FILE_OPEN.ico", IcoBytes(50, 3)},
                  {L"light/ID_FILE_OPEN.ico", IcoBytes(70, 4)}});
    const auto r = Import(zip);
    ASSERT_TRUE(r.ok) << WideToUtf8(r.error);
    EXPECT_TRUE(fs::file_size(r.setDir / L"dark" / L"ID_FILE_OPEN.ico") == 40u);
    EXPECT_TRUE(fs::file_size(r.setDir / L"light" / L"ID_FILE_OPEN.ico") == 50u);
}

TEST_F(ImporterFixture, Variants_RootAndVariantsTogetherAreAllImported)
{
    auto entries = FullSet();
    entries.push_back({L"dark/ID_FILE_OPEN.ico", IcoBytes()});
    const auto zip = work.path / L"a.zip";
    WriteArchive(zip, false, entries);
    const auto r = Import(zip);
    ASSERT_TRUE(r.ok) << WideToUtf8(r.error);
    EXPECT_TRUE(r.imported == 16u);
    EXPECT_TRUE(fs::is_regular_file(r.setDir / L"ID_FILE_OPEN.ico"));
    EXPECT_TRUE(fs::is_regular_file(r.setDir / L"dark" / L"ID_FILE_OPEN.ico"));
    EXPECT_TRUE(!fs::exists(r.setDir / L"light"));
}

TEST_F(ImporterFixture, Variants_PartialCountsArePerVariantPresent)
{
    // 2 icons in dark, 1 in light: 3 of 30 (two variants present, 15 expected each); nothing is expected of the root
    const auto zip = work.path / L"a.zip";
    WriteArchive(zip, false, {{L"dark/ID_FILE_OPEN.ico", IcoBytes()}, {L"dark/ID_VIEW_COPY.ico", IcoBytes()}, {L"light/ID_FILE_OPEN.ico", IcoBytes()}});
    const auto r = Import(zip);
    ASSERT_TRUE(r.ok) << WideToUtf8(r.error);
    EXPECT_TRUE(r.imported == 3u);
    EXPECT_TRUE(r.missing.size() == 27u);
    EXPECT_TRUE((std::find(r.missing.begin(), r.missing.end(), L"dark/ID_LOG_CLEAR") != r.missing.end()));
    EXPECT_TRUE((std::find(r.missing.begin(), r.missing.end(), L"ID_LOG_CLEAR") == r.missing.end()));
}

TEST_F(ImporterFixture, Variants_UnusableVariantEntriesAreNotWritten)
{
    std::vector<unsigned char> notIco(40, 9);
    const auto zip = work.path / L"a.zip";
    WriteArchive(zip, false, {{L"dark/ID_FILE_OPEN.ico", notIco}, {L"light/ID_FILE_OPEN.ico", IcoBytes()}});
    const auto r = Import(zip);
    ASSERT_TRUE(r.ok) << WideToUtf8(r.error);
    EXPECT_TRUE(!fs::exists(r.setDir / L"dark"));
    EXPECT_TRUE(fs::is_regular_file(r.setDir / L"light" / L"ID_FILE_OPEN.ico"));
}

TEST_F(ImporterFixture, MenuOnlyIcon_IsImportedWhenOptional)
{
    const auto zip = work.path / L"a.zip";
    auto entries = FullSet();
    entries.push_back({L"ID_FILE_NEWVIEW.ico", IcoBytes()});
    WriteArchive(zip, false, entries);
    const auto r = ImportArchive(zip, roots, L"Imported", Expected(), cancel, {L"ID_FILE_NEWVIEW"});
    ASSERT_TRUE(r.ok) << WideToUtf8(r.error);
    EXPECT_TRUE(r.imported == 16u);
    EXPECT_TRUE(r.importedOptional == 1u);
    EXPECT_TRUE(r.missing.empty());
    EXPECT_TRUE(fs::is_regular_file(r.setDir / L"ID_FILE_NEWVIEW.ico"));
}

TEST_F(ImporterFixture, MenuOnlyIcon_IsIgnoredWhenNotListed)
{
    const auto zip = work.path / L"a.zip";
    WriteArchive(zip, false, {{L"ID_FILE_OPEN.ico", IcoBytes()}, {L"ID_FILE_NEWVIEW.ico", IcoBytes()}});
    const auto r = Import(zip);
    ASSERT_TRUE(r.ok) << WideToUtf8(r.error);
    EXPECT_TRUE(r.imported == 1u);
    EXPECT_TRUE(!fs::exists(r.setDir / L"ID_FILE_NEWVIEW.ico"));
}

TEST_F(ImporterFixture, MissingOptionalIcons_AreNeverReported)
{
    const auto zip = work.path / L"a.zip";
    WriteArchive(zip, false, {{L"ID_FILE_OPEN.ico", IcoBytes()}});
    const auto r = ImportArchive(zip, roots, L"Imported", Expected(), cancel, {L"ID_FILE_NEWVIEW", L"ID_APP_EXIT"});
    ASSERT_TRUE(r.ok) << WideToUtf8(r.error);
    EXPECT_TRUE(r.imported == 1u);
    EXPECT_TRUE(r.importedOptional == 0u);
    EXPECT_TRUE(r.missing.size() == 14u); // the 15 toolbar names only
}

TEST_F(ImporterFixture, ApplicationIcon_IsImportedAsOptionalAndItsAbsenceKeepsTheSetValid)
{
    const auto withIcon = work.path / L"with.zip";
    auto entries = FullSet();
    entries.push_back({std::wstring(kApplicationIconName) + L".ico", IcoBytes()});
    WriteArchive(withIcon, false, entries);
    const auto r = ImportArchive(withIcon, roots, L"WithAppIcon", Expected(), cancel, {kApplicationIconName});
    ASSERT_TRUE(r.ok) << WideToUtf8(r.error);
    EXPECT_TRUE(r.importedOptional == 1u);
    EXPECT_TRUE(r.missing.empty());
    EXPECT_TRUE(fs::is_regular_file(r.setDir / (std::wstring(kApplicationIconName) + L".ico")));

    const auto without = work.path / L"without.zip";
    WriteArchive(without, false, FullSet());
    const auto r2 = ImportArchive(without, roots, L"NoAppIcon", Expected(), cancel, {kApplicationIconName});
    ASSERT_TRUE(r2.ok) << WideToUtf8(r2.error);
    EXPECT_TRUE(r2.importedOptional == 0u);
    EXPECT_TRUE(r2.missing.empty());
}
} // namespace IconSetImporterTest

namespace IconNamesTest {

std::set<std::wstring> AllNames()
{
    std::set<std::wstring> names;
    for (const auto& c : GetIconCommands())
        names.insert(c.name);
    for (const auto& c : GetMenuIconCommands())
        names.insert(c.name);
    return names;
}

TEST(IconNamesTest, ToolbarListHasFifteenCommands)
{
    EXPECT_TRUE(GetIconCommands().size() == 15u);
}

TEST(IconNamesTest, NoDuplicateIdsOrNames_AndEveryNameStartsWithID)
{
    std::set<UINT> ids;
    std::set<std::wstring> names;
    std::size_t total = 0;
    for (const auto* list : {&GetIconCommands(), &GetMenuIconCommands()})
    {
        for (const auto& c : *list)
        {
            ++total;
            ids.insert(c.id);
            names.insert(c.name);
            EXPECT_TRUE(std::wstring(c.name).rfind(L"ID_", 0) == 0) << IconSetImporterTest::WideToUtf8(c.name);
        }
    }
    EXPECT_TRUE(ids.size() == total);
    EXPECT_TRUE(names.size() == total);
}

TEST(IconNamesTest, IconNameForCommand_FindsToolbarAndMenuOnlyNames)
{
    EXPECT_TRUE(std::wstring(IconNameForCommand(ID_FILE_OPEN)) == L"ID_FILE_OPEN");
    EXPECT_TRUE(std::wstring(IconNameForCommand(ID_APP_EXIT)) == L"ID_APP_EXIT");
    EXPECT_TRUE(std::wstring(IconNameForCommand(ID_VIEW_COLUMN_PID)) == L"ID_VIEW_COLUMN_PID");
    EXPECT_TRUE(IconNameForCommand(ID_OPTIONS_THEME_DARK) == nullptr);
    EXPECT_TRUE(IconNameForCommand(ID_ICONSET_DEFAULT) == nullptr);
}

TEST(IconNamesTest, MenuOnlyListHoldsNoToolbarCommand)
{
    for (const auto& m : GetMenuIconCommands())
        for (const auto& t : GetIconCommands())
            EXPECT_TRUE(m.id != t.id) << IconSetImporterTest::WideToUtf8(m.name);
}

// Drift guard: a command added to a menu of the resource file must get an icon name (or be excluded here on purpose), and a
// name of the menu-only list must still be a command of a menu.
TEST(IconNamesTest, EveryMenuCommandOfTheResourceFileHasAnIconName)
{
    const std::set<std::string> excluded = {"ID_OPTIONS_THEME_AUTO", "ID_OPTIONS_THEME_DARK", "ID_OPTIONS_THEME_LIGHT", "ID_ICONSET_DEFAULT"};
    std::set<std::string> known;
    for (const auto& n : AllNames())
        known.insert(IconSetImporterTest::WideToUtf8(n));

    std::ifstream rc(DEBUGVIEWPP_RC);
    ASSERT_TRUE(rc.is_open());
    const std::regex menuItem(R"(^\s*MENUITEM\s+".*"\s*,\s*(ID_\w+))");
    std::set<std::string> inMenus;
    std::string line;
    while (std::getline(rc, line))
    {
        std::smatch m;
        if (std::regex_search(line, m, menuItem))
            inMenus.insert(m[1]);
    }
    EXPECT_TRUE(inMenus.size() > 50u) << "the MENUITEM lines were not parsed";
    for (const auto& id : inMenus)
        EXPECT_TRUE(excluded.count(id) != 0 || known.count(id) != 0) << id << " has no icon name";
    for (const auto& c : GetMenuIconCommands())
    {
        const std::wstring w(c.name);
        EXPECT_TRUE(inMenus.count(IconSetImporterTest::WideToUtf8(w)) != 0) << "stale menu icon name " << IconSetImporterTest::WideToUtf8(w);
    }
}

} // namespace IconNamesTest
} // namespace debugviewpp
} // namespace fusion

namespace fusion {
namespace debugviewpp {
namespace MaskedIconTest {

// 4x4 24-bit image: magenta (the mask colour) everywhere except the opaque pixel (1,1) which is pure black
static HIMAGELIST MakeMaskedList()
{
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = 4;
    info.bmiHeader.biHeight = -4;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    auto* pixels = static_cast<uint32_t*>(bits);
    for (int i = 0; i < 16; ++i)
        pixels[i] = 0x00FF00FF;
    pixels[1 * 4 + 1] = 0x00000000;
    HIMAGELIST himl = ImageList_Create(4, 4, ILC_COLOR24 | ILC_MASK, 1, 0);
    ImageList_AddMasked(himl, bitmap, RGB(255, 0, 255));
    DeleteObject(bitmap);
    return himl;
}

static std::vector<uint32_t> IconPixels(HICON icon, int size)
{
    ICONINFO ii = {};
    GetIconInfo(icon, &ii);
    std::vector<uint32_t> pixels(static_cast<size_t>(size) * size);
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = size;
    info.bmiHeader.biHeight = -size;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    HDC dc = GetDC(nullptr);
    GetDIBits(dc, ii.hbmColor, 0, size, pixels.data(), &info, DIB_RGB_COLORS);
    ReleaseDC(nullptr, dc);
    DeleteObject(ii.hbmColor);
    DeleteObject(ii.hbmMask);
    return pixels;
}

TEST(MaskedIconTest, MaskedPixelsBecomeTransparentAndOthersOpaque)
{
    HIMAGELIST himl = MakeMaskedList();
    HICON icon = Win32::MaskedImageToArgbIcon(himl, 0, 4);
    ASSERT_NE(nullptr, icon);
    const auto pixels = IconPixels(icon, 4);
    EXPECT_EQ(0u, pixels[0] >> 24);                // masked: alpha 0
    EXPECT_EQ(0u, pixels[3 * 4 + 3] >> 24);
    EXPECT_EQ(0xFF000000u, pixels[1 * 4 + 1]);     // opaque black stays opaque black
    DestroyIcon(icon);
    ImageList_Destroy(himl);
}

TEST(MaskedIconTest, ScalingKeepsTransparencyAndOpacity)
{
    HIMAGELIST himl = MakeMaskedList();
    HICON icon = Win32::MaskedImageToArgbIcon(himl, 0, 16);
    ASSERT_NE(nullptr, icon);
    const auto pixels = IconPixels(icon, 16);
    EXPECT_EQ(0u, pixels[0] >> 24);                // far from the opaque pixel: still transparent, not magenta/black
    EXPECT_EQ(0u, pixels[15 * 16 + 15] >> 24);
    EXPECT_GT(pixels[6 * 16 + 6] >> 24, 128u);     // inside the stretched opaque pixel (bilinear edge, not fully 255)
    EXPECT_EQ(0u, pixels[6 * 16 + 6] & 0x00FFFFFF);
    DestroyIcon(icon);
    ImageList_Destroy(himl);
}

static std::vector<uint32_t> BitmapPixels(HBITMAP bitmap, int size)
{
    std::vector<uint32_t> pixels(static_cast<size_t>(size) * size);
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = size;
    info.bmiHeader.biHeight = -size;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    HDC dc = GetDC(nullptr);
    GetDIBits(dc, bitmap, 0, size, pixels.data(), &info, DIB_RGB_COLORS);
    ReleaseDC(nullptr, dc);
    return pixels;
}

// 4x4 icon whose only coloured pixel is (1,1): red, with the given alpha. The AND mask makes only that pixel opaque.
static HICON MakeIcon(uint32_t pixel11)
{
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = 4;
    info.bmiHeader.biHeight = -4;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP color = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    auto* pixels = static_cast<uint32_t*>(bits);
    std::fill(pixels, pixels + 16, 0u);
    pixels[1 * 4 + 1] = pixel11;
    const BYTE maskBits[] = {0xF0, 0, 0xB0, 0, 0xF0, 0, 0xF0, 0}; // 1 = transparent, 4 bits per row padded to 16
    HBITMAP mask = CreateBitmap(4, 4, 1, 1, maskBits);
    ICONINFO ii = {};
    ii.fIcon = TRUE;
    ii.hbmColor = color;
    ii.hbmMask = mask;
    HICON icon = CreateIconIndirect(&ii);
    DeleteObject(color);
    DeleteObject(mask);
    return icon;
}

TEST(MaskedIconTest, IconWithAlphaKeepsItsAlpha)
{
    HICON icon = MakeIcon(0x80FF0000);
    ASSERT_NE(nullptr, icon);
    HBITMAP bitmap = Win32::IconToArgbBitmap(icon, 4);
    ASSERT_NE(nullptr, bitmap);
    const auto pixels = BitmapPixels(bitmap, 4);
    EXPECT_EQ(0x80u, pixels[1 * 4 + 1] >> 24);
    EXPECT_EQ(0u, pixels[0] >> 24);
    DeleteObject(bitmap);
    DestroyIcon(icon);
}

TEST(MaskedIconTest, IconWithoutAlphaGetsItsAlphaFromTheMask)
{
    HICON icon = MakeIcon(0x00FF0000);
    ASSERT_NE(nullptr, icon);
    HBITMAP bitmap = Win32::IconToArgbBitmap(icon, 4);
    ASSERT_NE(nullptr, bitmap);
    const auto pixels = BitmapPixels(bitmap, 4);
    EXPECT_EQ(0xFFFF0000u, pixels[1 * 4 + 1]); // opaque where the mask says so, colour kept
    EXPECT_EQ(0u, pixels[0] >> 24);            // transparent elsewhere
    EXPECT_EQ(0u, pixels[3 * 4 + 3] >> 24);
    DeleteObject(bitmap);
    DestroyIcon(icon);
}

} // namespace MaskedIconTest
} // namespace debugviewpp
} // namespace fusion