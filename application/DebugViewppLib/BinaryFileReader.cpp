// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#include <cassert>
#include <algorithm>
#include <string>
#include <vector>
#include "DebugViewppLib/FileIO.h"
#include "DebugViewppLib/BinaryFileReader.h"

namespace fusion {
namespace debugviewpp {

BinaryFileReader::BinaryFileReader(Timer& timer, ILineBuffer& linebuffer, FileType::type filetype, const std::wstring& filename, bool keeptailing) :
    FileReader(timer, linebuffer, filetype, filename, keeptailing, true),
    m_bomBytesToSkip(filetype == FileType::UTF8 ? 3 : 2) // IdentifyFile only reports these types when the BOM is there
{
    assert((filetype == FileType::UTF8 || filetype == FileType::UTF16LE || filetype == FileType::UTF16BE) && "This BinaryFileReader filetype was not implemented!");
    StartThread();
}

BinaryFileReader::~BinaryFileReader()
{
    // stop the thread before the members it uses are destroyed
    Abort();
}

// shortcut: a file that shrinks and is rewritten is not re-synchronised on its BOM and a pending carry is kept, when that matters reset both where FileReader reports "file shrank".
void BinaryFileReader::ReadLines()
{
    std::vector<char> buffer(64 * 1024);
    while (m_ifstream)
    {
        m_ifstream.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        const auto count = static_cast<size_t>(m_ifstream.gcount());
        if (count == 0)
        {
            break;
        }
        Decode(buffer.data(), count);
        m_update();
    }
}

void BinaryFileReader::Decode(const char* data, size_t count)
{
    const size_t skip = std::min(m_bomBytesToSkip, count);
    data += skip;
    count -= skip;
    m_bomBytesToSkip -= skip;

    if (m_fileType == FileType::UTF8)
    {
        // the bytes are already UTF-8, lines are split on the '\n' byte, which never occurs inside a multi-byte sequence
        Feed(std::string(data, count));
        return;
    }

    m_carry.append(data, count);
    size_t usable = m_carry.size() & ~static_cast<size_t>(1);
    std::wstring wide(usable / 2, L'\0');
    for (size_t i = 0; i < wide.size(); ++i)
    {
        const auto b0 = static_cast<unsigned char>(m_carry[2 * i]);
        const auto b1 = static_cast<unsigned char>(m_carry[2 * i + 1]);
        wide[i] = static_cast<wchar_t>(m_fileType == FileType::UTF16LE ? (b1 << 8 | b0) : (b0 << 8 | b1));
    }
    if (!wide.empty() && wide.back() >= 0xD800 && wide.back() <= 0xDBFF)
    {
        // the second half of the surrogate pair (a character outside the BMP) comes with the next chunk
        wide.pop_back();
        usable -= 2;
    }
    m_carry.erase(0, usable);
    if (wide.empty())
    {
        return;
    }

    const int size = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    std::string utf8(static_cast<size_t>(size), '\0');
    if (size > 0)
    {
        WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), utf8.data(), size, nullptr, nullptr);
    }
    Feed(utf8);
}

// complete lines are added, the rest stays in m_line (shown when the file is loaded and not followed)
void BinaryFileReader::Feed(const std::string& utf8)
{
    size_t start = 0;
    for (;;)
    {
        const auto end = utf8.find('\n', start);
        if (end == std::string::npos)
        {
            m_line.append(utf8, start, std::string::npos);
            return;
        }
        m_line.append(utf8, start, end - start);
        if (!m_line.empty() && m_line.back() == '\r')
        {
            m_line.pop_back();
        }
        SafeAddLine(m_line);
        m_line.clear();
        start = end + 1;
    }
}

} // namespace debugviewpp
} // namespace fusion
