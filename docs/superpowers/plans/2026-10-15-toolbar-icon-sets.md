# Toolbar Icon Sets Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Let the user pick a toolbar icon set (folders of `.ico` files next to the exe or in the user profile) from `View > Themes > Icon Set`, persisted in the registry, and (part B) import a set from a ZIP/7z archive.

**Architecture:** A UI-free `ToolbarIconSet` module in `DebugViewppLib` (names, listing, resolution, validation, `std::filesystem` only) is consumed by `CMainFrame`, which builds a 32-bit `HIMAGELIST` ordered by `iBitmap`, swaps it into the main toolbar with `TB_SETIMAGELIST` and owns the lists' lifetime. The menu is dynamic (rebuilt in a `WM_INITMENUPOPUP` handler that always lets the message through). Part B adds an `IconSetImporter` (libarchive via vcpkg) running on a detached worker thread, and a dark-theme-aware `CIconSetNameDlg`.

**Tech Stack:** C++23, WTL 10 / ATL, Boost.Test, CMake + VS 2026 (x64, /MT), libarchive via vcpkg (part B only).

**Spec:** `docs/superpowers/specs/2026-10-15-toolbar-icon-sets-design.md` (executors must read it; it is authoritative, this plan argues from it).

## Global Constraints

- Language of user-visible strings: **English** (menus, dialogs, `MessageBox`).
- Namespace: `fusion::debugviewpp`, nested style `namespace fusion { namespace debugviewpp {`.
- Formatting: `utils/clang-format.exe` with `application/_clang-format` (4 spaces, Allman braces, `T*`). Existing files use **CRLF** line endings; new files must be CRLF too.
- Set-name alphabet: ASCII `A-Z a-z 0-9`, space, `-`, `_`, `.`, `(`, `)`, `+`; max **64** characters; no leading `.`; no trailing `.` or space; reserved Windows names `CON PRN AUX NUL COM1-COM9 LPT1-LPT9` (ASCII digits), with or without extension, case-insensitive (ASCII).
- At most **64** sets listed; command ID range `ID_ICONSET_FIRST`..`ID_ICONSET_LAST` = 32869..32932, `ID_ICONSET_DEFAULT` = 32868, `ID_ICONSET_ADD_ARCHIVE` = 32933, `_APS_NEXT_COMMAND_VALUE` = 32934.
- Registry: `HKEY_CURRENT_USER\Software\Cobalt Fusion\DebugView++`, string value `IconSet`; absent or empty = Default; written **only** on an explicit user choice, immediately.
- Roots: local `<exe dir>\res\` first, then `%LOCALAPPDATA%\DebugView++\res\`; local root wins on duplicates; only **directories** count as sets.
- Icon file names: `<command ID name>.ico`; 15 buttons; one image per non-separator button at index `iBitmap`.
- Version: only the `VERSION` line in `application\DebugViewpp\version.h` is edited by hand (2nd digit +1 for a visible feature: 1.23.x → 1.24.0, 3rd and 4th reset to 0); `version.wxi` and `application\DebugViewpp\res\CHANGELOG*.md` are generated, never edited by hand; changelog entries go in root `CHANGELOG.md` and `CHANGELOG.en.md`.
- The working tree already contains **uncommitted user changes** in `MainFrame.cpp`, `MainFrame.h`, `version.h`, `version.wxi`. Never revert them; never `git add`/commit anything (the commit protocol requires user confirmation).
- Gortex MCP tools (`mcp__gortex__*`) are preferred for reading indexed source; use `mcp__plugin_safe-edit_safe-edit__*` tools (or Edit) for existing CRLF files and check the diff afterwards.
- Build: `"C:\Program Files\Microsoft Visual Studio\18\Enterprise\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build vs2026 --config Release --parallel` ; tests: `bin\Release\DebugviewppTest.exe`.
- Parts: **A** (Tasks 1-4, 7) has no third-party dependency; **B** (Tasks 5, 6, 8) adds libarchive and may be cut without touching A.

## Review Focus

1. Separator entries from `TB_GETBUTTON` must never produce an image or shift indexes (a naive per-entry loop yields 19 images instead of 15). Test: image count equals `1 + max(iBitmap)` over non-separator buttons.
2. A set folder name that sort of passes but is dangerous (`..`, `NUL`, `CON.txt`, trailing dot/space, 65 chars, non-ASCII) must never be listed, resolved or accepted. Tests in Task 1.
3. A file named like a set in the local root must not hide a real set folder in the profile root (Task 1 test).
4. `WM_INITMENUPOPUP` handler must pass the message on, or every other menu's checks/grays freeze. Manual check in Task 4.
5. Archive hostile inputs (null entry names, encrypted entries, huge entry counts, path traversal names) must produce errors/ignored entries, never a crash (Task 5 tests).

---

## Part A

### Task 1: `ToolbarIconSet` library module

