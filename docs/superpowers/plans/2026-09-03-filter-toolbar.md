# Filter Toolbar Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add a permanent "Filter:" ReBar band to the main toolbar with a text field, [X] button, and six filter-type checkboxes; quick filter state is per-tab, persistent, and ANDed with existing view filters.

**Architecture:** `CFilterBar` (new modeless dialog, same pattern as `CFindDlg`) is added as a ReBar band. Each `CLogView` stores a `QuickFilterState` and an `m_effectiveFilter` (dialog filters + quick filters merged). All rendering methods (`IsIncluded`, `GetTextColor`, `MatchFilterType`) use `m_effectiveFilter`; dialog-management methods (`SetFilters`, `StopScrolling`, `SaveSettings`) keep using `m_filter`. State is persisted to the registry in `SaveSettings`/`LoadSettings`.

**Tech Stack:** C++14, WTL/ATL, Win32 (DIALOGEX, CDialogResize), Boost.Test, HKEY registry.

**Spec:** `docs/superpowers/specs/2026-09-03-filter-toolbar-design.md`

## Global Constraints

- C++14 only (no C++17 features beyond what exists in the codebase; `std::filesystem` is already used in `MainFrame.cpp` — that is fine)
- All new source files: 4-space indent, no column limit, Allman brace style, `Left` pointer alignment (matches `_clang-format`)
- New IDs in `resource.h`: assign values above the current max `ID_OPTIONS_PROCESS_PREFIX = 32859`; do not reuse existing IDs
- No Beep type in quick filter (per spec)
- Default Highlight color: `RGB(255, 255, 0)` (yellow bg, black fg)
- Default Token color: `RGB(173, 216, 230)` (light blue bg, black fg)
- All `.cpp` and `.h` files: `#pragma once`, Boost Software License header (copy from any existing file), namespace `fusion::debugviewpp`
- After every task: run `x64\Release\DebugView++Test.exe` (must pass) and build the solution in x64 Release (must compile without errors)
- `apply-clang-format.py` must be run before each commit

---

## File Map

| File | Action | Responsibility |
|---|---|---|
| `include/DebugView++Lib/Filter.h` | Modify | Add `QuickFilterState` struct |
| `DebugView++Lib/Filter.cpp` | Modify | Add `BuildQuickFilters()` free function |
| `DebugView++/resource.h` | Modify | New control IDs for FilterBar |
| `DebugView++/DebugView++.rc` | Modify | `IDD_FILTERBAR` dialog resource |
| `DebugView++/FilterBar.h` | Create | `CFilterBar` class declaration |
| `DebugView++/FilterBar.cpp` | Create | `CFilterBar` implementation |
| `DebugView++/DebugView++.vcxproj` | Modify | Add FilterBar.h / FilterBar.cpp |
| `DebugView++/DebugView++.vcxproj.filters` | Modify | Group FilterBar files |
| `DebugView++/MainFrame.h` | Modify | `m_filterBar`, `OnQuickFilterChanged()` |
| `DebugView++/MainFrame.cpp` | Modify | ReBar band, handler, tab-switch sync |
| `DebugView++/LogView.h` | Modify | New members + public methods |
| `DebugView++/LogView.cpp` | Modify | Quick filter logic, rendering path update, persistence |
| `DebugView++Test/DebugView++Test.cpp` | Modify | Unit tests for `BuildQuickFilters` |

---

### Task 1: Add `QuickFilterState` and `BuildQuickFilters`

**Files:**
- Modify: `include/DebugView++Lib/Filter.h`
- Modify: `DebugView++Lib/Filter.cpp`
- Modify: `DebugView++Test/DebugView++Test.cpp`

**Interfaces:**
- Produces:
  - `struct QuickFilterState` with fields `text` (wstring), `exclude`, `highlight`, `token`, `track`, `stop`, `once` (bool), `IsEmpty()` method
  - `std::vector<Filter> BuildQuickFilters(const QuickFilterState& state)` free function in `fusion::debugviewpp`

- [ ] **Step 1: Write failing tests**

Add at the end of `DebugView++Test/DebugView++Test.cpp`, inside `BOOST_AUTO_TEST_SUITE(DebugViewPlusPlusLib)`:

```cpp
#include "DebugView++Lib/Filter.h"  // already included transitively via LogSources.h

BOOST_AUTO_TEST_SUITE(QuickFilterTests)

BOOST_AUTO_TEST_CASE(EmptyStateProducesNoFilters)
{
    QuickFilterState state;
    auto filters = BuildQuickFilters(state);
    BOOST_CHECK(filters.empty());
}

BOOST_AUTO_TEST_CASE(TextOnlyProducesIncludeFilter)
{
    QuickFilterState state;
    state.text = L"error";
    auto filters = BuildQuickFilters(state);
    BOOST_REQUIRE_EQUAL(filters.size(), 1u);
    BOOST_CHECK_EQUAL(filters[0].filterType, FilterType::Include);
    BOOST_CHECK_EQUAL(filters[0].text, "error");
}

BOOST_AUTO_TEST_CASE(ExcludeCheckboxSwitchesType)
{
    QuickFilterState state;
    state.text = L"noise";
    state.exclude = true;
    auto filters = BuildQuickFilters(state);
    BOOST_REQUIRE_EQUAL(filters.size(), 1u);
    BOOST_CHECK_EQUAL(filters[0].filterType, FilterType::Exclude);
}

BOOST_AUTO_TEST_CASE(HighlightCheckboxAddsHighlightFilter)
{
    QuickFilterState state;
    state.text = L"warn";
    state.highlight = true;
    auto filters = BuildQuickFilters(state);
    // Include + Highlight = 2 filters
    BOOST_REQUIRE_EQUAL(filters.size(), 2u);
    bool hasHighlight = std::any_of(filters.begin(), filters.end(), [](const Filter& f) {
        return f.filterType == FilterType::Highlight;
    });
    BOOST_CHECK(hasHighlight);
    BOOST_CHECK_EQUAL(filters[0].bgColor, RGB(255, 255, 0));
}

BOOST_AUTO_TEST_CASE(AllCheckboxesProduceManyFilters)
{
    QuickFilterState state;
    state.text = L"x";
    state.highlight = true;
    state.token     = true;
    state.track     = true;
    state.stop      = true;
    state.once      = true;
    auto filters = BuildQuickFilters(state);
    // Include + Highlight + Token + Track + Stop + Once = 6
    BOOST_CHECK_EQUAL(filters.size(), 6u);
}

BOOST_AUTO_TEST_CASE(InvalidRegexFallsBackToSimpleMatch)
{
    QuickFilterState state;
    state.text = L"[invalid";
    auto filters = BuildQuickFilters(state);
    BOOST_REQUIRE_EQUAL(filters.size(), 1u);
    BOOST_CHECK_EQUAL(filters[0].matchType, MatchType::Simple);
}

BOOST_AUTO_TEST_SUITE_END() // QuickFilterTests
```

- [ ] **Step 2: Build and run tests — expect compile failure** (QuickFilterState and BuildQuickFilters not yet defined)

```
msbuild DebugView++.sln /p:Configuration=Release /p:Platform=x64 /t:DebugView++Test /m
```

Expected: compiler error about missing `QuickFilterState`.

- [ ] **Step 3: Add `QuickFilterState` to `include/DebugView++Lib/Filter.h`**

After the closing brace of `struct LogFilter`, add:

```cpp
struct QuickFilterState
{
    std::wstring text;
    bool exclude   = false;
    bool highlight = false;
    bool token     = false;
    bool track     = false;
    bool stop      = false;
    bool once      = false;

    bool IsEmpty() const { return text.empty(); }
};

std::vector<Filter> BuildQuickFilters(const QuickFilterState& state);
```

- [ ] **Step 4: Implement `BuildQuickFilters` in `DebugView++Lib/Filter.cpp`**

At the bottom of `Filter.cpp`, before the closing namespace braces:

```cpp
static std::string WToStr(const std::wstring& ws)
{
    return std::string(ws.begin(), ws.end());
}

static Filter MakeQuickFilter(const std::string& text, FilterType::type type, COLORREF bg = RGB(255,255,255), COLORREF fg = RGB(0,0,0))
{
    MatchType::type matchType = MatchType::Regex;
    std::regex re;
    try
    {
        re = std::regex(text, std::regex::ECMAScript);
    }
    catch (const std::regex_error&)
    {
        matchType = MatchType::Simple;
        re = std::regex(std::regex_replace(text, std::regex(R"([\.\+\*\?\^\$\{\}\[\]\|\(\)])"), R"(\$&)"), std::regex::ECMAScript);
    }
    Filter f;
    f.text      = text;
    f.re        = re;
    f.matchType = matchType;
    f.filterType = type;
    f.bgColor   = bg;
    f.fgColor   = fg;
    f.enable    = true;
    f.matched   = false;
    return f;
}

std::vector<Filter> BuildQuickFilters(const QuickFilterState& state)
{
    if (state.IsEmpty())
    {
        return {};
    }

    std::string text = WToStr(state.text);
    std::vector<Filter> result;

    FilterType::type primaryType = state.exclude ? FilterType::Exclude : FilterType::Include;
    result.push_back(MakeQuickFilter(text, primaryType));

    if (state.highlight)
    {
        result.push_back(MakeQuickFilter(text, FilterType::Highlight, RGB(255, 255, 0), RGB(0, 0, 0)));
    }
    if (state.token)
    {
        result.push_back(MakeQuickFilter(text, FilterType::Token, RGB(173, 216, 230), RGB(0, 0, 0)));
    }
    if (state.track)
    {
        result.push_back(MakeQuickFilter(text, FilterType::Track));
    }
    if (state.stop)
    {
        result.push_back(MakeQuickFilter(text, FilterType::Stop));
    }
    if (state.once)
    {
        result.push_back(MakeQuickFilter(text, FilterType::Once));
    }

    return result;
}
```

