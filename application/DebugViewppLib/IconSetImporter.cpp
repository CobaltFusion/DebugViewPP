// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#include "DebugViewppLib/IconSetImporter.h"

#include <archive.h>
#include <archive_entry.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <random>
#include <optional>
#include <set>
#include <thread>

namespace fusion {
namespace debugviewpp {

namespace fs = std::filesystem;

namespace {

constexpr std::size_t kMaxEntryBytes = 1024 * 1024; // per retained icon
constexpr std::size_t kMaxEntries = 1000;           // entries examined
const wchar_t kTempPrefix[] = L".import-";

struct ArchiveCloser
{
    void operator()(archive* a) const
    {
        if (a != nullptr)
        {
            archive_read_close(a);
            archive_read_free(a);
        }
    }
};
using ArchivePtr = std::unique_ptr<archive, ArchiveCloser>;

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

std::wstring BaseName(const wchar_t* path)
{
    std::wstring name(path);
    const auto pos = name.find_last_of(L"/\\");
    return pos == std::wstring::npos ? name : name.substr(pos + 1);
}

// Where an entry goes in the set: the root, or the dark / light sub-folder.
enum class Variant
{
    Root,
    Dark,
    Light
};
constexpr int kVariantCount = 3;

const wchar_t* VariantFolder(Variant v)
{
    return v == Variant::Dark ? L"dark" : L"light";
}

std::optional<Variant> VariantOfFolder(const std::wstring& folder)
{
    const auto lower = LowerAscii(folder);
    if (lower == L"dark")
    {
        return Variant::Dark;
    }
    if (lower == L"light")
    {
        return Variant::Light;
    }
    return std::nullopt;
}

// Variant of an archive entry path (either separator), nullopt = skip the entry. "dark/X", "light/X" and
// "<wrapper>/dark/X" (one wrapper folder, case-insensitive) are variants. Any other path goes to the root by its base
// name (as before), unless it contains "..", or names dark/light anywhere else (absolute, nested deeper, drive...).
std::optional<Variant> ClassifyEntry(const wchar_t* path)
{
    std::vector<std::wstring> parts(1);
    for (const wchar_t* p = path; *p != 0; ++p)
    {
        if (*p == L'/' || *p == L'\\')
        {
            parts.emplace_back();
        }
        else
        {
            parts.back() += *p;
        }
    }
    const bool absolute = parts.front().empty() || parts.front().find(L':') != std::wstring::npos;
    parts.pop_back(); // the file name: only the folders are looked at
    std::erase_if(parts, [](const std::wstring& s) { return s.empty(); });
    bool variantFolder = false;
    for (const auto& folder : parts)
    {
        if (folder == L"..")
        {
            return std::nullopt;
        }
        variantFolder = variantFolder || VariantOfFolder(folder);
    }
    if (!variantFolder)
    {
        return Variant::Root;
    }
    if (absolute || parts.size() > 2 || (parts.size() == 2 && VariantOfFolder(parts[0])))
    {
        return std::nullopt;
    }
    return VariantOfFolder(parts.back());
}

bool HasIcoHeader(const std::vector<unsigned char>& data)
{
    return data.size() >= 4 && data[0] == 0 && data[1] == 0 && data[2] == 1 && data[3] == 0;
}

bool LooksEncrypted(archive* a)
{
    const char* message = archive_error_string(a);
    if (message == nullptr)
    {
        return false;
    }
    const std::string text(message);
    return text.find("assphrase") != std::string::npos || text.find("ncrypted") != std::string::npos;
}

std::wstring RandomSuffix()
{
    std::random_device rd;
    wchar_t buffer[32];
    std::swprintf(buffer, std::size(buffer), L"%08x%08x", rd(), rd());
    return buffer;
}

// Removes leftover ".import-*" folders (an earlier crash) older than one day. Best effort.
void RemoveStaleTempFolders(const fs::path& root)
{
    std::error_code ec;
    const auto limit = fs::file_time_type::clock::now() - std::chrono::hours(24);
    for (fs::directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec))
    {
        const auto name = it->path().filename().wstring();
        if (name.rfind(kTempPrefix, 0) != 0)
        {
            continue;
        }
        std::error_code ec2;
        if (it->is_directory(ec2) && fs::last_write_time(it->path(), ec2) < limit && !ec2)
        {
            fs::remove_all(it->path(), ec2);
        }
    }
}

ImportResult Fail(const std::wstring& message)
{
    ImportResult result;
    result.error = message;
    return result;
}

ImportResult DoImport(const fs::path& archivePath, const ToolbarIconSet::Roots& roots, const std::wstring& setName,
    const std::vector<std::wstring>& expectedNames, const std::atomic<bool>& cancel, const std::vector<std::wstring>& optionalNames)
{
    if (ToolbarIconSet::ValidateNewSetName(setName, roots) != ToolbarIconSet::NameCheck::Ok)
    {
        return Fail(L"The icon set name is invalid or already exists.");
    }
    if (expectedNames.empty())
    {
        return Fail(L"No icon names to look for.");
    }

    std::map<std::wstring, std::wstring> expectedByFileName; // lower("<name>.ico") -> name, expected first so it wins on a clash
    for (const auto* names : {&expectedNames, &optionalNames})
    {
        for (const auto& name : *names)
        {
            expectedByFileName.emplace(LowerAscii(name + L".ico"), name);
        }
    }

    ArchivePtr a(archive_read_new());
    if (!a)
    {
        return Fail(L"Cannot initialize the archive reader.");
    }
    archive_read_support_format_zip(a.get());
    archive_read_support_format_7zip(a.get());
    if (archive_read_open_filename_w(a.get(), archivePath.c_str(), 10240) != ARCHIVE_OK)
    {
        return Fail(L"Unreadable archive.");
    }

    using Key = std::pair<Variant, std::wstring>;
    std::map<Key, std::vector<unsigned char>> found; // (variant, expected name) -> icon bytes
    std::set<Key> seen;                              // already met: the first entry of a name in a variant wins, even when unusable
    std::size_t examined = 0;
    while (found.size() < expectedByFileName.size() * kVariantCount && examined < kMaxEntries)
    {
        if (cancel)
        {
            return Fail(L"Import canceled.");
        }
        archive_entry* entry = nullptr;
        int status = archive_read_next_header(a.get(), &entry);
        if (status == ARCHIVE_RETRY)
        {
            status = archive_read_next_header(a.get(), &entry);
            if (status == ARCHIVE_RETRY)
            {
                status = ARCHIVE_FATAL;
            }
        }
        if (status == ARCHIVE_EOF)
        {
            break;
        }
        ++examined;
        if (status == ARCHIVE_FAILED)
        {
            continue; // this entry is abandoned, go on with the next one
        }
        if (status != ARCHIVE_OK && status != ARCHIVE_WARN)
        {
            return Fail(LooksEncrypted(a.get()) ? L"Encrypted archive." : L"Unreadable archive.");
        }

        const wchar_t* entryName = archive_entry_pathname_w(entry);
        if (entryName == nullptr || archive_entry_filetype(entry) != AE_IFREG)
        {
            continue; // not convertible to a name, or not a regular file
        }
        const auto match = expectedByFileName.find(LowerAscii(BaseName(entryName)));
        if (match == expectedByFileName.end())
        {
            continue;
        }
        const auto variant = ClassifyEntry(entryName);
        if (!variant || !seen.emplace(*variant, match->second).second)
        {
            continue; // not an expected name, or the first duplicate already won
        }
        if (archive_entry_is_data_encrypted(entry) != 0)
        {
            return Fail(L"Encrypted archive.");
        }
        if (!archive_entry_size_is_set(entry))
        {
            continue;
        }
        const la_int64_t declared = archive_entry_size(entry);
        if (declared <= 0 || static_cast<std::uint64_t>(declared) > kMaxEntryBytes)
        {
            continue;
        }

        std::vector<unsigned char> data(static_cast<std::size_t>(declared));
        std::size_t offset = 0;
        int retries = 0;
        while (offset < data.size())
        {
            const la_ssize_t n = archive_read_data(a.get(), data.data() + offset, data.size() - offset);
            if (n > 0)
            {
                offset += static_cast<std::size_t>(n);
            }
            else if (n == 0)
            {
                break;
            }
            else if (n == ARCHIVE_RETRY && ++retries <= 3)
            {
                continue;
            }
            else
            {
                if (LooksEncrypted(a.get()))
                {
                    return Fail(L"Encrypted archive.");
                }
                if (n == ARCHIVE_FATAL)
                {
                    return Fail(L"Unreadable archive.");
                }
                break; // FAILED / WARN: incomplete data, the entry is dropped below
            }
        }
        if (offset != data.size() || !HasIcoHeader(data))
        {
            continue;
        }
        found.emplace(Key(*variant, match->second), std::move(data));
    }

    if (found.empty())
    {
        if (archive_read_has_encrypted_entries(a.get()) > 0)
        {
            return Fail(L"Encrypted archive.");
        }
        return Fail(L"No icon recognized in the archive.");
    }
    if (cancel)
    {
        return Fail(L"Import canceled.");
    }

    // Write to a temporary folder in the first root where one can be created, then rename it.
    fs::path usedRoot;
    fs::path tempDir;
    for (const auto& root : roots)
    {
        std::error_code ec;
        fs::create_directories(root, ec);
        RemoveStaleTempFolders(root);
        const auto candidate = root / (kTempPrefix + RandomSuffix());
        ec.clear();
        if (fs::create_directory(candidate, ec) && !ec)
        {
            usedRoot = root;
            tempDir = candidate;
            break;
        }
    }
    if (usedRoot.empty())
    {
        return Fail(L"Cannot create a folder for the icon set (access denied?).");
    }

    auto cleanup = [&tempDir]() {
        std::error_code ec;
        fs::remove_all(tempDir, ec);
    };

    for (const auto& [key, data] : found)
    {
        const auto& [variant, name] = key;
        const auto folder = variant == Variant::Root ? tempDir : tempDir / VariantFolder(variant);
        std::error_code mkEc;
        fs::create_directories(folder, mkEc);
        std::ofstream file(folder / (name + L".ico"), std::ios::binary);
        file.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
        file.close();
        if (!file)
        {
            cleanup();
            return Fail(L"Cannot write the icon files (disk full?).");
        }
    }

    const auto setDir = usedRoot / setName;
    std::error_code ec;
    if (ToolbarIconSet::ValidateNewSetName(setName, roots) != ToolbarIconSet::NameCheck::Ok || fs::exists(setDir, ec))
    {
        cleanup(); // the name was taken while the archive was being read
        return Fail(L"The icon set name is invalid or already exists.");
    }
    // A virus scanner or an indexer that has just opened the new files makes the rename of the folder fail for a moment (sharing
    // violation): try again for about a second before giving up. This runs on the worker thread of the import.
    for (int attempt = 0; attempt < 20; ++attempt)
    {
        ec.clear();
        fs::rename(tempDir, setDir, ec);
        if (!ec || cancel)
        {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    if (ec)
    {
        cleanup();
        return Fail(L"Cannot create the icon set folder.");
    }

    ImportResult result;
    result.ok = true;
    result.rootUsed = usedRoot;
    result.setDir = setDir;
    result.imported = found.size();
    result.importedOptional = static_cast<std::size_t>(std::count_if(found.begin(), found.end(), [&](const auto& f) { return std::find(expectedNames.begin(), expectedNames.end(), f.first.second) == expectedNames.end(); }));
    // Per variant that received at least one icon: the expected names it lacks ("dark/ID_X" for a sub-folder).
    for (const auto variant : {Variant::Root, Variant::Dark, Variant::Light})
    {
        const bool present = std::any_of(found.begin(), found.end(), [variant](const auto& f) { return f.first.first == variant; });
        for (const auto& name : expectedNames)
        {
            if (present && found.count(Key(variant, name)) == 0)
            {
                result.missing.push_back(variant == Variant::Root ? name : std::wstring(VariantFolder(variant)) + L"/" + name);
            }
        }
    }
    return result;
}

} // namespace

ImportResult ImportArchive(const fs::path& archivePath, const ToolbarIconSet::Roots& roots, const std::wstring& setName,
    const std::vector<std::wstring>& expectedNames, const std::atomic<bool>& cancel, const std::vector<std::wstring>& optionalNames)
{
    try
    {
        return DoImport(archivePath, roots, setName, expectedNames, cancel, optionalNames);
    }
    catch (...)
    {
        return Fail(L"Unexpected error while importing the archive.");
    }
}

} // namespace debugviewpp
} // namespace fusion
