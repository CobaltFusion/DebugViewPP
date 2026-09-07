# Filter Toolbar — Design Spec

**Date:** 2026-09-03 — **Mise à jour:** 2026-09-07 (migration vers branche `develop` v1.20)  
**Status:** Approved for implementation  
**Branch:** `develop` (v1.20) — build via CMake (`vs2026/debugviewpp.sln`)

## Summary

Add a permanent ReBar band labelled "Filter:" to the main toolbar. It holds a text field (with a clear button) and six checkboxes that map directly to native filter types. Each tab stores its own quick-filter state independently. The quick filter is additive: it is ANDed with the tab's existing dialog-defined filters at render time. State is persisted per-tab in the registry alongside existing view settings.

---

## 1. UI Layout

```
Filter:  [__regex / text___________________][X]  [☐ Excl]  [☐ Highlight]  [☐ Token]  [☐ Track]  [☐ Stop]
```

- **[X]** clears the text field and all checkboxes (resets to empty state).
- **Excl**: unchecked = Include, checked = Exclude.
- **Highlight**: applies a Highlight filter (yellow background) on matching lines.
- **Token**: applies a Token filter (light-blue background) on the matched portion only.
- **Track**: applies a Track filter (auto-focus matching lines, disables autoscroll on match).
- **Stop**: applies a Stop filter (auto-focus + disable autoscroll on first match, single-shot).
- When the text field is empty, no quick filter is applied regardless of checkboxes.
- Filter is applied **in real time** (on every `EN_CHANGE` or checkbox click).

---

## 2. Data Model

### `QuickFilterState` (new file: `application/DebugViewpp/QuickFilterState.h`)

> **Note:** `QuickFilterState` is UI-layer state. It lives in its own small header so `LogView.h` can include it WITHOUT depending on all of `FilterBar.h`. NOT in `DebugViewppLib/Filter.h` (lib must stay UI-free).

```cpp
struct QuickFilterState
{
    std::wstring text;      // wide — converted to narrow via Str() when building Filter objects
    bool exclude    = false;
    bool highlight  = false;
    bool token      = false;
    bool track      = false;
    bool stop       = false;
    bool IsEmpty() const { return text.empty(); }
};
```

### Building `Filter` objects from `QuickFilterState`

Called by `CLogView::RebuildQuickFilters()`. When `text` is non-empty, the following `Filter` objects are produced. `Str(state.text)` converts `wstring→string` (use the existing `Str()` helper already present in `CobaltFusion/Str.h`).

**Visibility filter** (always generated when text is non-empty):

| Condition | FilterType |
|---|---|
| `exclude` unchecked | Include |
| `exclude` checked | Exclude |

**Behavioural filters** (added independently, regardless of visibility filter):

| Checkbox | FilterType | bgColor | fgColor |
|---|---|---|---|
| `highlight` | Highlight | RGB(255,255,0) | RGB(0,0,0) |
| `token` | Token | RGB(173,216,230) | RGB(0,0,0) |
| `track` | Track | default | default |
| `stop` | Stop | default | default |

**Valid combinations** when text is non-empty: Include, Exclude, Include+Highlight, Include+Token, Include+Highlight+Token, Exclude+Highlight, Include+Track, Include+Stop.

**`Track + Stop` interaction:** mutually exclusive — checking Track auto-unchecks Stop, and vice versa. Implemented in UI (BN_CLICKED handler for each).

**`matchType`:** always `MatchType::RegexCase`. Regex compiled ONLY in `RebuildQuickFilters()`, never in hot paths.

**Invalid regex policy — transactional construction:**
1. Build all compiled objects into temporaries.
2. Catch `std::regex_error`.
3. Replace the active cache ONLY if the full construction succeeds.

On failure: retain the last valid cache; display a light-red background on `IDC_QUICKFILTER_TEXT` as error indicator; clear the indicator as soon as the regex becomes valid again. Never propagate the exception into the Windows message loop. At load time, if a persisted regex is invalid, display its text with the error indicator and start with no active quick filter.

### Cached filter strategy (`m_quickFilters`)

