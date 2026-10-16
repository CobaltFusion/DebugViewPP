// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#define BOOST_TEST_MODULE DebugView++ Lib Unit Test

#include <boost/test/unit_test_gui.hpp>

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
#include "DebugViewppLib/TestSource.h"
#include "DebugViewppLib/VectorLineBuffer.h"
#include "DebugViewppLib/LogFile.h"
#include "DebugViewppLib/FileIO.h"
#include "DebugViewppLib/Conversions.h"
#include "CobaltFusion/scope_guard.h"
#include "DebugViewppLib/ThemePalette.h"
#include "ThemeState.h"
#include "DebugViewppLib/ToolbarIconSet.h"
#include "DebugViewppLib/IconSetImporter.h"
#include <archive.h>
#include <archive_entry.h>
#include <atomic>
#include <chrono>

namespace fusion {
namespace debugviewpp {

BOOST_AUTO_TEST_SUITE(DebugViewPlusPlusTest)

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

BOOST_AUTO_TEST_CASE(TimeZone)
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

    BOOST_TEST_MESSAGE("UTC");
    {
        ScopedTimezoneBias(0);
        auto result = LoadLogFile(SaveLogFile(logFile));
        BOOST_TEST(AreEqual(result, logFile));
    }
    BOOST_TEST_MESSAGE("(UTC-8) Fremond");
    {
        ScopedTimezoneBias(-480);
        auto result = LoadLogFile(SaveLogFile(logFile));
        BOOST_TEST(AreEqual(result, logFile));
    }
    BOOST_TEST_MESSAGE("(UTC+8:30) Pyongyang Standard Time");
    {
        ScopedTimezoneBias(+510);
        auto result = LoadLogFile(SaveLogFile(logFile));
        BOOST_TEST(AreEqual(result, logFile));
    }
    BOOST_TEST_MESSAGE("test boundry case (UTC-12) Baker- / Howland Island (uninhabited islands belonging to the United States)");
    {
        ScopedTimezoneBias(-720);
        auto result = LoadLogFile(SaveLogFile(logFile));
        BOOST_TEST(AreEqual(result, logFile));
    }
    BOOST_TEST_MESSAGE("test boundry case (UTC+14) Kiritimati (Christmas Island, also uninhabited, part of the Kiribati Line Islands)");
    {
        ScopedTimezoneBias(+720);
        auto result = LoadLogFile(SaveLogFile(logFile));
        BOOST_TEST(AreEqual(result, logFile));
    }

    // test crossing timezones
    BOOST_TEST_MESSAGE("test sending a logfile into the past (UTC -> UTC-8)");
    {
        auto filename = SaveLogFile(logFile);
        ScopedTimezoneBias(-480);
        auto result = LoadLogFile(filename);
        BOOST_TEST(AreEqual(result, logFile));
    }

    // test crossing timezones
    BOOST_TEST_MESSAGE("test sending a logfile into the future (UTC-8 -> UTC)");
    {
        std::string filename;
        {
            ScopedTimezoneBias(-480);
            filename = SaveLogFile(logFile);
        }
        auto result = LoadLogFile(filename);
        BOOST_TEST(AreEqual(result, logFile));
    }
}

BOOST_AUTO_TEST_CASE(HandleTest)
{
    static const HANDLE nullHandle = nullptr;

    HANDLE rawHandle = ::OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, GetCurrentProcessId());
    Win32::Handle handle(rawHandle);
    {
        BOOST_TEST(handle.get() == rawHandle);
        Win32::Handle handle1(std::move(handle));
        BOOST_TEST(handle.get() == nullHandle);
        BOOST_TEST(handle1.get() == rawHandle);
        {
            Win32::Handle handle2(std::move(handle1));
            handle2.release();
            BOOST_TEST(handle2.get() == nullHandle);
        }
        BOOST_TEST(handle1.get() == nullHandle);
    }

    {
        Win32::Handle handle1;
        {
            HANDLE zero = nullptr;
            Win32::Handle zeroHandle(zero);
            BOOST_TEST(zeroHandle.get() == nullHandle);
            handle1 = std::move(zeroHandle);
            BOOST_TEST(zeroHandle.get() == nullHandle);
            BOOST_TEST(handle1.get() == nullHandle);
        }
        // this scope ensures having a Handle leave scope that had its guts ripped out by std::move
        // will not cause nullpointers or exeptions
    }
}

BOOST_AUTO_TEST_CASE(LineBufferTest1)
{
    TestLineBuffer buffer(64);
    FILETIME ft;
    ft.dwLowDateTime = 42;
    ft.dwHighDateTime = 43;
    buffer.Add(42.0, ft, nullptr, "test", nullptr);

    auto lines = buffer.GetLines();
    auto& line = lines[0];
    BOOST_TEST(line.time == 42.0);
    BOOST_TEST(line.systemTime.dwLowDateTime == DWORD(42));
    BOOST_TEST(line.systemTime.dwHighDateTime == DWORD(43));
    BOOST_TEST(buffer.Empty());
}

BOOST_AUTO_TEST_CASE(LineBufferTest2) // test overflows boosttestui with log-output locking its GUI up temporarily
{
    TestLineBuffer buffer(600);
    Timer timer;
    std::cout << "LineBufferTest2 running..." << std::endl;
    for (int j = 0; j < 100; ++j)
    {
        // BOOST_TEST_MESSAGE("j: " << j << "\n");

        for (int i = 0; i < 17; ++i)
        {
            // BOOST_TEST_MESSAGE("i: " << i << "\n");
            FILETIME ft;
            ft.dwLowDateTime = 43;
            ft.dwHighDateTime = 44;
            buffer.Add(42.0, ft, nullptr, "test", nullptr);
        }

        auto lines = buffer.GetLines();
        BOOST_TEST(lines.size() == 17);
        for (auto& line : lines)
        {
            BOOST_TEST(line.time == 42.0);
            BOOST_TEST(line.systemTime.dwLowDateTime == DWORD(43));
            BOOST_TEST(line.systemTime.dwHighDateTime == DWORD(44));
        }
    }
}

