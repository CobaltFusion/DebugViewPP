// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#pragma once

#include "DebugviewppLib/FileReader.h"

namespace fusion {
namespace debugviewpp {

// Reads UTF-16 (LE/BE) and UTF-8 files with a BOM: the content is converted to UTF-8 and handed to the FileReader
// machinery (follow thread, keeptailing, shared file access).
class BinaryFileReader : public FileReader
{
public:
    BinaryFileReader(Timer& timer, ILineBuffer& linebuffer, FileType::type filetype, const std::wstring& filename, bool keeptailing);
    ~BinaryFileReader() override;

protected:
    void ReadLines() override;

private:
    void Decode(const char* data, size_t count);
    void Feed(const std::string& utf8);

    size_t m_bomBytesToSkip;
    std::string m_carry; // raw bytes of an incomplete UTF-16 unit (or surrogate pair) waiting for the rest
};

} // namespace debugviewpp
} // namespace fusion
