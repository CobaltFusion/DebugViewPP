// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#pragma once

#include <fstream>
#include <memory>
#include <cstdio>
#include "FileIO.h"
#include "Win32/Win32Lib.h"
#include "DebugviewppLib/LogSource.h"
#include "CobaltFusion/Signal.h"

namespace fusion {
namespace debugviewpp {

class ILineBuffer;

class FileReader : public LogSource
{
public:
    FileReader(Timer& timer, ILineBuffer& linebuffer, FileType::type filetype, const std::wstring& filename, bool keeptailing, bool binaryMode = false);
    ~FileReader() override;

    void Initialize() override;
    using UpdateSignal = fusion::Signal<void()>;
    fusion::Connection SubscribeToUpdate(UpdateSignal::slot_type slot);

    void Abort() override;
    HANDLE GetHandle() const override;
    void Notify() override;
    void PreProcess(Line& line) const override;
    virtual bool GetAutoNewLine() const override;

protected:
    // must be called by the most derived class at the end of its constructor
    void StartThread();
    virtual void AddLine(const std::string& line);
    // reads what is available, adds complete lines with SafeAddLine and keeps an incomplete last line in m_line; BinaryFileReader overrides it to decode UTF-16
    virtual void ReadLines();
    void SafeAddLine(const std::string& line);
    std::unique_ptr<FILE, int (*)(FILE*)> m_file; // owns the CRT stream under m_ifstream, declared first so it outlives it
    std::ifstream m_ifstream;
    std::string m_line;
    UpdateSignal m_update;
    std::string m_filename;
    std::string m_name;
    FileType::type m_fileType;

private:
    void ReadUntilEof();
    void PollThread();

    Win32::ChangeNotificationHandle m_handle;
    std::string m_filenameOnly;
    bool m_initialized;
    bool m_keeptailing;
    std::thread m_thread;
};

} // namespace debugviewpp
} // namespace fusion