BOOST_AUTO_TEST_CASE(IndexedStorageRandomAccess)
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
    BOOST_TEST(!failed);
}

BOOST_AUTO_TEST_CASE(IndexedStorageCompression)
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
    BOOST_TEST_MESSAGE("VectorStorage requires: " << usedByVector / 1024 << " kB");

    for (size_t i = 0; i < testSize; ++i)
        s.Add(GetTestString(i));

    size_t m2 = ProcessInfo::GetPrivateBytes();
    size_t usedBySnappy = m2 - m1;

    BOOST_TEST_MESSAGE("SnappyStorage requires: " << usedBySnappy / 1024 << " kB (" << (100 * usedBySnappy) / usedByVector << "%)");
    BOOST_TEST(size_t(0.50 * usedByVector) > usedBySnappy);
}

// execute as:
// "DebugView++Test.exe" --log_level=test_suite --run_test=*/LogSourcesReceiveMessages
BOOST_AUTO_TEST_CASE(LogSourcesReceiveMessages)
{
    ActiveExecutorClient executor;
    LogSources logsources(executor, false);
    LogSource* logsource;
    executor.Call([&] { logsource = logsources.AddTestSource(); });

    Timer timer;
    logsource->Add(timer.Get(), Win32::GetSystemTimeAsFileTime(), 0, "processname", "message 1");
    logsource->Add(timer.Get(), Win32::GetSystemTimeAsFileTime(), 0, "processname", "message 2");
    logsource->Add(timer.Get(), Win32::GetSystemTimeAsFileTime(), 0, "processname", "message 3");
    BOOST_TEST_MESSAGE("3 lines added.");

    Lines lines;
    executor.Call([&] { lines = logsources.GetLines(); });
    BOOST_TEST_MESSAGE("received: " << lines.size() << " lines.");

    BOOST_TEST(lines.size() == 3);

    for (auto& line : lines)
    {
        BOOST_TEST_MESSAGE("line: " << line.message);
    }

    const int testsize = 1000;
    BOOST_TEST_MESSAGE("Write " << testsize << " lines...");
    for (int i = 0; i < testsize; ++i)
    {
        logsource->Add(timer.Get(), Win32::GetSystemTimeAsFileTime(), 0, "processname", "TESTSTRING 1234\n");
    }

    Lines morelines;
    executor.Call([&] { morelines = logsources.GetLines(); });

    BOOST_TEST_MESSAGE("received: " << morelines.size() << " lines.");
    BOOST_TEST(morelines.size() == testsize);
}

BOOST_AUTO_TEST_CASE(LogSourcesCharacterPreservation)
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
    BOOST_TEST(lines.size() == 2);
    BOOST_TEST(lines[0].message == "TrailingSpace "); // space preserved
    BOOST_TEST(lines[1].message == "TrailingTab\t");  // tab preserved
}

BOOST_AUTO_TEST_CASE(LogSourcesTabHandling)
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
    BOOST_TEST(lines.size() == 2);
    BOOST_TEST(lines[0].message == "\tTabPrefix");         // space preserved
    BOOST_TEST(lines[1].message == "\t\tTwoTabsPrefixed"); // space preserved
}

BOOST_AUTO_TEST_CASE(LogSourcesNewLineHandling)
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
    BOOST_TEST(lines.size() == 3);
    BOOST_TEST(lines[0].message == "NewLinePostfix");
    BOOST_TEST(lines[1].message == "NewLineCarriageReturnPostfix");
    BOOST_TEST(lines[2].message == "CarriageReturnNewLinePostfix");
}

std::wstring GetExecutePath()
{
    auto path = absolute(std::filesystem::path(Win32::GetCommandLineArguments()[0]));
    return path.remove_filename().c_str();
}

BOOST_AUTO_TEST_CASE(LogSourceLoopback)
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

    BOOST_TEST(lines.size() == 2);
}

BOOST_AUTO_TEST_CASE(LogSourceDBWinReader)
{
    using namespace std::chrono_literals;

    std::string dbgMsgSrc = stringbuilder() << GetExecutePath() << "\\DbgMsgSrc.exe";
    BOOST_TEST(FileExists(dbgMsgSrc.c_str()));
    std::string cmd = stringbuilder() << dbgMsgSrc << " -n";
    auto executor = std::make_unique<ActiveExecutorClient>();
    Lines lines;
    {
        LogSources logsources(*executor, true);
        executor->Call([&] { logsources.SetAutoNewLine(true); });
        executor->Call([&] { logsources.AddDBWinReader(false); });
        system(cmd.c_str());
        executor->Call([&] { logsources.Abort(); });
        executor->Call([&] { lines = logsources.GetLines(); });
    }
    executor.reset();

    BOOST_TEST(lines.size() == 1);
}

BOOST_AUTO_TEST_CASE(LogSourceDBWinReader150KLines)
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


    for (int i = 0; i < amountOfTestLines; ++i)
    {
        std::string message = stringbuilder() << i;
        if (lines[i].message != message)
        {
            std::print("'{}' is not '{}'\n", lines[i].message, message);
        }
        BOOST_TEST(lines[i].message == message);
    }
    BOOST_TEST(lines.size() == amountOfTestLines);
}

