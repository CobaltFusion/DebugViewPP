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

#include "DebugViewppLib/ThemePalette.h"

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

// Folder holding the icons to show for the theme kind. A set is "dual" as soon as it has a sub-folder named dark or
// light (ASCII case-insensitive): its root icons are then ignored, the matching sub-folder is returned, and nullopt
// (= built-in icons for every button) when that variant is missing or the kind is HighContrast. Any other set is simple:
// setDir itself, in every mode. Never throws.
std::optional<std::filesystem::path> ResolveVariantDir(const std::filesystem::path& setDir, ThemeKind kind);

// Invalid beats AlreadyExists. A file or a directory of the same name (ASCII case-insensitive) in any root counts as existing.
NameCheck ValidateNewSetName(const std::wstring& name, const Roots& roots);

} // namespace ToolbarIconSet
} // namespace debugviewpp
} // namespace fusion