**Files:**
- Create: `application/include/DebugViewppLib/ToolbarIconSet.h`
- Create: `application/DebugViewppLib/ToolbarIconSet.cpp`
- Modify: `application/DebugViewppLib/CMakeLists.txt` (add `ToolbarIconSet.cpp` after `ThemePalette.cpp`... keep alphabetical: before `TimelineDC.cpp`? list order is `TestSource.cpp ThemePalette.cpp TimelineDC.cpp`; insert `ToolbarIconSet.cpp` after `TimelineDC.cpp`)
- Test: `application/DebugViewppTest/DebugView++Test.cpp` (append new test cases before the final `BOOST_AUTO_TEST_SUITE_END() // DarkThemeTest`? No: append a new suite after it, inside the namespaces)

**Interfaces:**
- Produces (header `DebugViewppLib/ToolbarIconSet.h`, namespace `fusion::debugviewpp::ToolbarIconSet`):
  - `inline constexpr std::size_t kMaxSets = 64;`
  - `inline constexpr std::size_t kMaxNameLength = 64;`
  - `inline constexpr std::size_t kMaxIconPathLength = 240;`
  - `enum class NameCheck { Ok, Invalid, AlreadyExists };`
  - `using Roots = std::vector<std::filesystem::path>;`
  - `bool IsValidSetName(const std::wstring& name);`
  - `std::vector<std::wstring> ListSets(const Roots& roots);`
  - `std::optional<std::filesystem::path> ResolveSetDir(const Roots& roots, const std::wstring& setName);`
  - `std::optional<std::filesystem::path> ResolveIcon(const std::filesystem::path& setDir, const std::wstring& commandName);`
  - `NameCheck ValidateNewSetName(const std::wstring& name, const Roots& roots);`

- [ ] **Step 1: Write the failing tests**

Append at the end of `DebugView++Test.cpp`, after `BOOST_AUTO_TEST_SUITE_END() // DarkThemeTest` and before the closing namespaces, plus `#include "DebugViewppLib/ToolbarIconSet.h"` with the other includes:

```cpp
BOOST_AUTO_TEST_SUITE(ToolbarIconSetTest)

namespace fs = std::filesystem;

// Unique temp directory removed on destruction.
struct TempDir
{
    fs::path path;
    TempDir()
    {
        std::random_device rd;
        path = fs::temp_directory_path() / (L"dvpp-iconset-" + std::to_wstring(rd()) + L"-" + std::to_wstring(rd()));
        fs::create_directories(path);
    }
    ~TempDir()
    {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
    fs::path Dir(const std::wstring& name) const
    {
        auto p = path / name;
        fs::create_directories(p);
        return p;
    }
    fs::path File(const std::wstring& name) const
    {
        auto p = path / name;
        std::ofstream(p).put('x');
        return p;
    }
};

BOOST_AUTO_TEST_CASE(IsValidSetName_AcceptsAndRejects)
{
    using ToolbarIconSet::IsValidSetName;
    BOOST_TEST(IsValidSetName(L"Flat"));
    BOOST_TEST(IsValidSetName(L"My Set (v2)+1_a-b.c"));
    BOOST_TEST(!IsValidSetName(L""));
    BOOST_TEST(!IsValidSetName(L"."));
    BOOST_TEST(!IsValidSetName(L".."));
    BOOST_TEST(!IsValidSetName(L".import-123"));
    BOOST_TEST(!IsValidSetName(L"abc."));
    BOOST_TEST(!IsValidSetName(L"abc "));
    BOOST_TEST(!IsValidSetName(L"a/b"));
    BOOST_TEST(!IsValidSetName(L"a\\b"));
    BOOST_TEST(!IsValidSetName(L"C:x"));
    BOOST_TEST(!IsValidSetName(L"a&b"));
    BOOST_TEST(!IsValidSetName(L"Icônes"));
    BOOST_TEST(!IsValidSetName(L"NUL"));
    BOOST_TEST(!IsValidSetName(L"nul"));
    BOOST_TEST(!IsValidSetName(L"CON.txt"));
    BOOST_TEST(!IsValidSetName(L"com1"));
    BOOST_TEST(!IsValidSetName(L"LPT9.x"));
    BOOST_TEST(IsValidSetName(L"COM0"));
    BOOST_TEST(IsValidSetName(L"console"));
    BOOST_TEST(!IsValidSetName(L"COM\u00B9")); // superscript one is not an ASCII digit and not allowed anyway
    BOOST_TEST(IsValidSetName(std::wstring(64, L'a')));
    BOOST_TEST(!IsValidSetName(std::wstring(65, L'a')));
}

BOOST_AUTO_TEST_CASE(ListSets_FiltersSortsAndDedups)
{
    TempDir a, b;
    a.Dir(L"zeta");
    a.Dir(L"Alpha");
    a.File(L"afile");
    a.Dir(L"NUL");           // invalid name
    a.Dir(L".import-guid");  // temp import folder
    a.Dir(L"Icônes");        // non ASCII
    b.Dir(L"alpha");         // duplicate of Alpha, different case
    b.Dir(L"Beta");
    auto sets = ToolbarIconSet::ListSets({a.path, b.path});
    std::vector<std::wstring> expected{L"Alpha", L"Beta", L"zeta"};
    BOOST_TEST(sets == expected, boost::test_tools::per_element());
}

BOOST_AUTO_TEST_CASE(ListSets_MissingRootIsIgnored)
{
    TempDir a;
    a.Dir(L"one");
    auto sets = ToolbarIconSet::ListSets({a.path / L"does-not-exist", a.path});
    BOOST_TEST(sets.size() == 1u);
    BOOST_TEST(ToolbarIconSet::ListSets({}).empty());
}

BOOST_AUTO_TEST_CASE(ListSets_CapsAt64)
{
    TempDir a;
    for (int i = 0; i < 70; ++i)
        a.Dir(L"set" + std::to_wstring(1000 + i));
    BOOST_TEST(ToolbarIconSet::ListSets({a.path}).size() == ToolbarIconSet::kMaxSets);
}

BOOST_AUTO_TEST_CASE(ResolveSetDir_LocalWinsAndFileDoesNotMask)
{
    TempDir local, profile;
    local.Dir(L"Both");
    profile.Dir(L"Both");
    profile.Dir(L"OnlyProfile");
    local.File(L"OnlyProfile"); // a plain file must not hide the profile folder
    auto both = ToolbarIconSet::ResolveSetDir({local.path, profile.path}, L"Both");
    BOOST_REQUIRE(both.has_value());
    BOOST_TEST(*both == local.path / L"Both");
    auto onlyProfile = ToolbarIconSet::ResolveSetDir({local.path, profile.path}, L"OnlyProfile");
    BOOST_REQUIRE(onlyProfile.has_value());
    BOOST_TEST(*onlyProfile == profile.path / L"OnlyProfile");
    BOOST_TEST(!ToolbarIconSet::ResolveSetDir({local.path, profile.path}, L"missing").has_value());
}

BOOST_AUTO_TEST_CASE(ResolveSetDir_RejectsInvalidNames)
{
    TempDir a;
    a.Dir(L"ok");
    for (const wchar_t* bad : {L"", L"..", L".", L"C:x", L"NUL", L"CON.txt", L"a/b", L"a\\b", L"abc.", L"abc ", L".hidden"})
        BOOST_TEST(!ToolbarIconSet::ResolveSetDir({a.path}, bad).has_value());
    BOOST_TEST(!ToolbarIconSet::ResolveSetDir({a.path}, std::wstring(65, L'a')).has_value());
}

BOOST_AUTO_TEST_CASE(ResolveIcon_FileOnly)
{
    TempDir a;
    auto set = a.Dir(L"s");
    std::ofstream(set / L"ID_FILE_OPEN.ico").put('x');
    fs::create_directories(set / L"ID_FILE_SAVE_LOG.ico"); // a directory, not a file
    BOOST_TEST(ToolbarIconSet::ResolveIcon(set, L"ID_FILE_OPEN").has_value());
    BOOST_TEST(!ToolbarIconSet::ResolveIcon(set, L"ID_FILE_SAVE_LOG").has_value());
    BOOST_TEST(!ToolbarIconSet::ResolveIcon(set, L"ID_VIEW_COPY").has_value());
}

BOOST_AUTO_TEST_CASE(ValidateNewSetName_Results)
{
    using ToolbarIconSet::NameCheck;
    TempDir local, profile;
    local.Dir(L"Taken");
    profile.Dir(L"OnProfile");
    local.File(L"AFile");
    auto roots = ToolbarIconSet::Roots{local.path, profile.path};
    BOOST_TEST((ToolbarIconSet::ValidateNewSetName(L"Fresh", roots) == NameCheck::Ok));
    BOOST_TEST((ToolbarIconSet::ValidateNewSetName(L"NUL", roots) == NameCheck::Invalid));
    BOOST_TEST((ToolbarIconSet::ValidateNewSetName(L"", roots) == NameCheck::Invalid));
    BOOST_TEST((ToolbarIconSet::ValidateNewSetName(L"taken", roots) == NameCheck::AlreadyExists));
    BOOST_TEST((ToolbarIconSet::ValidateNewSetName(L"ONPROFILE", roots) == NameCheck::AlreadyExists));
    BOOST_TEST((ToolbarIconSet::ValidateNewSetName(L"afile", roots) == NameCheck::AlreadyExists)); // a file of that name blocks the folder
}

BOOST_AUTO_TEST_CASE(ValidateNewSetName_PathTooLong)
{
    using ToolbarIconSet::NameCheck;
    TempDir a;
    // Build a root so long that <root>\<64-char name>\ID_VIEW_PREVIOUS_BOOKMARK.ico exceeds 240 characters.
    fs::path longRoot = a.path;
    while (longRoot.native().size() < 200)
        longRoot /= L"deep-folder-name";
    auto roots = ToolbarIconSet::Roots{longRoot};
    BOOST_TEST((ToolbarIconSet::ValidateNewSetName(std::wstring(64, L'a'), roots) == NameCheck::Invalid));
    BOOST_TEST((ToolbarIconSet::ValidateNewSetName(L"a", roots) == NameCheck::Ok));
}

BOOST_AUTO_TEST_SUITE_END() // ToolbarIconSetTest
```

- [ ] **Step 2: Run to verify failure**

Build: the build fails (missing header `DebugViewppLib/ToolbarIconSet.h`). Expected: compile error C1083.

- [ ] **Step 3: Write the header**

`application/include/DebugViewppLib/ToolbarIconSet.h`:

```cpp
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
```

- [ ] **Step 4: Write the implementation**

`application/DebugViewppLib/ToolbarIconSet.cpp`:

```cpp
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

// Names of the entries (any type) directly under root. Empty on any error.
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
```

Add `ToolbarIconSet.cpp` to `application/DebugViewppLib/CMakeLists.txt`.

- [ ] **Step 5: Convert new files to CRLF**, build and run the new suite

Run: `cmake --build vs2026 --config Release --parallel` (re-run configure first because the CMakeLists changed: the build does it automatically), then `bin\Release\DebugviewppTest.exe --run_test=ToolbarIconSetTest`.
Expected: all `ToolbarIconSetTest` cases PASS. Note: `ListSets_FiltersSortsAndDedups` compares with `per_element()`.

- [ ] **Step 6: Run the whole suite**

Run: `bin\Release\DebugviewppTest.exe` (some pre-existing tests may be slow). Expected: no new failures.

(No commit: see Global Constraints.)

---

### Task 2: Resource IDs, menu resource, name table

**Files:**
- Modify: `application/DebugViewpp/resource.h`
- Modify: `application/DebugViewpp/DebugView++.rc` (View > Themes popup, lines ~143-148)
- Create: `application/DebugViewpp/ToolbarIconNames.h` (command-name table)

**Interfaces:**
- Produces: `ID_ICONSET_DEFAULT`, `ID_ICONSET_FIRST`, `ID_ICONSET_LAST`, `ID_ICONSET_ADD_ARCHIVE` (resource.h); `ToolbarIconNames.h` exporting `struct IconCommand { UINT id; const wchar_t* name; };` and `const std::vector<IconCommand>& GetIconCommands();` plus `const wchar_t* IconNameForCommand(UINT id)` (nullptr if absent).

- [ ] **Step 1:** In `resource.h`, check `atlres.h` (WTL include dir inside `packages\wtl.*`) for any `ID_*` in 32868-32933; there should be none. Add after `ID_HELP_WHATSNEW`:

```cpp
#define ID_ICONSET_DEFAULT 32868
#define ID_ICONSET_FIRST 32869
#define ID_ICONSET_LAST 32932
#define ID_ICONSET_ADD_ARCHIVE 32933
```
and set `_APS_NEXT_COMMAND_VALUE` to `32934`.

- [ ] **Step 2:** In `DebugView++.rc`, replace the Themes popup by:

```
    POPUP "&Themes"
    BEGIN
        POPUP "&Color Theme"
        BEGIN
            MENUITEM "Auto (System)",  ID_OPTIONS_THEME_AUTO
            MENUITEM "Always Dark",    ID_OPTIONS_THEME_DARK
            MENUITEM "Always Light",   ID_OPTIONS_THEME_LIGHT
        END
        POPUP "&Icon Set"
        BEGIN
            MENUITEM "Default (built-in)", ID_ICONSET_DEFAULT
        END
    END
```
The existing `MENUITEM "Filters...\tF5", ID_VIEW_FILTER` after the Themes popup stays where it is. Check the exact original lines first (agent report: 143-150) and keep their indentation.

- [ ] **Step 3:** Create `ToolbarIconNames.h`: a `#define ICON_CMD(id) {id, L#id}` table of the 15 buttons, in toolbar order (see Global Constraints / spec "Constats"), with helpers `GetIconCommands()` and `IconNameForCommand()`. Header-only (`inline`), includes `<vector>`, `<windows.h>`, `"resource.h"` (and `atlres.h` for `ID_FILE_OPEN`/`ID_VIEW_COPY` if those come from WTL — verify where each of the 15 IDs is defined and include accordingly).

- [ ] **Step 4:** Build the exe target; expected: compiles, menu shows the two submenus (verified in Task 4).

---

### Task 3: `CMainFrame` icon-set logic (apply, persist, GDI)

**Files:**
- Modify: `application/DebugViewpp/MainFrame.h`, `application/DebugViewpp/MainFrame.cpp`

**Interfaces:**
- Consumes: `ToolbarIconSet::*` (Task 1), `IconCommand`/`IconNameForCommand` (Task 2).
- Produces (members of `CMainFrame`): 
  - `HIMAGELIST m_builtinImages = nullptr; HIMAGELIST m_customImages = nullptr;`
  - `std::wstring m_requestedIconSet; std::wstring m_appliedIconSet;` (empty = Default)
  - `ToolbarIconSet::Roots GetIconSetRoots() const;`
  - `void LoadIconSetSetting();` / `void SaveIconSetSetting();`
  - `bool ApplyIconSet(const std::wstring& name);` — builds the list per the spec, installs it, returns false (leaving state unchanged) on any failure; never throws.
  - `void ApplyDefaultIconSet();`

- [ ] **Step 1:** Add the members and declarations to `MainFrame.h` (near the toolbar members, `m_hWndMainToolBar` ~line 678) and `#include "DebugViewppLib/ToolbarIconSet.h"`, `"ToolbarIconNames.h"`.

- [ ] **Step 2:** `GetIconSetRoots()`: local root = `std::filesystem::path(exe path).parent_path() / L"res"` (exe path via `GetModuleFileNameW(nullptr, ...)` with a growing buffer), profile root = `SHGetKnownFolderPath(FOLDERID_LocalAppData, ...)` + `\DebugView++\res` (free with `CoTaskMemFree`; include `<shlobj.h>`; omit the profile root if the call fails).