BOOST_AUTO_TEST_CASE(LogSourceDBWinReader150KLongerLines)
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


    for (int i = 0; i < amountOfTestLines; ++i)
    {
        std::string message = stringbuilder() << i << test_string << test_string;
        if (lines[i].message != message)
        {
            std::print("'{}' is not '{}'\n", lines[i].message, message);
        }
        BOOST_TEST(lines[i].message == message);
    }
    BOOST_TEST(lines.size() == amountOfTestLines);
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

BOOST_AUTO_TEST_CASE(LogSourceAnyFileReader)
{
    using namespace std::chrono_literals;
    auto executor = std::make_unique<ActiveExecutorClient>();
    LogSources logsources(*executor, true);
    auto filename = CreateTestFile();
    executor->Call([&] { logsources.SetAutoNewLine(true); });
    executor->Call([&] { logsources.AddAnyFileReader(WStr(filename), true); });
    std::this_thread::sleep_for(200ms);

    Lines lines;
    executor->Call([&] { lines = logsources.GetLines(); });
    BOOST_TEST(lines.size() == 5);
}

BOOST_AUTO_TEST_CASE(LogSourceAnyFileReaderResychronizeShrinkingFile)
{
    using namespace std::chrono_literals;
    auto executor = std::make_unique<ActiveExecutorClient>();
    LogSources logsources(*executor, true);
    auto filename = CreateTestFile();
    executor->Call([&] { logsources.SetAutoNewLine(true); });
    executor->Call([&] { logsources.AddAnyFileReader(WStr(filename), true); });
    std::this_thread::sleep_for(200ms);

    Lines lines;
    executor->Call([&] { lines = logsources.GetLines(); });
    BOOST_TEST(lines.size() == 5);

    RemoveLinesFromFile(GetTestFileName(), 2);
    AppendToTestFile();
    AppendToTestFile();
    AppendToTestFile();

    std::this_thread::sleep_for(200ms);
    executor->Call([&] { lines = logsources.GetLines(); });
    BOOST_TEST(lines.size() == 4);
}

std::string GetTestFileAsString()
{
    std::ifstream file(GetTestFileName());
    std::stringstream ss;
    ss << file.rdbuf();
    return ss.str();
}

BOOST_AUTO_TEST_CASE(LogSourceAnyFileReaderRewriteByteByByte, *boost::unit_test::disabled())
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
        BOOST_TEST(lines.size() == 5);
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
        BOOST_TEST(line.message.find("xception") == std::string::npos);
        // std::cout << line.message << std::endl;
    }
    BOOST_TEST(lines.size() == 6);
    BOOST_TEST(lines.at(0).message.back() == '0'); // line ends in '...offset 0'
    BOOST_TEST(lines.at(1).message == "File Identification Header, DebugView++ Format Version 1");
    BOOST_TEST(lines.at(2).message == "test message 1");
    BOOST_TEST(lines.at(3).message == "test message 2");
    BOOST_TEST(lines.at(4).message == "test message 3");
    BOOST_TEST(lines.at(5).message == "message 4 (zero time message)");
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

BOOST_AUTO_TEST_CASE(LogSourceAnyFileReaderEmptyLines)
{
    using namespace std::chrono_literals;
    auto executor = std::make_unique<ActiveExecutorClient>();
    LogSources logsources(*executor, true);
    auto filename = CreateAsciiTestFile();
    executor->Call([&] { logsources.SetAutoNewLine(true); });
    executor->Call([&] { logsources.AddAnyFileReader(WStr(filename), true); });
    std::this_thread::sleep_for(200ms);

    {
        Lines lines;
        executor->Call([&] { lines = logsources.GetLines(); });
        BOOST_TEST(lines.size() == 4);
        BOOST_TEST(lines.at(0).message.find("tailing") != std::string::npos);
        BOOST_TEST(lines.at(1).message.find("first") != std::string::npos);
        BOOST_TEST(lines.at(2).message == "", "The expected newline is gone!");
        BOOST_TEST(lines.at(3).message.find("last") != std::string::npos);
        for (auto& line : lines)
        {
            BOOST_TEST(line.message.find("xception") == std::string::npos);
            std::cout << line.message << std::endl;
        }
    }
}

BOOST_AUTO_TEST_CASE(LogSourceLoopbackOrdering)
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
    std::this_thread::sleep_for(200ms);
    Lines lines;
    executor->Call([&] { lines = logsources.GetLines(); });

    BOOST_TEST(lines.at(0).message == "Loopback message 1");
    BOOST_TEST(lines.at(1).message == "Loopback message 2");
    BOOST_TEST(lines.at(2).message == "Loopback message 3");
    BOOST_TEST(lines.at(3).message.find("tailing") != std::string::npos);
    BOOST_TEST(lines.at(4).message.find("first") != std::string::npos);
    BOOST_TEST(lines.at(5).message == "", "The expected newline is gone!");
    BOOST_TEST(lines.at(6).message.find("last") != std::string::npos);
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

BOOST_AUTO_TEST_CASE(LoadUTF16LE)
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
    BOOST_TEST(totalLines == (lineCount + 1));
}

#endif

// add test simulating MFC application behaviour (pressing pause/unpause lots of times during significant incomming messages)

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE(DarkThemeTest)

