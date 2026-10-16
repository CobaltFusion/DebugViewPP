// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace fusion {
namespace debugviewpp {
namespace ToolbarIconSet {

inline constexpr std::size_t kMaxSets = 64;
inline constexpr std::size_t kMaxNameLength = 64;
inline constexpr std::size_t kMaxIconPathLength = 240; // the exe is not long-path aware

enum class NameCheck
{
    Ok,
    Invalid,
    AlreadyExists
};

// Ordered by priority: the first root (local, next to the exe) wins.
using Roots = std::vector<std::filesystem::path>;

// ASCII whitelist, see the design spec. Never throws.
bool IsValidSetName(const std::wstring& name);

// Names of the direct sub-directories of every root, valid names only, de-duplicated
// (ASCII case-insensitive), sorted (ASCII case-insensitive), capped at kMaxSets. Never throws.
std::vector<std::wstring> ListSets(const Roots& roots);

// Directory of the set in the first root that contains a *directory* of that name. Never throws.
std::optional<std::filesystem::path> ResolveSetDir(const Roots& roots, const std::wstring& setName);

// setDir\commandName.ico if it is a regular file. Never throws.
std::optional<std::filesystem::path> ResolveIcon(const std::filesystem::path& setDir, const std::wstring& commandName);

// Invalid beats AlreadyExists. A file or a directory of the same name (ASCII case-insensitive) in any root counts as existing.
NameCheck ValidateNewSetName(const std::wstring& name, const Roots& roots);

} // namespace ToolbarIconSet
} // namespace debugviewpp
} // namespace fusion