`GetEffectiveFilter()` as a method called per line/per paint is **forbidden** — it would recompile the regex O(n) times. Instead, `CLogView` caches the quick-filter objects:

```cpp
// Private members
std::vector<Filter> m_quickFilters;   // rebuilt by RebuildQuickFilters(), never on hot paths
```

`RebuildQuickFilters()` is called ONLY:
- When the quick-filter state actually changes (`SetQuickFilter` with a different state).
- At initial load (`LoadSettings`).

NOT called from `SetFilters()` (dialog filters changed, not quick state) or `StopScrolling()` (would re-activate a just-stopped behavioural filter).

Hot paths (`IsIncluded`, `GetTextColor`, `GetHighlights`, `MatchFilterType`) read `m_quickFilters` directly — no allocation, no regex recompilation.

### AND semantics — two-pass filtering

The spec promises "the quick filter is ANDed with dialog filters". `IsIncluded()` applies OR among Include filters, so naively appending quick-filter Include to `m_filter.messageFilters` would give OR semantics. The correct implementation uses **two separate passes**:

```cpp
bool CLogView::IsIncluded(const Message& msg)
{
    using debugviewpp::IsIncluded;

    // Pass 1: dialog filters (existing behavior, unchanged)
    if (!IsIncluded(m_filter.processFilters, msg.processName, m_matchColors) ||
        !IsIncluded(m_filter.messageFilters,  msg.text,        m_matchColors))
        return false;

    // Pass 2: quick filter (AND — applied only if non-empty)
    if (!m_quickFilters.empty())
    {
        MatchColors ignored;
        if (!IsIncluded(m_quickFilters, msg.text, ignored))
            return false;
    }
    return true;
}
```

`GetTextColor()` and `GetHighlights()` (for Highlight/Token rendering) use `m_quickFilters` directly alongside `m_filter.messageFilters`.

`MatchFilterType()` for Track/Stop/Once checks `m_quickFilters` in addition to `m_filter`.

### `Once` filter correctness

The `Once` filter mutates `Filter::matched` on the first match. Because `m_quickFilters` is a persistent member (not rebuilt per call), the mutation survives across lines during `ApplyFilters()`. `ResetFilters()` must also iterate `m_quickFilters` to reset `matched` flags.

---

## 3. Components

### `CFilterBar` — new file (`application/DebugViewpp/FilterBar.h` / `.cpp`)

Modeless `CDialog` added as a ReBar band, following the same pattern as `CFindDlg`.

**Inheritance** — same as `CFindDlg` (mandatory for embedded ReBar dialogs):
```cpp
class CFilterBar : public CDialogImpl<CFilterBar>,
                   public CMessageFilter,          // required for Tab/Escape in ReBar band
                   public CDialogResize<CFilterBar>
```
`PreTranslateMessage` must call `IsDialogMessage(pMsg)` and be registered/unregistered with `_Module.GetMessageLoop()` in `OnInitDialog`/`OnDestroy`.

**Controls:**
- `IDC_QUICKFILTER_TEXT` — edit field (supports regex)
- `IDC_QUICKFILTER_CLEAR` — "X" push button
- `IDC_QUICKFILTER_EXCL` — checkbox "Excl"
- `IDC_QUICKFILTER_HIGHLIGHT` — checkbox "Highlight"
- `IDC_QUICKFILTER_TOKEN` — checkbox "Token"
- `IDC_QUICKFILTER_TRACK` — checkbox "Track"
- `IDC_QUICKFILTER_STOP` — checkbox "Stop"

**EN_CHANGE suppression:** `SetState()` must set `m_suppressNotify = true` before calling `SetDlgItemText` / `CheckDlgButton`, and restore it to `false` after all controls are updated. The `EN_CHANGE` / `BN_CLICKED` handlers check `m_suppressNotify` before calling the main frame.

**Public interface:**
```cpp
QuickFilterState GetState() const;
void SetState(const QuickFilterState& state);   // updates controls without firing notification
```