// --- ResolveThemeKind ---
// NOTE: BOOST_CHECK (pas BOOST_TEST) pour les comparaisons d'enum class ci-dessous —
// BOOST_TEST tente de logger les deux operandes via operator<<, absent sur ces enum
// class ; BOOST_CHECK se contente de bool-convertir l'expression, sans exigence d'impression.
BOOST_AUTO_TEST_CASE(Resolve_Auto_Light)
{
    ThemeEnvironment env{false, false};
    BOOST_CHECK(ResolveThemeKind(ThemeOverride::Auto, env) == ThemeKind::Light);
}
BOOST_AUTO_TEST_CASE(Resolve_Auto_Dark)
{
    ThemeEnvironment env{false, true};
    BOOST_CHECK(ResolveThemeKind(ThemeOverride::Auto, env) == ThemeKind::Dark);
}
BOOST_AUTO_TEST_CASE(Resolve_ForceDark_SystemLight)
{
    ThemeEnvironment env{false, false};
    BOOST_CHECK(ResolveThemeKind(ThemeOverride::ForceDark, env) == ThemeKind::Dark);
}
BOOST_AUTO_TEST_CASE(Resolve_ForceLight_SystemDark)
{
    ThemeEnvironment env{false, true};
    BOOST_CHECK(ResolveThemeKind(ThemeOverride::ForceLight, env) == ThemeKind::Light);
}
BOOST_AUTO_TEST_CASE(Resolve_HighContrast_Wins_ForceDark)
{
    ThemeEnvironment env{true, false};
    BOOST_CHECK(ResolveThemeKind(ThemeOverride::ForceDark, env) == ThemeKind::HighContrast);
}
BOOST_AUTO_TEST_CASE(Resolve_HighContrast_Wins_ForceLight)
{
    ThemeEnvironment env{true, true};
    BOOST_CHECK(ResolveThemeKind(ThemeOverride::ForceLight, env) == ThemeKind::HighContrast);
}
BOOST_AUTO_TEST_CASE(Resolve_HighContrast_Wins_Auto)
{
    ThemeEnvironment env{true, false};
    BOOST_CHECK(ResolveThemeKind(ThemeOverride::Auto, env) == ThemeKind::HighContrast);
}

// --- NativeProcessMode ---
BOOST_AUTO_TEST_CASE(NativeMode_ForceDark_AllowDark)
{
    ThemeEnvironment env{false, false};
    BOOST_CHECK(ResolveNativeProcessMode(ThemeOverride::ForceDark, env) == NativeProcessMode::AllowDark);
}
BOOST_AUTO_TEST_CASE(NativeMode_ForceLight_ForceLight)
{
    ThemeEnvironment env{false, true};
    BOOST_CHECK(ResolveNativeProcessMode(ThemeOverride::ForceLight, env) == NativeProcessMode::ForceLight);
}
BOOST_AUTO_TEST_CASE(NativeMode_HighContrast_Default)
{
    ThemeEnvironment env{true, true};
    BOOST_CHECK(ResolveNativeProcessMode(ThemeOverride::ForceDark, env) == NativeProcessMode::Default);
}
BOOST_AUTO_TEST_CASE(NativeMode_Auto_HighContrast_Default)
{
    ThemeEnvironment env{true, false};
    BOOST_CHECK(ResolveNativeProcessMode(ThemeOverride::Auto, env) == NativeProcessMode::Default);
}
BOOST_AUTO_TEST_CASE(NativeMode_ForceLight_HighContrast_Default)
{
    ThemeEnvironment env{true, true};
    BOOST_CHECK(ResolveNativeProcessMode(ThemeOverride::ForceLight, env) == NativeProcessMode::Default);
}

// --- ParseThemeOverride ---
BOOST_AUTO_TEST_CASE(Parse_ValidValues)
{
    BOOST_CHECK(ParseThemeOverride(0) == ThemeOverride::Auto);
    BOOST_CHECK(ParseThemeOverride(1) == ThemeOverride::ForceDark);
    BOOST_CHECK(ParseThemeOverride(2) == ThemeOverride::ForceLight);
}
BOOST_AUTO_TEST_CASE(Parse_InvalidFallsToAuto)
{
    BOOST_CHECK(ParseThemeOverride(3)           == ThemeOverride::Auto);
    BOOST_CHECK(ParseThemeOverride(0xFFFFFFFF)  == ThemeOverride::Auto);
}

// --- ResolveThemeRefresh (logique de décision partagée par ThemeManager::RequestRefresh
// et ThemeManager::ConsumeRefresh — extraite en fonction pure pour être testable ici) ---
BOOST_AUTO_TEST_CASE(RefreshDecision_NoOp_WhenNothingChanges)
{
    ThemeEnvironment env{false, false}; // Auto, système clair
    auto decision = ResolveThemeRefresh(ThemeOverride::Auto, ThemeKind::Light, env, ThemeRefreshReason::UserOverrideChanged);
    BOOST_CHECK(decision.kind == ThemeKind::Light);
    BOOST_TEST(!decision.needsPalette);
}
BOOST_AUTO_TEST_CASE(RefreshDecision_SystemColorsChanged_ForcesPaletteEvenIfKindUnchanged)
{
    ThemeEnvironment env{false, false};
    // Le kind courant correspond déjà au kind résolu : seul le flag SystemColorsChanged
    // doit forcer needsPalette=true (comportement préservé tel quel, pas "corrigé").
    auto decision = ResolveThemeRefresh(ThemeOverride::Auto, ThemeKind::Light, env, ThemeRefreshReason::SystemColorsChanged);
    BOOST_CHECK(decision.kind == ThemeKind::Light);
    BOOST_TEST(decision.needsPalette);
}
BOOST_AUTO_TEST_CASE(RefreshDecision_NativeThemeChanged_ForcesPaletteEvenIfKindUnchanged)
{
    ThemeEnvironment env{false, true}; // Auto, système sombre
    // WM_THEMECHANGED (rechargement du moteur de styles visuels uxtheme) peut survenir
    // sans que AppsUseLightTheme/high-contrast n'ait changé (ex. service de thème qui
    // termine son initialisation après logon, reprise de veille, reconnexion RDP) : le
    // ListView/Header peut alors avoir perdu son thème "DarkMode_Explorer"/SetBkColor
    // côté OS. Comme SystemColorsChanged, ce flag doit à lui seul forcer needsPalette=true.
    auto decision = ResolveThemeRefresh(ThemeOverride::Auto, ThemeKind::Dark, env, ThemeRefreshReason::NativeThemeChanged);
    BOOST_CHECK(decision.kind == ThemeKind::Dark);
    BOOST_TEST(decision.needsPalette);
}
BOOST_AUTO_TEST_CASE(RefreshDecision_HighContrast_TransitionBackToForceDark)
{
    // HC s'active : gagne sur la préférence ForceDark
    ThemeEnvironment hcOn{true, false};
    auto decisionOn = ResolveThemeRefresh(ThemeOverride::ForceDark, ThemeKind::Light, hcOn, ThemeRefreshReason::HighContrastChanged);
    BOOST_CHECK(decisionOn.kind == ThemeKind::HighContrast);

    // HC se désactive : retour à la cible de ForceDark — la préférence elle-même n'a
    // jamais été mutée par cette fonction (passée par valeur à chaque appel).
    ThemeEnvironment hcOff{false, false};
    auto decisionOff = ResolveThemeRefresh(ThemeOverride::ForceDark, decisionOn.kind, hcOff, ThemeRefreshReason::HighContrastChanged);
    BOOST_CHECK(decisionOff.kind == ThemeKind::Dark);
    BOOST_TEST(decisionOff.needsPalette);
}