- [ ] **Step 3:** `LoadIconSetSetting()` / `SaveIconSetSetting()` following the existing pattern:

```cpp
void CMainFrame::LoadIconSetSetting()
{
    CRegKey reg;
    if (reg.Open(HKEY_CURRENT_USER, RegistryPath, KEY_READ) == ERROR_SUCCESS)
        m_requestedIconSet = Win32::RegGetStringValue(reg, L"IconSet", L"");
}

void CMainFrame::SaveIconSetSetting()
{
    CRegKey reg;
    if (reg.Create(HKEY_CURRENT_USER, RegistryPath) != ERROR_SUCCESS)
        return;
    if (m_requestedIconSet.empty())
        reg.DeleteValue(L"IconSet");
    else
        reg.SetStringValue(L"IconSet", m_requestedIconSet.c_str());
}
```
(Check the exact helper signatures in `Win32/Registry.h` before using them.)

- [ ] **Step 3b:** `ApplyIconSet(name)` — algorithm (all wrapped in `try { ... } catch (...) { return false; }`):

```
toolbar = m_hWndMainToolBar; if !IsWindow → false
himlBuiltin = m_builtinImages (captured in OnCreate); if null → false
ImageList_GetIconSize(himlBuiltin, &w, &h)
setDir = ToolbarIconSet::ResolveSetDir(GetIconSetRoots(), name); if !setDir → false
count = SendMessage(toolbar, TB_BUTTONCOUNT); collect buttons: for i in [0,count): TBBUTTON b; SendMessage(TB_GETBUTTON, i, &b);
    skip if (b.fsStyle & BTNS_SEP); map iBitmap -> idCommand; n = 1 + max(iBitmap)
himl = ImageList_Create(w, h, ILC_COLOR32, n, 0); if null → false
for idx in 0..n-1:
    HICON icon = nullptr;
    if (cmd = button with iBitmap==idx) and (nm = IconNameForCommand(cmd)) and (path = ResolveIcon(*setDir, nm))
        icon = (HICON)LoadImageW(nullptr, path->c_str(), IMAGE_ICON, w, h, LR_LOADFROMFILE);
    if (!icon) icon = ImageList_GetIcon(himlBuiltin, idx, ILD_NORMAL);
    if (!icon) { ImageList_Destroy(himl); return false; }
    int r = ImageList_AddIcon(himl, icon); DestroyIcon(icon);
    if (r < 0) { ImageList_Destroy(himl); return false; }
old = (HIMAGELIST)SendMessage(toolbar, TB_SETIMAGELIST, 0, (LPARAM)himl);
(void)old;
if (m_customImages) ImageList_Destroy(m_customImages);   // only after the new one is installed
m_customImages = himl; m_appliedIconSet = name;
InvalidateRect(toolbar, nullptr, TRUE); return true;
```
`ApplyDefaultIconSet()`: `TB_SETIMAGELIST(0, m_builtinImages)`; destroy `m_customImages`; `m_customImages = nullptr; m_appliedIconSet.clear();` repaint.

- [ ] **Step 4:** In `OnCreate`, right after `m_hWndMainToolBar = hWndToolBar;`: `m_builtinImages = (HIMAGELIST)::SendMessage(hWndToolBar, TB_GETIMAGELIST, 0, 0);`. After `LoadSettings();`: 

```cpp
try
{
    LoadIconSetSetting();
    if (!m_requestedIconSet.empty() && !ApplyIconSet(m_requestedIconSet))
        m_appliedIconSet.clear(); // stays Default, requested name and registry value are kept
}
catch (...)
{
}
```

- [ ] **Step 5:** In `OnDestroy`, before the existing body: `if (m_hWndMainToolBar && ::IsWindow(m_hWndMainToolBar)) ::SendMessage(m_hWndMainToolBar, TB_SETIMAGELIST, 0, 0);` then destroy `m_customImages` and `m_builtinImages` (null them).

- [ ] **Step 6:** Build the exe. Expected: compiles. (Behaviour verified in Task 4 and manually in Task 7.)

---

### Task 4: Dynamic menu, handlers, persistence on click

**Files:**
- Modify: `application/DebugViewpp/MainFrame.h`, `application/DebugViewpp/MainFrame.cpp`

**Interfaces:**
- Consumes: Task 3 members; `ID_ICONSET_*` (Task 2).
- Produces: `LRESULT OnInitMenuPopup(UINT, WPARAM, LPARAM, BOOL& bHandled)`, `void OnIconSetDefault(UINT, int, HWND)`, `void OnIconSetRange(UINT, int id, HWND)`; members `HMENU m_iconSetMenu = nullptr; std::vector<std::wstring> m_menuIconSets; bool m_importing = false;`.

- [ ] **Step 1:** In `OnCreate`, right after `m_cmdBar.AttachMenu(GetMenu());` and before `SetMenu(nullptr)`: find the popup holding `ID_ICONSET_DEFAULT` by walking the menu tree (recursive helper `FindPopupContaining(HMENU, UINT id)` using `GetMenuItemCount`, `GetSubMenu`, `GetMenuItemID`) and store it in `m_iconSetMenu`.