**Notification to MainFrame:** `CFilterBar` holds a reference to `CMainFrame` (same pattern as `CFindDlg`). It calls `m_mainFrame.OnQuickFilterChanged()` on every `EN_CHANGE` and `BN_CLICKED` (when `!m_suppressNotify`).

### `CLogView` changes (`application/DebugViewpp/LogView.h` / `LogView.cpp`)

New private members:
```cpp
QuickFilterState   m_quickFilterState;
std::vector<Filter> m_quickFilters;    // cached; rebuilt by RebuildQuickFilters()
```

New public methods:
```cpp
void SetQuickFilter(const QuickFilterState& state);  // stores, calls RebuildQuickFilters(), ApplyFilters()
QuickFilterState GetQuickFilter() const;
```

New private method:
```cpp
void RebuildQuickFilters();   // rebuilds m_quickFilters from m_quickFilterState
```

Called in: `SetQuickFilter`, `SetFilters`, `StopScrolling`, `LoadSettings`.

`ResetFilters()` extended: also resets `matched=false` on `m_quickFilters` entries.

**`IsIncluded`** uses two-pass AND semantics (see Section 2). **No `GetEffectiveFilter()` method** — the cached `m_quickFilters` vector is accessed directly in hot paths.

**`GetTextColor()` / `GetHighlights()`** — iterate both `m_filter.messageFilters` AND `m_quickFilters` for Highlight/Token rendering.

**`MatchFilterType()`** — checks both `m_filter` and `m_quickFilters` for Track/Stop/Once.

`SaveSettings` / `LoadSettings` extended:
- `QuickFilterText` — written as REG_SZ wide directly: `reg.SetStringValue(L"QuickFilterText", m_quickFilterState.text.c_str())`. **No Str() roundtrip.**
- `QuickFilterFlags` (DWORD bitmask: bit 0=Excl, 1=Highlight, 2=Token, 3=Track, 4=Stop). Ignore unknown bits at load.

Persistence scope: **registry per-tab only**. Configuration XML (`SaveConfiguration`/`LoadConfiguration`) is out of scope for this change.

### `CMainFrame` changes (`application/DebugViewpp/MainFrame.h` / `MainFrame.cpp`)

New member:
```cpp
CFilterBar m_filterBar;
```

`OnCreate` — add ReBar band after the existing toolbar band:
```cpp
m_filterBar.Create(rebar);
AddSimpleReBarBand(m_filterBar, L"Filter: ", 0, 10000);
```

New method:
```cpp
void OnQuickFilterChanged();   // called by CFilterBar (after debounce)
```
Implementation — **guard no-tabs required** (FilterBar is visible even before any tab exists):
```cpp
void CMainFrame::OnQuickFilterChanged()
{
    if (GetViewCount() > 0)
        GetView().SetQuickFilter(m_filterBar.GetState());
}
```

New centralised tab-sync method:
```cpp
void CMainFrame::SyncFilterBarFromCurrentView();
```
Called after: tab change, new tab created+selected, tab closed, `LoadSettings()`. Loads active tab's `QuickFilterState` into `m_filterBar.SetState()` without notification. If no tab exists, sets empty state and disables bar.

In `OnChangeTab()`: call `SyncFilterBarFromCurrentView()` **before** the early return for `m_linkViews` (bar must work regardless of link-views setting).

**Debounce for `EN_CHANGE` (typing):** 150 ms WM_TIMER delay. Each keystroke cancels and restarts the timer. `OnQuickFilterChanged()` fires when the timer expires. Checkbox clicks and Clear button apply **immediately** (no debounce). Compare new state with previous state before calling `SetQuickFilter()` to avoid redundant `ApplyFilters()`.

**Escape key in FilterBar:** does NOT close or destroy the permanent bar.

`OnChangeTab` extended — sync `CFilterBar` on tab switch:
```cpp
m_filterBar.SetState(GetView(newTabIndex).GetQuickFilter());
```

### Resource additions (`application/DebugViewpp/resource.h` + `DebugView++.rc`)

