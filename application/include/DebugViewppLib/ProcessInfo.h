// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#pragma once

#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>

#include "windows.h"

namespace fusion {
namespace debugviewpp {

struct InternalProcessProperties
{
    InternalProcessProperties();
    InternalProcessProperties(DWORD pid, const std::wstring& name, COLORREF color);

    DWORD pid; // system processId
    std::wstring name;
    COLORREF color;
};

struct ProcessProperties
{
    explicit ProcessProperties(const InternalProcessProperties& iprops);

    DWORD uid; // unique id
    DWORD pid; // system processId
    std::wstring name;
    COLORREF color;
};

enum class TerminateResult
{
    Terminated,
    NotRunning,   // no process with this pid anymore
    NameMismatch, // the pid now belongs to another executable (pid reuse): nothing was done
    Refused,      // pid 0, the System process or DebugView++ itself
    Failed        // OpenProcess or TerminateProcess failed, see the error code
};

class ProcessInfo
{
public:
    ProcessInfo();
    void Clear();
    static size_t GetPrivateBytes();
    static std::wstring GetProcessName(HANDLE handle);
    static std::wstring GetStartTime(HANDLE handle);
    static std::wstring GetProcessNameByPid(DWORD processId);
    // Forcibly ends the process (TerminateProcess, exit code 1). The pid is only trusted when the image name still equals
    // expectedName, because the pid of a process that ended may have been given to another one. pError receives the
    // Win32 error code when the result is Failed.
    static TerminateResult Terminate(DWORD processId, const std::wstring& expectedName, DWORD* pError = nullptr);
    // returns an empty string when the commandline is not available (needs Windows 8.1 or later, and a process that is still running)
    static std::wstring GetProcessCommandLine(HANDLE handle);

    DWORD GetUid(DWORD processId, const std::wstring& processName);
    ProcessProperties GetProcessProperties(DWORD processId, const std::wstring& processName);
    ProcessProperties GetProcessProperties(DWORD uid) const;

private:
    struct KeyHash
    {
        size_t operator()(const std::pair<DWORD, std::wstring>& key) const
        {
            return std::hash<std::wstring>()(key.second) * 31 + key.first;
        }
    };

    std::unordered_map<DWORD, InternalProcessProperties> m_processProperties;
    // (pid, name) -> uid, written only together with m_processProperties (GetUid, Clear); entries are never renamed
    std::unordered_map<std::pair<DWORD, std::wstring>, DWORD, KeyHash> m_uidByPidAndName;
    DWORD m_unqiueId;
};

// The commandline of a process can only be read while the process is running, but it is most useful when the process
// has terminated: it is stored when the first message of a process is received and taken when the process terminates.
// Thread safe, the messages are received on another thread than where the termination is handled.
class ProcessCommandLines
{
public:
    bool Has(DWORD pid) const;
    void Set(DWORD pid, const std::wstring& commandLine);
    std::wstring Take(DWORD pid); // removes the entry, returns an empty string if there is none

private:
    mutable std::mutex m_mutex;
    std::unordered_map<DWORD, std::wstring> m_commandLines;
};

} // namespace debugviewpp
} // namespace fusion