- [ ] **Step 2:** Message map entries in `BEGIN_MSG_MAP2(CMainFrame)`, **before** the `if (uMsg == EM_REPLACESEL)` and `WM_COMMAND` blocks (next to `COMMAND_ID_HANDLER_EX(ID_OPTIONS_THEME_LIGHT, ...)`):

```cpp
    MESSAGE_HANDLER(WM_INITMENUPOPUP, OnInitMenuPopup)
    COMMAND_ID_HANDLER_EX(ID_ICONSET_DEFAULT, OnIconSetDefault)
    COMMAND_RANGE_HANDLER_EX(ID_ICONSET_FIRST, ID_ICONSET_LAST, OnIconSetRange)
```

- [ ] **Step 3:** `OnInitMenuPopup`:

```cpp
LRESULT CMainFrame::OnInitMenuPopup(UINT, WPARAM wParam, LPARAM, BOOL& bHandled)
{
    bHandled = FALSE; // always let CUpdateUI and the command bar see the message
    if (reinterpret_cast<HMENU>(wParam) != m_iconSetMenu || !m_iconSetMenu)
        return 0;
    try
    {
        CMenuHandle menu(m_iconSetMenu);
        while (menu.GetMenuItemCount() > 0)
            menu.RemoveMenu(0, MF_BYPOSITION);
        const UINT grayed = m_importing ? MF_GRAYED : MF_ENABLED;
        menu.AppendMenu(MF_STRING | grayed, ID_ICONSET_DEFAULT, L"Default (built-in)");
        m_menuIconSets = ToolbarIconSet::ListSets(GetIconSetRoots());
        for (size_t i = 0; i < m_menuIconSets.size(); ++i)
            menu.AppendMenu(MF_STRING | grayed, ID_ICONSET_FIRST + static_cast<UINT>(i), m_menuIconSets[i].c_str());
        // (Task 8 appends the separator and "Add from archive..." here)
        UINT checked = ID_ICONSET_DEFAULT;
        if (!m_appliedIconSet.empty())
        {
            for (size_t i = 0; i < m_menuIconSets.size(); ++i)
                if (_wcsicmp(m_menuIconSets[i].c_str(), m_appliedIconSet.c_str()) == 0)
                    checked = ID_ICONSET_FIRST + static_cast<UINT>(i);
        }
        menu.CheckMenuRadioItem(ID_ICONSET_DEFAULT, ID_ICONSET_LAST, checked, MF_BYCOMMAND);
    }
    catch (...)
    {
    }
    return 0;
}
```
(`CheckMenuRadioItem` over a range containing gaps is fine: IDs between present items are ignored; the range here is `ID_ICONSET_DEFAULT`..`ID_ICONSET_LAST` and the IDs are contiguous.)

- [ ] **Step 4:** Command handlers:

```cpp
void CMainFrame::OnIconSetDefault(UINT, int, HWND)
{
    ApplyDefaultIconSet();
    m_requestedIconSet.clear();
    SaveIconSetSetting();
}

void CMainFrame::OnIconSetRange(UINT, int id, HWND)
{
    const size_t index = static_cast<size_t>(id - ID_ICONSET_FIRST);
    if (index >= m_menuIconSets.size() || m_importing)
        return;
    const std::wstring name = m_menuIconSets[index];
    if (ApplyIconSet(name))
    {
        m_requestedIconSet = name;
        SaveIconSetSetting();
    }
    else
    {
        MessageBox(L"This icon set could not be loaded.", L"DebugView++", MB_ICONWARNING | MB_OK);
    }
}
```

- [ ] **Step 5:** Build the exe and **run it** (`bin\Release\Debugviewpp.exe`, the build kills/restarts it). Create `%LOCALAPPDATA%\DebugView++\res\Test\` containing a few `ID_*.ico` files (generate small 16x16 32-bit icons with a PowerShell script in `C:\dev\Intrasec\tools\DebugViewPP\.scratch` or a temp dir; they can be solid colours). Verify manually (see Task 7 checklist): submenu lists Default + Test, selecting Test changes the toolbar, Default restores, state persists after restart, other menus' checks still update.

---

### Task 7: Version bump, changelog, docs

**Files:**
- Modify: `application/DebugViewpp/version.h` (VERSION line: 2nd digit +1, 3rd and 4th reset to 0 (1.24.0); do not touch the other lines), `CHANGELOG.md`, `CHANGELOG.en.md`, `CLAUDE.md` (Build section note for vcpkg only if part B ships), `TODO.md` (remove nothing)
- Never edit `version.wxi` or `application/DebugViewpp/res/CHANGELOG*.md`.

- [ ] **Step 1:** Read the current `VERSION` line, bump the 3rd digit, set the 4th to 0.
- [ ] **Step 2:** Add a top entry in `CHANGELOG.md` (French) and `CHANGELOG.en.md` (English) following the existing heading style: toolbar icon sets (folders next to the exe or in `%LOCALAPPDATA%\DebugView++\res\`, `View > Themes > Icon Set`), new sub-menu `Color Theme`, and (if part B ships) `Add from archive…` for ZIP/7z.
- [ ] **Step 3:** Rebuild; the changelog copies are regenerated by CMake. Verify the What's New dialog shows the entry (open via Help > What's New).

---

## Part B (libarchive; may be cut)

### Task 5: `IconSetImporter` + vcpkg

**Files:**
- Create: `vcpkg.json`, `application/include/DebugViewppLib/IconSetImporter.h`, `application/DebugViewppLib/IconSetImporter.cpp`
- Modify: root `CMakeLists.txt` (vcpkg toolchain handling), `application/DebugViewppLib/CMakeLists.txt` (find_package(LibArchive) + link), `application/DebugViewppTest/DebugView++Test.cpp` (importer tests), `.github/workflows/cmake.yml`, `azure-pipelines.yml`, `build.bat`, `build_with_ninja.bat`, `CLAUDE.md`

**Interfaces:**
- Produces:
```cpp
struct ImportResult
{
    bool ok = false;
    std::wstring error;                      // English message when !ok
    std::filesystem::path rootUsed;
    std::size_t imported = 0;
    std::vector<std::wstring> missing;       // expected names not found
};
ImportResult ImportArchive(const std::filesystem::path& archivePath, const ToolbarIconSet::Roots& roots,
                           const std::wstring& setName, const std::vector<std::wstring>& expectedNames,
                           std::atomic<bool>& cancel);