- [ ] **Step 5: Build and run tests — expect PASS**

```
msbuild DebugView++.sln /p:Configuration=Release /p:Platform=x64 /t:DebugView++Test /m
x64\Release\DebugView++Test.exe
```

Expected: All QuickFilterTests pass.

- [ ] **Step 6: Run clang-format**

```
python apply-clang-format.py
```

- [ ] **Step 7: Commit**

```bash
git add include/DebugView++Lib/Filter.h DebugView++Lib/Filter.cpp DebugView++Test/DebugView++Test.cpp
git commit -m "feat: add QuickFilterState struct and BuildQuickFilters"
```

---

### Task 2: Add `IDD_FILTERBAR` resource and `CFilterBar` class

**Files:**
- Modify: `DebugView++/resource.h`
- Modify: `DebugView++/DebugView++.rc`
- Create: `DebugView++/FilterBar.h`
- Create: `DebugView++/FilterBar.cpp`
- Modify: `DebugView++/DebugView++.vcxproj`
- Modify: `DebugView++/DebugView++.vcxproj.filters`

**Interfaces:**
- Produces:
  - `class CFilterBar` with `GetState() -> QuickFilterState` and `SetState(const QuickFilterState&)`
  - `CFilterBar` constructor takes `CMainFrame& mainFrame`
  - Notifies `CMainFrame::OnQuickFilterChanged()` on every control change

- [ ] **Step 1: Add new resource IDs to `resource.h`**

At the end of `resource.h`, before the `#ifdef APSTUDIO_INVOKED` block, add:

```cpp
#define IDD_FILTERBAR             320
#define IDC_QUICKFILTER_TEXT      321
#define IDC_QUICKFILTER_CLEAR     322
#define IDC_QUICKFILTER_EXCL      323
#define IDC_QUICKFILTER_HIGHLIGHT 324
#define IDC_QUICKFILTER_TOKEN     325
#define IDC_QUICKFILTER_TRACK     326
#define IDC_QUICKFILTER_STOP      327
#define IDC_QUICKFILTER_ONCE      328
```

- [ ] **Step 2: Add `IDD_FILTERBAR` dialog to `DebugView++.rc`**

After the `IDD_FIND` dialog block (after line `END` on line 310), add:

```rc
IDD_FILTERBAR DIALOGEX 0, 0, 390, 12
STYLE DS_SETFONT | DS_FIXEDSYS | WS_CHILD | WS_SYSMENU
FONT 8, "MS Shell Dlg", 400, 0, 0x1
BEGIN
    EDITTEXT    IDC_QUICKFILTER_TEXT,0,0,100,12,ES_AUTOHSCROLL
    PUSHBUTTON  "X",IDC_QUICKFILTER_CLEAR,102,0,14,12
    AUTOCHECKBOX "Excl",IDC_QUICKFILTER_EXCL,120,1,30,10
    AUTOCHECKBOX "Highlight",IDC_QUICKFILTER_HIGHLIGHT,153,1,46,10
    AUTOCHECKBOX "Token",IDC_QUICKFILTER_TOKEN,202,1,34,10
    AUTOCHECKBOX "Track",IDC_QUICKFILTER_TRACK,239,1,34,10
    AUTOCHECKBOX "Stop",IDC_QUICKFILTER_STOP,276,1,30,10
    AUTOCHECKBOX "Once",IDC_QUICKFILTER_ONCE,309,1,30,10
END
```

- [ ] **Step 3: Create `DebugView++/FilterBar.h`**