// --- ContrastRatio ---
BOOST_AUTO_TEST_CASE(Contrast_BlackOnWhite_Is21)
{
    BOOST_TEST(ContrastRatio(RGB(0,0,0), RGB(255,255,255)) >= 20.9);
}
BOOST_AUTO_TEST_CASE(Contrast_SameColor_Is1)
{
    double r = ContrastRatio(RGB(128,128,128), RGB(128,128,128));
    BOOST_TEST(r >= 0.99); BOOST_TEST(r <= 1.01);
}

// --- Dark palette contrasts ≥ 4.5:1 ---
BOOST_AUTO_TEST_CASE(DarkPalette_AllTextPairs)
{
    SystemColors sys{};
    auto p = BuildThemePalette(ThemeKind::Dark, sys);
    constexpr double k = 4.5;
    BOOST_TEST(ContrastRatio(p.text,              p.windowBackground)        >= k);
    BOOST_TEST(ContrastRatio(p.selectionText,     p.selectionBackground)     >= k);
    BOOST_TEST(ContrastRatio(p.findText,          p.findBackground)          >= k);
    BOOST_TEST(ContrastRatio(p.dragSelectionText, p.dragSelectionBackground) >= k);
    BOOST_TEST(ContrastRatio(p.quickFilterText,   p.quickFilterBackground)   >= k);
    BOOST_TEST(ContrastRatio(p.regexErrorText,    p.regexErrorBackground)    >= k);
}
BOOST_AUTO_TEST_CASE(DarkPalette_Separator_3to1)
{
    SystemColors sys{};
    auto p = BuildThemePalette(ThemeKind::Dark, sys);
    BOOST_TEST(ContrastRatio(p.separator, p.windowBackground) >= 3.0);
}

// --- Light palette contrasts ---
BOOST_AUTO_TEST_CASE(LightPalette_HardcodedPairs)
{
    SystemColors sys{};
    auto p = BuildThemePalette(ThemeKind::Light, sys);
    constexpr double k = 4.5;
    BOOST_TEST(ContrastRatio(p.findText,          p.findBackground)          >= k);
    BOOST_TEST(ContrastRatio(p.dragSelectionText, p.dragSelectionBackground) >= k);
    BOOST_TEST(ContrastRatio(p.quickFilterText,   p.quickFilterBackground)   >= k);
    BOOST_TEST(ContrastRatio(p.regexErrorText,    p.regexErrorBackground)    >= k);
}

// --- HighContrast palette uses SystemColors ---
BOOST_AUTO_TEST_CASE(HCPalette_UsesInjectedColors)
{
    SystemColors sys{};
    sys.highlight     = RGB(0, 0, 200);
    sys.highlightText = RGB(255, 255, 0);
    sys.window        = RGB(0, 0, 0);
    auto p = BuildThemePalette(ThemeKind::HighContrast, sys);
    BOOST_TEST(p.windowBackground == sys.window);
    BOOST_TEST(p.findBackground   == sys.highlight);
    BOOST_TEST(p.findText         == sys.highlightText);
    BOOST_TEST(p.regexErrorBackground == sys.highlight);
}

// --- BuildThemePalette determinism ---
BOOST_AUTO_TEST_CASE(BuildThemePalette_IsDeterministic)
{
    SystemColors sys{};
    auto p1 = BuildThemePalette(ThemeKind::Dark, sys);
    auto p2 = BuildThemePalette(ThemeKind::Dark, sys);
    BOOST_TEST(p1.windowBackground == p2.windowBackground);
    BOOST_TEST(p1.text             == p2.text);
}

BOOST_AUTO_TEST_SUITE_END() // DarkThemeTest

BOOST_AUTO_TEST_SUITE(ToolbarIconSetTest)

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