New dialog resource `IDD_FILTERBAR` (positioned as a modeless child).  
New control IDs: `IDC_QUICKFILTER_TEXT`, `IDC_QUICKFILTER_CLEAR`, `IDC_QUICKFILTER_EXCL`, `IDC_QUICKFILTER_HIGHLIGHT`, `IDC_QUICKFILTER_TOKEN`, `IDC_QUICKFILTER_TRACK`, `IDC_QUICKFILTER_STOP`.

---

## 4. Data Flow

```
User types in CFilterBar
    → EN_CHANGE → CFilterBar::OnChanged()
    → m_mainFrame.OnQuickFilterChanged()        [guard: GetViewCount() > 0]
    → GetView().SetQuickFilter(m_filterBar.GetState())
    → CLogView: stores QuickFilterState, calls RebuildQuickFilters(), ApplyFilters()
    → ApplyFilters(): IsIncluded() two-pass AND (m_filter then m_quickFilters)
    → GetTextColor()/GetHighlights(): iterate m_filter + m_quickFilters (cached, no alloc)
    → UI updated in real time

User switches tab
    → CMainFrame::OnChangeTab()
    → m_filterBar.SetState(GetView(newTab).GetQuickFilter())   [m_suppressNotify=true]
    → CFilterBar controls updated, no notification fired
```
> **No `GetEffectiveFilter()` method exists.** All hot paths read `m_quickFilters` directly from the cached member.

---

## 5. Error Handling

- **Invalid regex:** `std::regex` compilation wrapped in try/catch; on failure, `MatchType::Simple` (case-insensitive literal substring) is used. No error message shown — the field turns red (optional visual cue, low priority).
- **Empty text field:** `QuickFilterState::IsEmpty()` returns true, `m_quickFilters` is empty, no filtering applied — `IsIncluded()` pass 2 is skipped entirely.
- **Startup with no saved state:** `QuickFilterState` defaults to all-false / empty string.

---

## 6. Files Changed

> **Branche:** `develop` v1.20 — build via CMake (`cmake --build vs2026 --config Release`)

| File | Change |
|---|---|
| `application/DebugViewpp/FilterBar.h` (new) | `QuickFilterState` struct + `CFilterBar` class (UI layer — NOT in lib) |
| `application/DebugViewpp/FilterBar.cpp` (new) | `CFilterBar` implementation with `CMessageFilter` + `m_suppressNotify` |
| `application/DebugViewpp/LogView.h` | Add `m_quickFilterState`, `m_quickFilters`, `RebuildQuickFilters()`, `SetQuickFilter()`, `GetQuickFilter()` |
| `application/DebugViewpp/LogView.cpp` | Two-pass `IsIncluded`, `RebuildQuickFilters`, extend `GetTextColor`/`MatchFilterType`/`ResetFilters`; extend `SaveSettings`/`LoadSettings` |
| `application/DebugViewpp/MainFrame.h` | Add `m_filterBar`, `OnQuickFilterChanged()` |
| `application/DebugViewpp/MainFrame.cpp` | ReBar creation, `OnQuickFilterChanged`, tab-switch sync |
| `application/DebugViewpp/resource.h` | New control IDs |
| `application/DebugViewpp/DebugView++.rc` | `IDD_FILTERBAR` dialog resource |
| `application/DebugViewpp/CMakeLists.txt` | Add `FilterBar.cpp` à `add_executable(Debugviewpp ...)` |

---

## 7. Testing

- Typing text with Include mode → only matching lines shown.
- Typing text with Excl → matching lines hidden.
- Highlight checkbox → matching lines get yellow background.
- Token checkbox → only matched portion highlighted in light blue.
- Track checkbox → view auto-scrolls to matches.
- Stop checkbox → autoscroll stops on first match.
- Combinations: Include + Highlight + Token work simultaneously.
- [X] button → clears all controls, view restored to dialog filters only.
- Tab switch → FilterBar reflects the new tab's saved quick-filter state.
- Persistence → restart app, per-tab state restored from registry.
- Empty text → no filter applied regardless of checkboxes.
- Invalid regex → graceful fallback to literal match, no crash.
- Dialog filters + quick filter → both applied, result is intersection.