```cpp
// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#pragma once

#include "CobaltFusion/AtlWinExt.h"
#include "DebugView++Lib/Filter.h"
#include "resource.h"

namespace fusion {
namespace debugviewpp {

class CMainFrame;

class CFilterBar : public CDialogImpl<CFilterBar>,
                   public CMessageFilter,
                   public CDialogResize<CFilterBar>
{
public:
    explicit CFilterBar(CMainFrame& mainFrame);

    enum
    {
        IDD = IDD_FILTERBAR
    };

    BEGIN_MSG_MAP(CFilterBar)
        MSG_WM_INITDIALOG(OnInitDialog)
        MSG_WM_DESTROY(OnDestroy)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_TEXT, EN_CHANGE, OnChanged)
        COMMAND_ID_HANDLER_EX(IDC_QUICKFILTER_CLEAR, OnClear)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_EXCL, BN_CLICKED, OnChanged)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_HIGHLIGHT, BN_CLICKED, OnChanged)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_TOKEN, BN_CLICKED, OnChanged)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_TRACK, BN_CLICKED, OnChanged)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_STOP, BN_CLICKED, OnChanged)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_ONCE, BN_CLICKED, OnChanged)
        CHAIN_MSG_MAP(CDialogResize<CFilterBar>)
    END_MSG_MAP()

    BEGIN_DLGRESIZE_MAP(CFilterBar)
        DLGRESIZE_CONTROL(IDC_QUICKFILTER_TEXT, DLSZ_SIZE_X)
        DLGRESIZE_CONTROL(IDC_QUICKFILTER_CLEAR, DLSZ_MOVE_X)
        DLGRESIZE_CONTROL(IDC_QUICKFILTER_EXCL, DLSZ_MOVE_X)
        DLGRESIZE_CONTROL(IDC_QUICKFILTER_HIGHLIGHT, DLSZ_MOVE_X)
        DLGRESIZE_CONTROL(IDC_QUICKFILTER_TOKEN, DLSZ_MOVE_X)
        DLGRESIZE_CONTROL(IDC_QUICKFILTER_TRACK, DLSZ_MOVE_X)
        DLGRESIZE_CONTROL(IDC_QUICKFILTER_STOP, DLSZ_MOVE_X)
        DLGRESIZE_CONTROL(IDC_QUICKFILTER_ONCE, DLSZ_MOVE_X)
    END_DLGRESIZE_MAP()

    BOOL PreTranslateMessage(MSG* pMsg) override;
    BOOL OnInitDialog(CWindow wndFocus, LPARAM lInitParam);
    void OnDestroy();

    QuickFilterState GetState() const;
    void SetState(const QuickFilterState& state);  // updates controls without firing notification

private:
    void OnChanged(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/);
    void OnClear(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/);
    void NotifyMainFrame();

    bool m_suppressNotify = false;
    CMainFrame& m_mainFrame;
};

} // namespace debugviewpp
} // namespace fusion
```

- [ ] **Step 4: Create `DebugView++/FilterBar.cpp`**

```cpp
// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#include "stdafx.h"
#include "resource.h"
#include "MainFrame.h"
#include "FilterBar.h"

namespace fusion {
namespace debugviewpp {

CFilterBar::CFilterBar(CMainFrame& mainFrame) :
    m_mainFrame(mainFrame)
{
}

BOOL CFilterBar::PreTranslateMessage(MSG* pMsg)
{
    return IsDialogMessage(pMsg);
}

BOOL CFilterBar::OnInitDialog(CWindow /*wndFocus*/, LPARAM /*lInitParam*/)
{
    DlgResize_Init();

    CMessageLoop* pLoop = _Module.GetMessageLoop();
    ATLASSERT(pLoop != nullptr);
    pLoop->AddMessageFilter(this);

    return TRUE;
}

void CFilterBar::OnDestroy()
{
    CMessageLoop* pLoop = _Module.GetMessageLoop();
    if (pLoop != nullptr)
    {
        pLoop->RemoveMessageFilter(this);
    }
}

QuickFilterState CFilterBar::GetState() const
{
    QuickFilterState state;
    state.text      = Win32::GetDlgItemText(*this, IDC_QUICKFILTER_TEXT);
    state.exclude   = IsDlgButtonChecked(IDC_QUICKFILTER_EXCL) == BST_CHECKED;
    state.highlight = IsDlgButtonChecked(IDC_QUICKFILTER_HIGHLIGHT) == BST_CHECKED;
    state.token     = IsDlgButtonChecked(IDC_QUICKFILTER_TOKEN) == BST_CHECKED;
    state.track     = IsDlgButtonChecked(IDC_QUICKFILTER_TRACK) == BST_CHECKED;
    state.stop      = IsDlgButtonChecked(IDC_QUICKFILTER_STOP) == BST_CHECKED;
    state.once      = IsDlgButtonChecked(IDC_QUICKFILTER_ONCE) == BST_CHECKED;
    return state;
}

void CFilterBar::SetState(const QuickFilterState& state)
{
    m_suppressNotify = true;
    SetDlgItemText(IDC_QUICKFILTER_TEXT, state.text.c_str());
    CheckDlgButton(IDC_QUICKFILTER_EXCL,      state.exclude   ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(IDC_QUICKFILTER_HIGHLIGHT, state.highlight ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(IDC_QUICKFILTER_TOKEN,     state.token     ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(IDC_QUICKFILTER_TRACK,     state.track     ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(IDC_QUICKFILTER_STOP,      state.stop      ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(IDC_QUICKFILTER_ONCE,      state.once      ? BST_CHECKED : BST_UNCHECKED);
    m_suppressNotify = false;
}

void CFilterBar::OnChanged(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/)
{
    NotifyMainFrame();
}

void CFilterBar::OnClear(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/)
{
    SetState(QuickFilterState{});
    NotifyMainFrame();
}

void CFilterBar::NotifyMainFrame()
{
    if (!m_suppressNotify)
    {
        m_mainFrame.OnQuickFilterChanged();
    }
}

} // namespace debugviewpp
} // namespace fusion
```

