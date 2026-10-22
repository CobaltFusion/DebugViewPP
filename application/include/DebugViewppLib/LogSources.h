// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#pragma once

#include <atomic>
#include <memory>
#include <mutex>
#include "CobaltFusion/Signal.h"
#include "Win32/Win32Lib.h"
#include "DebugviewppLib/LogSource.h"
#include "DebugviewppLib/VectorLineBuffer.h"
#include "CobaltFusion/ExecutorClient.h"
#include "DebugviewppLib/NewlineFilter.h"
#include "DebugviewppLib/ProcessInfo.h"
#include "DebugviewppLib/ProcessMonitor.h"
#include "CobaltFusion/Throttle.h"

namespace fusion {
namespace debugviewpp {

class DBWinReader;
class KernelReader;
class ProcessReader;
class FileReader;
class AnyFileReader;
class BinaryFileReader;
class PipeReader;
class TestSource;
class Loopback;
class DbgviewReader;
class SocketReader;

using LogSourceHandles = std::vector<HANDLE>;

template <typename T>
void EraseElements(std::vector<std::unique_ptr<T>>& v, const std::vector<T*>& e)
{
    v.erase(
        std::remove_if( // Selectively remove elements in the second vector...
            v.begin(),
            v.end(),
            [&](std::unique_ptr<T> const& p) { // This predicate checks whether the element is contained
                // in the second vector of pointers to be removed...
                return std::find(
                           e.cbegin(),
                           e.cend(),
                           p.get()) != e.cend();
            }),
        v.end());
}

class LogSources
{
public:
    using UpdateSignal = fusion::Signal<bool()>;

    LogSources(IExecutor& executor, bool startListening = true);
    virtual ~LogSources();

    void SetAutoNewLine(bool value);
    bool GetAutoNewLine() const;

    virtual void SetProcessPrefix(bool value);
    virtual bool GetProcessPrefix() const;

    void ResetTimer();
    void Listen();
    void Abort();
    bool IsRemoved(const LogSource* logsource) const;
    Lines GetLines();
    void Remove(LogSource* pLogSource);
    void RemoveSources(std::function<bool(LogSource*)> predicate);
    void CallSources(std::function<void(LogSource*)> predicate);
    void CallSources(std::function<void(const LogSource*)> predicate) const;

    DBWinReader* AddDBWinReader(bool global);
    KernelReader* AddKernelReader();
    ProcessReader* AddProcessReader(const std::wstring& pathName, const std::wstring& args);
    // sends an Enter to the stdin of all processes started by a ProcessReader that are still running, returns the number of processes
    int SendEnterToProcessReaders();
    BinaryFileReader* AddBinaryFileReader(const std::wstring& filename, bool keeptailing);
    AnyFileReader* AddAnyFileReader(const std::wstring& filename, bool keeptailing);
    DbgviewReader* AddDbgviewReader(const std::string& hostname);
    SocketReader* AddUDPReader(int port);
    PipeReader* AddPipeReader(DWORD pid, HANDLE hPipe);
    TestSource* AddTestSource(); // for unittesting
    void AddMessage(const std::string& message);
    void AddMessage(DWORD pid, const std::string& processName, const std::string& message);
    fusion::Connection SubscribeToUpdate(UpdateSignal::slot_type slot);

private:
    void UpdateSources();
    void ListenUntilUpdateEvent();
    void InternalRemove(LogSource*);
    void UpdateSettings(const std::unique_ptr<LogSource>& pSource);
    void Add(std::unique_ptr<LogSource> pSource);
    void OnProcessEnded(DWORD pid, HANDLE handle);
    void AddTerminateMessage(DWORD pid, HANDLE handle) const;

    mutable std::mutex m_sources_mutex;                // protects access to m_sources

    mutable std::mutex m_sourcesSchedule_mutex; // protects access to m_sourcesSchedule* vectors
    std::vector<LogSource*> m_sourcesScheduledToRemove;

    std::atomic<bool> m_autoNewLine = true;
    bool m_processPrefix = false;
    Win32::Handle m_updateEvent;
    std::atomic<bool> m_end = false;
    LineBuffer m_linebuffer;
    PidMap m_pidMap;
    mutable ProcessCommandLines m_commandLines; // written by the DBWinReader(s), taken when a process terminates
    ProcessMonitor m_processMonitor;
    NewlineFilter m_newlineFilter;

    // not part of this class so const members can write to m_loopback
    std::unique_ptr<Loopback> m_loopback;
    Timer m_timer;

    IExecutor& m_executor;
    UpdateSignal m_update;
    Throttle m_throttledUpdate;

    // The sources use m_linebuffer, m_timer and m_loopback (also while they are destroyed, PolledLogSource flushes its pending
    // lines), so they must be declared after those to be destroyed before them.
    std::vector<std::unique_ptr<LogSource>> m_sources; // only the thread that calls Listen() modifies it (with m_sources_mutex held), other threads may only read it with m_sources_mutex held.
    std::vector<std::unique_ptr<LogSource>> m_sourcesScheduleToAdd; // protected by m_sourcesSchedule_mutex

    // make sure this thread is last to initialize
    ActiveExecutorClient m_listenThread;
};

} // namespace debugviewpp
} // namespace fusion
