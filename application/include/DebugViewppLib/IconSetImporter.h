// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#pragma once

#include <atomic>
#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

#include "DebugViewppLib/ToolbarIconSet.h"

namespace fusion {
namespace debugviewpp {

struct ImportResult
{
    bool ok = false;
    std::wstring error;                // English message, set when !ok
    std::filesystem::path rootUsed;    // root the set was written to
    std::filesystem::path setDir;      // <rootUsed>\<setName>
    std::size_t imported = 0;          // icons written
    std::vector<std::wstring> missing; // expected names not found in the archive
};

// Imports the icons of a ZIP or 7z archive as a new icon set.
//
// expectedNames are file names without extension (e.g. L"ID_FILE_OPEN"); archive entries are matched on
// "<name>.ico", ASCII case-insensitive, on their base name only. The set is written to the first root (in priority
// order) where a temporary folder can be created, then renamed to <root>\<setName>, so a set is never half written.
// cancel is polled between entries. Never throws: every failure is reported through ImportResult.
ImportResult ImportArchive(const std::filesystem::path& archivePath, const ToolbarIconSet::Roots& roots, const std::wstring& setName,
    const std::vector<std::wstring>& expectedNames, const std::atomic<bool>& cancel);

} // namespace debugviewpp
} // namespace fusion