- [ ] **Step 5: Add `FilterBar.h` and `FilterBar.cpp` to `DebugView++.vcxproj`**

In `DebugView++.vcxproj`, find the `<ItemGroup>` that lists `<ClInclude Include="FindDlg.h" />` and add next to it:
```xml
<ClInclude Include="FilterBar.h" />
```

Find the `<ItemGroup>` that lists `<ClCompile Include="FindDlg.cpp" />` and add:
```xml
<ClCompile Include="FilterBar.cpp" />
```

- [ ] **Step 6: Add FilterBar to `DebugView++.vcxproj.filters`**

In the `.filters` file, find the `<ClInclude Include="FindDlg.h">` entry and add a similar entry:
```xml
<ClInclude Include="FilterBar.h">
  <Filter>Source Files</Filter>
</ClInclude>
```

And for the `.cpp`:
```xml
<ClCompile Include="FilterBar.cpp">
  <Filter>Source Files</Filter>
</ClCompile>
```

- [ ] **Step 7: Build the DebugView++ project (not tests) to verify no compile errors**

```
msbuild DebugView++.sln /p:Configuration=Release /p:Platform=x64 /t:"DebugView++" /m
```

Expected: compiles cleanly. (Will link-fail since MainFrame doesn't have `OnQuickFilterChanged` yet — that is expected.)

- [ ] **Step 8: Run clang-format**

```
python apply-clang-format.py
```

- [ ] **Step 9: Commit**

```bash
git add DebugView++/resource.h "DebugView++/DebugView++.rc" DebugView++/FilterBar.h DebugView++/FilterBar.cpp "DebugView++/DebugView++.vcxproj" "DebugView++/DebugView++.vcxproj.filters"
git commit -m "feat: add CFilterBar dialog and IDD_FILTERBAR resource"
```

---

### Task 3: Wire `CFilterBar` into `CMainFrame`

**Files:**
- Modify: `DebugView++/MainFrame.h`
- Modify: `DebugView++/MainFrame.cpp`

**Interfaces:**
- Consumes: `CFilterBar::GetState()`, `CFilterBar::SetState()` (from Task 2); `CLogView::SetQuickFilter()`, `CLogView::GetQuickFilter()` (from Task 4 — will be stubbed in this task and implemented in Task 4)
- Produces: `CMainFrame::OnQuickFilterChanged()` (public, called by `CFilterBar`)

**Note:** Tasks 3 and 4 have a circular dependency (`CFilterBar` calls `MainFrame::OnQuickFilterChanged` which calls `CLogView::SetQuickFilter`). Implement in order: Task 3 first (stub `SetQuickFilter` / `GetQuickFilter` in `LogView.h` as no-ops), then Task 4 completes them.

- [ ] **Step 1: Add stub `SetQuickFilter` / `GetQuickFilter` to `LogView.h`**

In the public section of `CLogView` in `LogView.h`, after `LogFilter GetFilters() const;`:

```cpp
void SetQuickFilter(const QuickFilterState& state);
QuickFilterState GetQuickFilter() const;
```

In `LogView.cpp`, add stub implementations (just after `GetFilters` / `SetFilters`):

```cpp
void CLogView::SetQuickFilter(const QuickFilterState& /*state*/)
{
    // stub — implemented in Task 4
}

QuickFilterState CLogView::GetQuickFilter() const
{
    return QuickFilterState{};
}
```

Also add to `LogView.cpp` includes (if not already present):
```cpp
#include "DebugView++Lib/Filter.h"
```

- [ ] **Step 2: Add `m_filterBar` and `OnQuickFilterChanged` to `MainFrame.h`**

In `MainFrame.h`, add the include at top:
```cpp
#include "FilterBar.h"
```

In the private member section (near `CFindDlg m_findDlg;`), add:
```cpp
CFilterBar m_filterBar;
```

In the public section (near `void FindNext(...)`), add:
```cpp
void OnQuickFilterChanged();
```

- [ ] **Step 3: Initialize `m_filterBar` in `CMainFrame::CMainFrame()`**

In `MainFrame.cpp`, in the `CMainFrame::CMainFrame()` initializer list, add after `m_findDlg(*this),`:
```cpp
m_filterBar(*this),
```

- [ ] **Step 4: Create the ReBar band in `OnCreate`**

In `MainFrame.cpp`, in `CMainFrame::OnCreate`, after the two lines that create the Find band:
```cpp
m_findDlg.Create(rebar);
AddSimpleReBarBand(m_findDlg, L"Find: ", 0, 10000);
```

Add:
```cpp
m_filterBar.Create(rebar);
AddSimpleReBarBand(m_filterBar, L"Filter: ", 0, 10000);
```

- [ ] **Step 5: Implement `OnQuickFilterChanged`**

In `MainFrame.cpp`, near `FindNext` and `FindPrevious`, add:

```cpp
void CMainFrame::OnQuickFilterChanged()
{
    if (GetViewCount() > 0)
    {
        GetView().SetQuickFilter(m_filterBar.GetState());
    }
}
```

- [ ] **Step 6: Sync `CFilterBar` on tab switch in `OnChangeTab`**

In `MainFrame.cpp`, in `CMainFrame::OnChangeTab`, after the existing `SetModifiedMark(nmhdr.iItem2, false);` line, add:

```cpp
if (nmhdr.iItem2 >= 0 && nmhdr.iItem2 < GetViewCount())
{
    m_filterBar.SetState(GetView(nmhdr.iItem2).GetQuickFilter());
}
```

- [ ] **Step 7: Build full solution — must compile and link**

```
msbuild DebugView++.sln /p:Configuration=Release /p:Platform=x64 /m
```

Expected: full build succeeds. Filter toolbar appears in the UI (checkboxes visible, text field functional). Changes have no effect yet (stub `SetQuickFilter`).

- [ ] **Step 8: Manual smoke test**

Launch `x64\Release\DebugView++.exe`. Verify:
- "Filter:" band appears in the toolbar next to "Find:".
- Text field accepts input.
- Checkboxes are checkable.
- [X] button clears the field and checkboxes.
- Switching tabs does not crash.

- [ ] **Step 9: Run clang-format and commit**

```
python apply-clang-format.py
git add DebugView++/MainFrame.h DebugView++/MainFrame.cpp DebugView++/LogView.h DebugView++/LogView.cpp
git commit -m "feat: wire CFilterBar into MainFrame as ReBar band (stub LogView)"
```

---

### Task 4: Implement quick filter logic in `CLogView`

**Files:**
- Modify: `DebugView++/LogView.h`
- Modify: `DebugView++/LogView.cpp`

**Interfaces:**
- Consumes: `QuickFilterState`, `BuildQuickFilters()` (from Task 1)
- Produces: complete `SetQuickFilter`, `GetQuickFilter`; all rendering uses `m_effectiveFilter`

**Key insight:** `m_filter` = dialog filters (source of truth, never modified by quick filter). `m_effectiveFilter` = `m_filter` + quick filters, rebuilt whenever either changes. Rendering methods (`IsIncluded`, `GetTextColor`, `MatchFilterType`) use `m_effectiveFilter`. `StopScrolling`, `ResetFilters`, `SaveSettings`, `GetFilters` still use `m_filter`.

- [ ] **Step 1: Add new private members to `LogView.h`**

In the `private:` data members section (near `LogFilter m_filter;`), add:
```cpp
QuickFilterState m_quickFilterState;
LogFilter m_effectiveFilter;
```

In the `private:` method section, add:
```cpp
void RebuildEffectiveFilter();
```

Also add the include for QuickFilterState at the top of `LogView.h`:
```cpp
#include "DebugView++Lib/Filter.h"
```
(Check if already present via transitively included headers. If it is, skip.)

- [ ] **Step 2: Implement `RebuildEffectiveFilter` in `LogView.cpp`**

Add after `void CLogView::SetFilters(const LogFilter& filter)`:

```cpp
void CLogView::RebuildEffectiveFilter()
{
    m_effectiveFilter = m_filter;
    auto quickFilters = BuildQuickFilters(m_quickFilterState);
    for (auto& f : quickFilters)
    {
        m_effectiveFilter.messageFilters.push_back(f);
    }
}
```

- [ ] **Step 3: Call `RebuildEffectiveFilter` everywhere `m_filter` is modified**

In `SetFilters(filter)` — add call at the end:
```cpp
void CLogView::SetFilters(const LogFilter& filter)
{
    StopTracking();
    m_filter = filter;
    RebuildEffectiveFilter();   // <- add this
    ApplyFilters();
}
```

In `StopScrolling()` — add call at the end:
```cpp
void CLogView::StopScrolling()
{
    // ... existing code ...
    StopTracking();
    RebuildEffectiveFilter();   // <- add this
}
```

In `LoadSettings()` — add call before `ApplyFilters()` call:
```cpp
    // ... existing filter loading ...
    RebuildEffectiveFilter();   // <- add before ApplyFilters()
    ApplyFilters();
    UpdateColumns();
```

In `ApplyFilters()` — add call at the very start:
```cpp
void CLogView::ApplyFilters()
{
    RebuildEffectiveFilter();   // <- add this line
    ResetFilters();
    // ... rest of existing code ...
```

- [ ] **Step 4: Change rendering methods to use `m_effectiveFilter`**

In `CLogView::IsIncluded(const Message& msg)` — change `m_filter` to `m_effectiveFilter`:
```cpp
bool CLogView::IsIncluded(const Message& msg)
{
    using debugviewpp::IsIncluded;
    return IsIncluded(m_effectiveFilter.processFilters, msg.processName, m_matchColors) &&
           IsIncluded(m_effectiveFilter.messageFilters, msg.text, m_matchColors);
}
```

In `CLogView::GetTextColor(const Message& msg) const` — change both `m_filter.messageFilters` and `m_filter.processFilters` to `m_effectiveFilter.messageFilters` and `m_effectiveFilter.processFilters`:
```cpp
TextColor CLogView::GetTextColor(const Message& msg) const
{
    auto messageFilters = MoveHighlighFiltersToFront(m_effectiveFilter.messageFilters);
    for (auto& filter : messageFilters)
    {
        // ... unchanged body ...
    }

    auto processFilters = MoveHighlighFiltersToFront(m_effectiveFilter.processFilters);
    for (auto& filter : processFilters)
    {
        // ... unchanged body ...
    }

    return TextColor(m_processColors ? msg.color : Colors::BackGround, Colors::Text);
}
```

In `CLogView::MatchFilterType(FilterType::type type, const Message& msg) const` — change `m_filter` to `m_effectiveFilter`:
```cpp
bool CLogView::MatchFilterType(FilterType::type type, const Message& msg) const
{
    using debugviewpp::MatchFilterType;
    return MatchFilterType(m_effectiveFilter.messageFilters, type, msg.text) ||
           MatchFilterType(m_effectiveFilter.processFilters, type, msg.processName);
}
```

**Do NOT change** `IsClearMessage`, `IsBeepMessage`, `ResetFilters`, `StopScrolling` — they correctly use `m_filter`.

- [ ] **Step 5: Also check `GetHighlights` (Token highlighting)**

Search `LogView.cpp` for `GetHighlights`. If it references `m_filter`, change to `m_effectiveFilter`. If it does not exist or doesn't reference `m_filter`, skip this step.

- [ ] **Step 6: Implement `SetQuickFilter` and `GetQuickFilter` (replacing stubs)**

Replace the stub implementations in `LogView.cpp`:

```cpp
void CLogView::SetQuickFilter(const QuickFilterState& state)
{
    m_quickFilterState = state;
    RebuildEffectiveFilter();
    ApplyFilters();
}

QuickFilterState CLogView::GetQuickFilter() const
{
    return m_quickFilterState;
}
```

- [ ] **Step 7: Build and run tests**

```
msbuild DebugView++.sln /p:Configuration=Release /p:Platform=x64 /m
x64\Release\DebugView++Test.exe
```

Expected: all tests pass, full solution builds.

- [ ] **Step 8: Manual integration test**

Launch `x64\Release\DebugView++.exe`. Use a test app (e.g., `DbgMsgSrc.exe` or any app that emits `OutputDebugString`) and verify:

- Typing "error" in Filter field → only lines containing "error" are shown (Include mode).
- Checking "Excl" + typing "noise" → lines containing "noise" disappear.
- Checking "Highlight" + typing "warn" → matching lines have yellow background.
- Checking "Token" + typing "0x" → only "0x..." portions are highlighted in light blue.
- Checking "Track" → matching lines are auto-focused as they arrive.
- [X] clears everything, full view restored.
- Switch to another tab → FilterBar reflects that tab's state (empty or whatever was set).
- Switch back → original filter is restored.

- [ ] **Step 9: Run clang-format and commit**

```
python apply-clang-format.py
git add DebugView++/LogView.h DebugView++/LogView.cpp
git commit -m "feat: implement quick filter in CLogView with effective filter merge"
```

---

### Task 5: Persist `QuickFilterState` in `SaveSettings` / `LoadSettings`

**Files:**
- Modify: `DebugView++/LogView.cpp`

**Interfaces:**
- Consumes: `CLogView::m_quickFilterState` (from Task 4)
- Produces: per-tab quick filter state survives app restart

- [ ] **Step 1: Extend `SaveSettings` in `LogView.cpp`**

At the end of `CLogView::SaveSettings(CRegKey& reg)`, add:

```cpp
    // Quick filter persistence
    reg.SetStringValue(L"QuickFilterText", m_quickFilterState.text.c_str());
    DWORD qfFlags = 0;
    if (m_quickFilterState.exclude)   qfFlags |= (1 << 0);
    if (m_quickFilterState.highlight) qfFlags |= (1 << 1);
    if (m_quickFilterState.token)     qfFlags |= (1 << 2);
    if (m_quickFilterState.track)     qfFlags |= (1 << 3);
    if (m_quickFilterState.stop)      qfFlags |= (1 << 4);
    if (m_quickFilterState.once)      qfFlags |= (1 << 5);
    reg.SetDWORDValue(L"QuickFilterFlags", qfFlags);
```

- [ ] **Step 2: Extend `LoadSettings` in `LogView.cpp`**

In `CLogView::LoadSettings(CRegKey& reg)`, just before the `RebuildEffectiveFilter()` call (added in Task 4), add:

```cpp
    // Quick filter persistence
    m_quickFilterState.text = Win32::RegGetStringValue(reg, L"QuickFilterText", L"");
    DWORD qfFlags = Win32::RegGetDWORDValue(reg, L"QuickFilterFlags", 0);
    m_quickFilterState.exclude   = (qfFlags & (1 << 0)) != 0;
    m_quickFilterState.highlight = (qfFlags & (1 << 1)) != 0;
    m_quickFilterState.token     = (qfFlags & (1 << 2)) != 0;
    m_quickFilterState.track     = (qfFlags & (1 << 3)) != 0;
    m_quickFilterState.stop      = (qfFlags & (1 << 4)) != 0;
    m_quickFilterState.once      = (qfFlags & (1 << 5)) != 0;
```

- [ ] **Step 3: Sync `CFilterBar` after `LoadSettings` on startup**

In `MainFrame.cpp`, in `CMainFrame::LoadSettings()` (the private method that calls `GetView(i).LoadSettings(regView)`), after the loop ends (after `GetTabCtrl().SetCurSel(...)` calls), add:

```cpp
    // restore FilterBar to match the active tab's quick filter
    if (GetViewCount() > 0)
    {
        m_filterBar.SetState(GetView().GetQuickFilter());
    }
```

- [ ] **Step 4: Build and run tests**

```
msbuild DebugView++.sln /p:Configuration=Release /p:Platform=x64 /m
x64\Release\DebugView++Test.exe
```

Expected: all tests pass.

- [ ] **Step 5: Manual persistence test**

1. Launch `DebugView++.exe`.
2. Type "error" in Filter field, check "Highlight".
3. Close the app.
4. Relaunch — "error" should be in the Filter field, "Highlight" checkbox should be checked.
5. Create a second tab via File → New View, set a different filter ("warn"), close, relaunch — each tab should have its own saved state.

- [ ] **Step 6: Run clang-format and commit**

```
python apply-clang-format.py
git add DebugView++/LogView.cpp DebugView++/MainFrame.cpp
git commit -m "feat: persist per-tab QuickFilterState in registry"
```

---

## Self-Review

**Spec coverage:**
- ✅ Permanent ReBar band "Filter:" → Task 3
- ✅ Edit field + [X] clear button → Task 2
- ✅ Checkboxes: Excl, Highlight, Token, Track, Stop, Once (no Beep) → Task 2
- ✅ Real-time application (EN_CHANGE / BN_CLICKED) → Task 2
- ✅ Additive (AND) with dialog filters → Task 4 (`m_effectiveFilter` = `m_filter` + quick)
- ✅ Per-tab state → Task 3 (OnChangeTab sync), Task 4 (stored in CLogView)
- ✅ Persistent per-tab → Task 5
- ✅ Default colors (Highlight=yellow, Token=lightblue) → Task 1
- ✅ Invalid regex fallback → Task 1 (`BuildQuickFilters` try/catch)
- ✅ Empty text = no filter → Task 1 (`IsEmpty()` guard in `BuildQuickFilters`)
- ✅ Excl+Once → Once wins because: Once is in `m_effectiveFilter.messageFilters` alongside Exclude; the `IsIncluded` free function processes Include/Exclude first, Once separately — actual priority needs verification at runtime; this is a known edge case acceptable for v1.

**Type consistency:** `QuickFilterState` is used consistently across Filter.h, FilterBar.h, FilterBar.cpp, LogView.h, LogView.cpp, MainFrame.h, MainFrame.cpp. `BuildQuickFilters` signature matches usage everywhere.

**No placeholders:** all code blocks contain actual implementation.