```
`expectedNames` are file names without extension (e.g. `ID_FILE_OPEN`); archive entries are matched as `<name>.ico`, ASCII case-insensitive. Never throws.

- [ ] **Step 1:** Create `vcpkg.json` at the repo root:

```json
{
  "name": "debugviewpp",
  "version-string": "0",
  "dependencies": [
    { "name": "libarchive", "default-features": false, "features": ["lzma"] }
  ],
  "builtin-baseline": "<commit sha of a recent microsoft/vcpkg master, to be filled by running `vcpkg x-update-baseline`>"
}
```
Obtain a real baseline with the vcpkg executable from the Visual Studio installation (`C:\Program Files\Microsoft Visual Studio\18\Enterprise\VC\vcpkg`) or a fresh clone; **do not invent a SHA**. If vcpkg cannot be run in this environment (network/Zscaler), stop Part B, record the blocker in `TODO.md`, and skip to the final report; Part A must still ship.

- [ ] **Step 2:** Configure with the toolchain: add `-DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake -DVCPKG_TARGET_TRIPLET=x64-windows-static` (first configure compiles zlib, liblzma, libarchive: measure the duration). Link `LibArchive::LibArchive` to `DebugViewppLib`.
- [ ] **Step 3:** Write the importer tests first (tiny ZIP/7z generated as byte arrays or built with libarchive's *writer* in the test itself — requires `archive_write_*`; if the vcpkg build lacks writers for 7z, store pre-built byte arrays), covering the cases listed in the spec "Tests" for part B. Run: fail (missing header).
- [ ] **Step 4:** Implement `ImportArchive` per spec "Algorithme": `archive_read_support_format_zip/7zip`, `archive_read_open_filename_w`, return-code table (`EOF/OK/WARN/RETRY/FAILED/FATAL`), skip `NULL` `archive_entry_pathname_w`, regular files only, base name only, size ≤ 1 MiB, 1000 entries max with early stop when all names found, encryption checks (`archive_entry_is_data_encrypted`, `archive_read_has_encrypted_entries`, message sniffing), ICO header `00 00 01 00`, temp dir `<root>\.import-<guid>` then `fs::rename` to `<root>\<setName>`, stale `.import-*` older than one day removed first, temp dir removed on error/cancel, `cancel` checked between entries, everything in `try/catch(...)`.
- [ ] **Step 5:** Run `DebugviewppTest.exe --run_test=IconSetImporterTest` until green; then the whole suite and the full build (`DebugViewConsole`, `Debugviewpp`, `DebugviewppTest` all link libarchive).
- [ ] **Step 6:** Update CI/build scripts and `CLAUDE.md` Build section (vcpkg toolchain, triplet, baseline note); record the libarchive version obtained.

### Task 6: `CIconSetNameDlg`

**Files:**
- Create: `application/DebugViewpp/IconSetNameDlg.h`, `application/DebugViewpp/IconSetNameDlg.cpp`
- Modify: `application/DebugViewpp/DebugView++.rc` (`IDD_ICONSETNAME` = 404 dialog), `application/DebugViewpp/resource.h` (`IDD_ICONSETNAME`, `IDC_ICONSET_NAME`, `IDC_ICONSET_MESSAGE`; `_APS_NEXT_RESOURCE_VALUE` 405, `_APS_NEXT_CONTROL_VALUE` stays above any new control ID), `application/DebugViewpp/CMakeLists.txt` (add the two files)

**Interfaces:**
- Produces: `class CIconSetNameDlg : public CDialogImpl<CIconSetNameDlg>` with `CIconSetNameDlg(std::wstring initialName, ToolbarIconSet::Roots roots)` and `const std::wstring& GetName() const;`, used via `DoModal(hWndParent)`.

- [ ] **Step 1:** Add the dialog template modeled on `IDD_RENAMEPROCESS` (caption "Add icon set"; LTEXT "Name:", EDITTEXT `IDC_ICONSET_NAME`, LTEXT `IDC_ICONSET_MESSAGE`, OK/Cancel).
- [ ] **Step 2:** Implement the class from the `WhatsNewDlg`/`FindDlg` pattern: `MSG_WM_INITDIALOG`, `MSG_WM_DESTROY`, `MSG_WM_ERASEBKGND`, `WM_CTLCOLOREDIT` and `WM_CTLCOLORSTATIC` (dark brush), `NOTIFY_CODE_HANDLER_EX(NM_CUSTOMDRAW, OnButtonCustomDraw)` for `IDOK`/`IDCANCEL`, `COMMAND_HANDLER_EX(IDC_ICONSET_NAME, EN_CHANGE, OnNameChanged)`, `COMMAND_ID_HANDLER_EX(IDOK/IDCANCEL)`. `OnNameChanged` calls `ValidateNewSetName`, sets the message ("Invalid name" / "This name already exists" / empty) and enables/disables OK. Call the theme refresh (brush, `Compat().SetTitleBarDark`, `ApplyToControl` for edit and buttons) in `OnInitDialog`.
- [ ] **Step 3:** Build; open the dialog from Task 8 and verify in light and dark themes.

### Task 8: Import wiring in `CMainFrame`

**Files:**
- Modify: `application/DebugViewpp/MainFrame.h`, `application/DebugViewpp/MainFrame.cpp`, `application/DebugViewpp/resource.h` (`WM_APP_ICONSET_IMPORTED` next to the other `WM_APP_*` ids — locate where `WM_APP_THEME_REFRESH` is defined)

- [ ] **Step 1:** In `OnInitMenuPopup` append, after the sets: a separator and `MF_STRING | grayed, ID_ICONSET_ADD_ARCHIVE, L"Add from archive..."`.
- [ ] **Step 2:** `COMMAND_ID_HANDLER_EX(ID_ICONSET_ADD_ARCHIVE, OnIconSetAddArchive)` and `MESSAGE_HANDLER(WM_APP_ICONSET_IMPORTED, OnIconSetImported)`, before the `WM_COMMAND` block.
- [ ] **Step 3:** `OnIconSetAddArchive`: `CFileDialog` filter `Icon set archives (*.zip;*.7z)\0*.zip;*.7z\0`; proposed name = file stem; while `ValidateNewSetName != Ok` open `CIconSetNameDlg` (cancel aborts); then start the worker: a `struct ImportJob { path archive; Roots roots; std::wstring name; std::vector<std::wstring> expected; std::atomic<bool> cancel{false}; HWND hwnd; }` held by `std::shared_ptr`, stored in `m_importJob` (so `OnDestroy` can set `cancel` without joining); `m_importing = true`; status-bar default pane text "Importing icon set..."; `std::thread([job]{ auto* r = new ImportOutcome{...}; try { r->result = ImportArchive(...); } catch (...) { r->result.error = L"unexpected error"; } if (!IsWindow(job->hwnd) || !PostMessageW(job->hwnd, WM_APP_ICONSET_IMPORTED, 0, (LPARAM)r)) delete r; }).detach();`.
- [ ] **Step 4:** `OnIconSetImported`: take ownership of the `ImportOutcome*` in a `unique_ptr`; `m_importing = false`; restore the status text; on `ok`: `ApplyIconSet(name)`, set `m_requestedIconSet`, `SaveIconSetSetting()`, show the success/partial message from the spec; on error: `MessageBox` with the English cause.
- [ ] **Step 5:** `OnDestroy`: if `m_importJob`, set its `cancel` to true; do **not** join.
- [ ] **Step 6:** Manual checks (spec "Manuel, partie B").

---

## Final verification (after all tasks)

- [ ] Full Release build succeeds; `DebugviewppTest.exe` green; `CobaltFusionTest.exe` green.
- [ ] `python utils\apply-clang-format.py application\DebugViewppLib\ToolbarIconSet.* /f` style check on new files only (do not reformat untouched files).
- [ ] Run `graphify update .` as required by `CLAUDE.md`.
- [ ] A fresh reviewer agent (model `sonnet`) reviews the whole diff against the spec.
- [ ] Final report to the user: what shipped, what was verified (and how), what was not (e.g. manual UI checks that could not be automated), whether part B shipped.

## Self-Review (spec coverage)

- Roots, duplicates, directories-only, ASCII names, 64 cap, path-length rule: Task 1. Menu split and Default item: Task 2. GDI ownership, `iBitmap` ordering, separators, fallback icons, safe `OnCreate`: Task 3. Pass-through `WM_INITMENUPOPUP`, handlers before `WM_COMMAND` block, single radio check, immediate persistence: Task 4. Version/changelog rules: Task 7. Importer, libarchive codes, encryption, limits, temp dirs, CI/vcpkg: Task 5. Name dialog: Task 6. Detached worker, shared state, cancellation on close, posting result: Task 8.
- Names used across tasks: `ToolbarIconSet::{Roots, NameCheck, IsValidSetName, ListSets, ResolveSetDir, ResolveIcon, ValidateNewSetName}`, `IconNameForCommand`, `m_builtinImages`, `m_customImages`, `m_requestedIconSet`, `m_appliedIconSet`, `m_iconSetMenu`, `m_menuIconSets`, `m_importing`, `ID_ICONSET_*`, `WM_APP_ICONSET_IMPORTED`.