BOOST_AUTO_TEST_CASE(IsValidSetName_AcceptsAndRejects)
{
    using ToolbarIconSet::IsValidSetName;
    BOOST_TEST(IsValidSetName(L"Flat"));
    BOOST_TEST(IsValidSetName(L"My Set (v2)+1_a-b.c"));
    BOOST_TEST(!IsValidSetName(L""));
    BOOST_TEST(!IsValidSetName(L"."));
    BOOST_TEST(!IsValidSetName(L".."));
    BOOST_TEST(!IsValidSetName(L".import-123"));
    BOOST_TEST(!IsValidSetName(L"abc."));
    BOOST_TEST(!IsValidSetName(L"abc "));
    BOOST_TEST(!IsValidSetName(L"a/b"));
    BOOST_TEST(!IsValidSetName(L"a\\b"));
    BOOST_TEST(!IsValidSetName(L"C:x"));
    BOOST_TEST(!IsValidSetName(L"a&b"));
    BOOST_TEST(!IsValidSetName(L"Ic\u00F4nes"));
    BOOST_TEST(!IsValidSetName(L"NUL"));
    BOOST_TEST(!IsValidSetName(L"nul"));
    BOOST_TEST(!IsValidSetName(L"CON.txt"));
    BOOST_TEST(!IsValidSetName(L"com1"));
    BOOST_TEST(!IsValidSetName(L"LPT9.x"));
    BOOST_TEST(IsValidSetName(L"COM0"));
    BOOST_TEST(IsValidSetName(L"console"));
    BOOST_TEST(!IsValidSetName(L"COM\u00B9"));
    BOOST_TEST(IsValidSetName(std::wstring(64, L'a')));
    BOOST_TEST(!IsValidSetName(std::wstring(65, L'a')));
}

BOOST_AUTO_TEST_CASE(ListSets_FiltersSortsAndDedups)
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
    BOOST_TEST((sets == expected));
}

BOOST_AUTO_TEST_CASE(ListSets_MissingRootIsIgnored)
{
    TempDir a;
    a.Dir(L"one");
    auto sets = ToolbarIconSet::ListSets({a.path / L"does-not-exist", a.path});
    BOOST_TEST(sets.size() == 1u);
    BOOST_TEST(ToolbarIconSet::ListSets({}).empty());
}

BOOST_AUTO_TEST_CASE(ListSets_CapsAt64)
{
    TempDir a;
    for (int i = 0; i < 70; ++i)
        a.Dir(L"set" + std::to_wstring(1000 + i));
    BOOST_TEST(ToolbarIconSet::ListSets({a.path}).size() == ToolbarIconSet::kMaxSets);
}

BOOST_AUTO_TEST_CASE(ResolveSetDir_LocalWinsAndFileDoesNotMask)
{
    TempDir local, profile;
    local.Dir(L"Both");
    profile.Dir(L"Both");
    profile.Dir(L"OnlyProfile");
    local.File(L"OnlyProfile"); // a plain file must not hide the profile folder
    auto both = ToolbarIconSet::ResolveSetDir({local.path, profile.path}, L"Both");
    BOOST_REQUIRE(both.has_value());
    BOOST_TEST((*both == local.path / L"Both"));
    auto onlyProfile = ToolbarIconSet::ResolveSetDir({local.path, profile.path}, L"OnlyProfile");
    BOOST_REQUIRE(onlyProfile.has_value());
    BOOST_TEST((*onlyProfile == profile.path / L"OnlyProfile"));
    BOOST_TEST(!ToolbarIconSet::ResolveSetDir({local.path, profile.path}, L"missing").has_value());
}

BOOST_AUTO_TEST_CASE(ResolveSetDir_RejectsInvalidNames)
{
    TempDir a;
    a.Dir(L"ok");
    for (const std::wstring bad : {L"", L"..", L".", L"C:x", L"NUL", L"CON.txt", L"a/b", L"a\\b", L"abc.", L"abc ", L".hidden"})
        BOOST_TEST(!ToolbarIconSet::ResolveSetDir({a.path}, bad).has_value());
    BOOST_TEST(!ToolbarIconSet::ResolveSetDir({a.path}, std::wstring(65, L'a')).has_value());
}

BOOST_AUTO_TEST_CASE(ResolveIcon_FileOnly)
{
    TempDir a;
    auto set = a.Dir(L"s");
    std::ofstream(set / L"ID_FILE_OPEN.ico").put('x');
    fs::create_directories(set / L"ID_FILE_SAVE_LOG.ico"); // a directory, not a file
    BOOST_TEST(ToolbarIconSet::ResolveIcon(set, L"ID_FILE_OPEN").has_value());
    BOOST_TEST(!ToolbarIconSet::ResolveIcon(set, L"ID_FILE_SAVE_LOG").has_value());
    BOOST_TEST(!ToolbarIconSet::ResolveIcon(set, L"ID_VIEW_COPY").has_value());
}

BOOST_AUTO_TEST_CASE(ValidateNewSetName_Results)
{
    using ToolbarIconSet::NameCheck;
    TempDir local, profile;
    local.Dir(L"Taken");
    profile.Dir(L"OnProfile");
    local.File(L"AFile");
    auto roots = ToolbarIconSet::Roots{local.path, profile.path};
    BOOST_TEST((ToolbarIconSet::ValidateNewSetName(L"Fresh", roots) == NameCheck::Ok));
    BOOST_TEST((ToolbarIconSet::ValidateNewSetName(L"NUL", roots) == NameCheck::Invalid));
    BOOST_TEST((ToolbarIconSet::ValidateNewSetName(L"", roots) == NameCheck::Invalid));
    BOOST_TEST((ToolbarIconSet::ValidateNewSetName(L"taken", roots) == NameCheck::AlreadyExists));
    BOOST_TEST((ToolbarIconSet::ValidateNewSetName(L"ONPROFILE", roots) == NameCheck::AlreadyExists));
    BOOST_TEST((ToolbarIconSet::ValidateNewSetName(L"afile", roots) == NameCheck::AlreadyExists)); // a file of that name blocks the folder
}

BOOST_AUTO_TEST_CASE(ValidateNewSetName_PathTooLong)
{
    using ToolbarIconSet::NameCheck;
    TempDir a;
    // A root so long that <root>\<64-char name>\ID_VIEW_PREVIOUS_BOOKMARK.ico exceeds 240 characters while a 1-char name still fits (the path need not exist).
    fs::path longRoot = a.path;
    while (longRoot.native().size() < 180)
        longRoot /= L"deep-folder-name";
    auto roots = ToolbarIconSet::Roots{longRoot};
    BOOST_TEST((ToolbarIconSet::ValidateNewSetName(std::wstring(64, L'a'), roots) == NameCheck::Invalid));
    BOOST_TEST((ToolbarIconSet::ValidateNewSetName(L"a", roots) == NameCheck::Ok));
}

