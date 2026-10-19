// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#include "DebugViewppLib/ToolbarIconSet.h"

#include <algorithm>
#include <set>

namespace fusion {
namespace debugviewpp {
namespace ToolbarIconSet {

namespace fs = std::filesystem;

namespace {

const wchar_t kLongestIconFileName[] = L"ID_VIEW_PREVIOUS_BOOKMARK.ico";

std::wstring LowerAscii(std::wstring s)
{
    for (auto& c : s)
    {
        if (c >= L'A' && c <= L'Z')
        {
            c = static_cast<wchar_t>(c - L'A' + L'a');
        }
    }
    return s;
}

bool IsAllowedChar(wchar_t c)
{
    return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L' ' || c == L'-' || c == L'_' || c == L'.' ||
           c == L'(' || c == L')' || c == L'+';
}

bool IsReservedName(const std::wstring& name)
{
    auto base = name.substr(0, name.find(L'.'));
    while (!base.empty() && base.back() == L' ')
    {
        base.pop_back();
    }
    base = LowerAscii(base);
    if (base == L"con" || base == L"prn" || base == L"aux" || base == L"nul")
    {
        return true;
    }
    return base.size() == 4 && (base.compare(0, 3, L"com") == 0 || base.compare(0, 3, L"lpt") == 0) && base[3] >= L'1' && base[3] <= L'9';
}

// Names of the entries directly under root. Empty on any error.
std::vector<std::wstring> ChildNames(const fs::path& root, bool directoriesOnly)
{
    std::vector<std::wstring> names;
    std::error_code ec;
    for (fs::directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec))
    {
        std::error_code ec2;
        if (directoriesOnly && !it->is_directory(ec2))
        {
            continue;
        }
        names.push_back(it->path().filename().wstring());
    }
    return names;
}

} // namespace

bool IsValidSetName(const std::wstring& name)
{
    if (name.empty() || name.size() > kMaxNameLength)
    {
        return false;
    }
    if (name.front() == L'.' || name.back() == L'.' || name.back() == L' ')
    {
        return false;
    }
    if (!std::all_of(name.begin(), name.end(), IsAllowedChar))
    {
        return false;
    }
    return !IsReservedName(name);
}

std::vector<std::wstring> ListSets(const Roots& roots)
{
    std::set<std::wstring> seen; // lower-cased
    std::vector<std::wstring> result;
    for (const auto& root : roots)
    {
        for (auto& name : ChildNames(root, true))
        {
            if (IsValidSetName(name) && seen.insert(LowerAscii(name)).second)
            {
                result.push_back(std::move(name));
            }
        }
    }
    std::sort(result.begin(), result.end(), [](const std::wstring& a, const std::wstring& b) { return LowerAscii(a) < LowerAscii(b); });
    if (result.size() > kMaxSets)
    {
        result.resize(kMaxSets);
    }
    return result;
}

std::optional<fs::path> ResolveSetDir(const Roots& roots, const std::wstring& setName)
{
    if (!IsValidSetName(setName))
    {
        return std::nullopt;
    }
    for (const auto& root : roots)
    {
        auto candidate = root / setName;
        std::error_code ec;
        if (fs::is_directory(candidate, ec))
        {
            return candidate;
        }
    }
    return std::nullopt;
}

std::optional<fs::path> ResolveIcon(const fs::path& setDir, const std::wstring& commandName)
{
    auto candidate = setDir / (commandName + L".ico");
    std::error_code ec;
    if (fs::is_regular_file(candidate, ec))
    {
        return candidate;
    }
    return std::nullopt;
}

std::optional<fs::path> ResolveVariantDir(const fs::path& setDir, ThemeKind kind)
{
    std::optional<fs::path> dark;
    std::optional<fs::path> light;
    for (const auto& name : ChildNames(setDir, true))
    {
        const auto lower = LowerAscii(name);
        if (lower == L"dark" && !dark)
        {
            dark = setDir / name;
        }
        else if (lower == L"light" && !light)
        {
            light = setDir / name;
        }
    }
    if (!dark && !light)
    {
        return setDir;
    }
    switch (kind)
    {
    case ThemeKind::Dark:
        return dark;
    case ThemeKind::Light:
        return light;
    default:
        return std::nullopt;
    }
}

NameCheck ValidateNewSetName(const std::wstring& name, const Roots& roots)
{
    if (!IsValidSetName(name))
    {
        return NameCheck::Invalid;
    }
    for (const auto& root : roots)
    {
        if ((root / name / kLongestIconFileName).native().size() > kMaxIconPathLength)
        {
            return NameCheck::Invalid;
        }
    }
    const auto wanted = LowerAscii(name);
    for (const auto& root : roots)
    {
        for (const auto& existing : ChildNames(root, false))
        {
            if (LowerAscii(existing) == wanted)
            {
                return NameCheck::AlreadyExists;
            }
        }
    }
    return NameCheck::Ok;
}

} // namespace ToolbarIconSet
} // namespace debugviewpp
} // namespace fusion