BOOST_AUTO_TEST_SUITE_END() // ToolbarIconSetTest

BOOST_AUTO_TEST_SUITE(IconSetImporterTest)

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
    BOOST_REQUIRE(a != nullptr);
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
        BOOST_REQUIRE(archive_write_set_options(a, "zip:encryption=zipcrypt") == ARCHIVE_OK);
        BOOST_REQUIRE(archive_write_set_passphrase(a, "secret") == ARCHIVE_OK);
    }
    BOOST_REQUIRE(archive_write_open_filename_w(a, path.c_str()) == ARCHIVE_OK);
    for (const auto& e : entries)
    {
        archive_entry* entry = archive_entry_new();
        const auto utf8Name = WideToUtf8(e.name);
        archive_entry_update_pathname_utf8(entry, utf8Name.c_str());
        archive_entry_set_size(entry, static_cast<la_int64_t>(e.data.size()));
        archive_entry_set_filetype(entry, AE_IFREG);
        archive_entry_set_perm(entry, 0644);
        BOOST_REQUIRE(archive_write_header(a, entry) == ARCHIVE_OK);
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

struct ImporterFixture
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

BOOST_FIXTURE_TEST_CASE(Zip_FullSet_IsImportedInLocalRoot, ImporterFixture)
{
    const auto zip = work.path / L"a.zip";
    WriteArchive(zip, false, FullSet());
    const auto r = Import(zip);
    BOOST_REQUIRE_MESSAGE(r.ok, std::string(r.error.begin(), r.error.end()));
    BOOST_TEST(r.imported == 15u);
    BOOST_TEST(r.missing.empty());
    BOOST_TEST((r.rootUsed == roots[0]));
    BOOST_TEST(fs::is_regular_file(local.path / L"res" / L"Imported" / L"ID_FILE_OPEN.ico"));
    BOOST_TEST(NoTempFolders(roots[0]));
}

BOOST_FIXTURE_TEST_CASE(SevenZip_PartialSet_ReportsMissing, ImporterFixture)
{
    const auto z = work.path / L"a.7z";
    WriteArchive(z, true, {{L"ID_FILE_OPEN.ico", IcoBytes()}, {L"id_view_copy.ICO", IcoBytes()}, {L"readme.txt", {1, 2, 3}}});
    const auto r = Import(z);
    BOOST_REQUIRE_MESSAGE(r.ok, std::string(r.error.begin(), r.error.end()));
    BOOST_TEST(r.imported == 2u);
    BOOST_TEST(r.missing.size() == 13u);
    BOOST_TEST(fs::is_regular_file(r.setDir / L"ID_VIEW_COPY.ico")); // canonical name casing
}

BOOST_FIXTURE_TEST_CASE(TrapPaths_OnlyBaseNamesAreUsed, ImporterFixture)
{
    const auto zip = work.path / L"a.zip";
    WriteArchive(zip, false, {{L"../../evil.ico", IcoBytes()}, {L"C:\\x\\ID_FILE_OPEN.ico", IcoBytes()}, {L"sub/dir/ID_VIEW_COPY.ico", IcoBytes()}});
    const auto r = Import(zip);
    BOOST_REQUIRE_MESSAGE(r.ok, std::string(r.error.begin(), r.error.end()));
    BOOST_TEST(r.imported == 2u);
    BOOST_TEST(!fs::exists(local.path / L"evil.ico"));
    BOOST_TEST(!fs::exists(local.path / L"res" / L"evil.ico"));
    BOOST_TEST(!fs::exists(work.path.parent_path() / L"evil.ico"));
}

BOOST_FIXTURE_TEST_CASE(OversizedAndNonIcoEntries_AreIgnored, ImporterFixture)
{
    const auto zip = work.path / L"a.zip";
    std::vector<unsigned char> notIco(40, 9);
    WriteArchive(zip, false, {{L"ID_FILE_OPEN.ico", IcoBytes(2 * 1024 * 1024)}, {L"ID_VIEW_COPY.ico", notIco}, {L"ID_LOG_CLEAR.ico", IcoBytes()}});
    const auto r = Import(zip);
    BOOST_REQUIRE_MESSAGE(r.ok, std::string(r.error.begin(), r.error.end()));
    BOOST_TEST(r.imported == 1u);
    BOOST_TEST(fs::is_regular_file(r.setDir / L"ID_LOG_CLEAR.ico"));
}

BOOST_FIXTURE_TEST_CASE(Duplicates_FirstWins, ImporterFixture)
{
    const auto zip = work.path / L"a.zip";
    WriteArchive(zip, false, {{L"a/ID_FILE_OPEN.ico", IcoBytes(40, 1)}, {L"b/ID_FILE_OPEN.ico", IcoBytes(60, 2)}});
    const auto r = Import(zip);
    BOOST_REQUIRE_MESSAGE(r.ok, std::string(r.error.begin(), r.error.end()));
    BOOST_TEST(fs::file_size(r.setDir / L"ID_FILE_OPEN.ico") == 40u);
}

BOOST_FIXTURE_TEST_CASE(NoRecognizedIcon_IsAnErrorAndCreatesNothing, ImporterFixture)
{
    const auto zip = work.path / L"a.zip";
    WriteArchive(zip, false, {{L"readme.txt", {1, 2, 3}}});
    const auto r = Import(zip);
    BOOST_TEST(!r.ok);
    BOOST_TEST(!fs::exists(roots[0] / L"Imported"));
    BOOST_TEST(!fs::exists(roots[1] / L"Imported"));
}

BOOST_FIXTURE_TEST_CASE(EmptyArchive_And_Garbage_AreErrors, ImporterFixture)
{
    const auto empty = work.path / L"empty.zip";
    WriteArchive(empty, false, {});
    BOOST_TEST(!Import(empty).ok);
    const auto garbage = work.path / L"garbage.zip";
    std::ofstream(garbage, std::ios::binary) << "this is not an archive at all, just text";
    BOOST_TEST(!Import(garbage).ok);
    BOOST_TEST(!Import(work.path / L"does-not-exist.zip").ok);
}

BOOST_FIXTURE_TEST_CASE(EncryptedZip_IsAnError, ImporterFixture)
{
    const auto zip = work.path / L"enc.zip";
    WriteArchive(zip, false, FullSet(), true);
    const auto r = Import(zip);
    BOOST_TEST(!r.ok);
    BOOST_TEST((r.error.find(L"ncrypted") != std::wstring::npos));
    BOOST_TEST(!fs::exists(roots[0] / L"Imported"));
    BOOST_TEST(NoTempFolders(roots[0]));
}

BOOST_FIXTURE_TEST_CASE(ManyEntries_EarlyStopAndLimit, ImporterFixture)
{
    // the complete set first, then lots of junk: success, the scan stops as soon as everything is found
    auto head = FullSet();
    for (int i = 0; i < 1500; ++i)
        head.push_back({L"junk" + std::to_wstring(i) + L".txt", {1}});
    const auto zipHead = work.path / L"head.zip";
    WriteArchive(zipHead, false, head);
    const auto ok = Import(zipHead, L"Head");
    BOOST_REQUIRE_MESSAGE(ok.ok, std::string(ok.error.begin(), ok.error.end()));
    BOOST_TEST(ok.imported == 15u);

    // more than 1000 junk entries before the icons: the icons are never reached, which is not an exception
    std::vector<ArcEntry> tail;
    for (int i = 0; i < 1100; ++i)
        tail.push_back({L"junk" + std::to_wstring(i) + L".txt", {1}});
    for (auto& e : FullSet())
        tail.push_back(std::move(e));
    const auto zipTail = work.path / L"tail.zip";
    WriteArchive(zipTail, false, tail);
    const auto none = Import(zipTail, L"Tail");
    BOOST_TEST(!none.ok);
    BOOST_TEST(!fs::exists(roots[0] / L"Tail"));
}

BOOST_FIXTURE_TEST_CASE(NonAsciiEntryNames_DoNotBreakTheImport, ImporterFixture)
{
    for (bool sevenZip : {false, true})
    {
        auto entries = FullSet();
        entries.insert(entries.begin(), {L"Ic\u00F4ne \u00E9t\u00E9.ico", IcoBytes()});
        entries.insert(entries.begin(), {L"\u65E5\u672C\u8A9E/ID_FILE_OPEN.ico", IcoBytes()});
        const auto arc = work.path / (sevenZip ? L"u.7z" : L"u.zip");
        WriteArchive(arc, sevenZip, entries);
        const auto r = Import(arc, sevenZip ? L"U7" : L"UZ");
        BOOST_REQUIRE_MESSAGE(r.ok, std::string(r.error.begin(), r.error.end()));
        BOOST_TEST(r.imported == 15u);
    }
}

BOOST_FIXTURE_TEST_CASE(LocalRootNotCreatable_FallsBackToProfile, ImporterFixture)
{
    const auto blocker = local.File(L"blocker"); // a file: nothing can be created below it
    roots[0] = blocker / L"res";
    const auto zip = work.path / L"a.zip";
    WriteArchive(zip, false, FullSet());
    const auto r = Import(zip);
    BOOST_REQUIRE_MESSAGE(r.ok, std::string(r.error.begin(), r.error.end()));
    BOOST_TEST((r.rootUsed == profile.path));
    BOOST_TEST(fs::is_directory(profile.path / L"Imported"));
}

BOOST_FIXTURE_TEST_CASE(InvalidOrTakenName_IsRefused, ImporterFixture)
{
    const auto zip = work.path / L"a.zip";
    WriteArchive(zip, false, FullSet());
    BOOST_TEST(!Import(zip, L"NUL").ok);
    BOOST_TEST(!Import(zip, L"..").ok);
    profile.Dir(L"Taken");
    BOOST_TEST(!Import(zip, L"taken").ok);
}

BOOST_FIXTURE_TEST_CASE(Cancel_StopsBeforeWriting, ImporterFixture)
{
    const auto zip = work.path / L"a.zip";
    WriteArchive(zip, false, FullSet());
    cancel = true;
    const auto r = Import(zip);
    BOOST_TEST(!r.ok);
    BOOST_TEST(!fs::exists(roots[0] / L"Imported"));
}

BOOST_FIXTURE_TEST_CASE(StaleTempFolders_AreRemovedByTheNextImport, ImporterFixture)
{
    fs::create_directories(roots[0]);
    const auto stale = roots[0] / L".import-stale";
    const auto fresh = roots[0] / L".import-fresh";
    fs::create_directories(stale);
    fs::create_directories(fresh);
    fs::last_write_time(stale, fs::file_time_type::clock::now() - std::chrono::hours(48));
    const auto zip = work.path / L"a.zip";
    WriteArchive(zip, false, FullSet());
    BOOST_REQUIRE(Import(zip).ok);
    BOOST_TEST(!fs::exists(stale));
    BOOST_TEST(fs::exists(fresh));
}

BOOST_AUTO_TEST_SUITE_END() // IconSetImporterTest

} // namespace debugviewpp
} // namespace fusion
