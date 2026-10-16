# DebugView++ — Release Notes

## v1.24.0.0 — 2026-10-15

### Toolbar icon sets

- The **View > Themes > Icon Set** menu lets you choose the icon set of the main toolbar. A set is a folder of `ID_*.ico` files (for example `ID_FILE_OPEN.ico`), placed either in `res\` next to `Debugviewpp.exe` or in `%LOCALAPPDATA%\DebugView++\res\`. Icons with transparency (32-bit alpha) are supported, which suits the dark theme.
- The choice applies immediately, without a restart, and is remembered. An icon missing from a set falls back to the built-in icon of the same button; **Default (built-in)** restores the original icons.
- If the same set name exists in both locations, the one next to the executable is used.
- The three color theme choices (**Auto**, **Always Dark**, **Always Light**) are now grouped under the **View > Themes > Color Theme** submenu.
- **View > Themes > Icon Set > Add from archive...** imports an icon set from a ZIP or 7z archive: only recognized ID_*.ico files are extracted (inner paths are ignored), under a set name you can choose. The set is installed next to the executable when that folder is writable, otherwise in `%LOCALAPPDATA%\DebugView++\res\`, then applied immediately. The import runs in the background and blocks neither the interface nor closing the window.
- **Fix**: the toolbar's image list was never released on exit.
## v1.23.1.0 — 2026-10-09

### Single instance

- Launching DebugView++ while an instance is already running no longer opens a second window: the existing instance is restored (if minimized) and brought to the foreground.

### Dark theme — follow-up fixes

- **Fix**: the dark theme could stay stuck in light mode after Windows reloaded its native visual-style engine (`WM_THEMECHANGED` — resume from sleep, RDP reconnect, end of logon initialization) even though the system color hadn't actually changed; the full re-apply to views and controls was wrongly skipped in that case.
- **Fix**: the **What's New** dialog (release notes) did not follow the dark theme at all — the RichEdit, title bar, scrollbar, and **Close** button stayed light regardless of the active theme.

### English changelog

- The changelog is now available in English; the **What's New** dialog automatically shows the French or English version based on the user's Windows display language.

## v1.23.0.0 — 2026-09-11

### Dark theme — Phase 2 (ReBar and buttons)

- **Buttons and checkboxes** of the filter bar and Find box are now dark-themed: `Clear`, `Next`, `Previous`, as well as the Quick Filter checkboxes (Exclude, Highlight, Token, Track, Stop), with consistent hover, pressed, and keyboard focus states.
- **ReBar band background** (the container for the filter bar and Find box) is now dark, along with the **"Find: "/"Filter: "** captions.
- **Clean background** of the filter bar and Find box (area between controls) is also themed, with no residual light area.
- **Status bar** is now dark: text and background of each pane are rendered via owner-draw (`SBT_OWNERDRAW`/`WM_DRAWITEM`), including the background between panes and the resize grip area, with no light flash on refresh.
- **ReBar chrome background** (margins between bands, caption gutter for "Filter: "/"Find: ") is now dark — it was no longer covered by the band background alone, fixed via a dedicated interception of the control's background.
- **Fix**: the log view stopped displaying any lines (a regression introduced by the status bar's owner-draw rendering) — the status bar's draw handler was mistakenly intercepting all line-drawing messages, including those from the log view.
- **Menu bar** (`File`, `Log`, `View`, `Options`, `Help`) is now readable in dark theme — the text stayed black because the menu bar control draws its own items and never explicitly set its text color for the normal state.
- **View tab strip** is now dark: background and text of inactive tabs are themed.
- **Log view column header** (`Line`, `Time`, `PID`, `Process`, `Message`) is now dark: background and text of the labels, previously unaffected by the theme because this control ignores colors set on its drawing context — fixed with a full manual render on repaint.
- **Grouped Theme menu**: the Auto/Dark/Light entries, previously mixed into the **Options** menu, are now in a dedicated **View > Themes** submenu, alongside the other display settings.
- **Active tab** of the tab strip restyled for dark theme, in a style close to the Windows 11 File Explorer: a medium gray background distinct from the general background, no light 3D bevel, well-contrasted text.
- **Fix**: the status bar text flickered heavily (in both themes) — the periodic refresh kept returning the same value, forcing an unnecessary repaint on every idle cycle of the message loop.
- **Fix**: text on dynamically colored line backgrounds (per-process colors, automatic filter matches) stayed in the theme's fixed text color — unreadable when that background was light under the dark theme. Text color (black or white) is now computed from the actual contrast with its own background.
- **Fix**: dropdown menus (`File`, `Log`, `View`, `Options`, `Help`) stayed frozen on the theme active at application startup, regardless of any theme change made afterward.
- **Fix**: after a live theme change, some status bar panes stayed stuck on the old rendering (background and text).
- **Fix**: under a forced **Light** theme on a Dark OS, dropdown menus (`File`, `Log`, `View`, `Options`, `Help`) still rendered dark — the private API used wasn't enough to prevent a popup from following the OS theme, fixed by using the dedicated `PreferredAppMode::ForceLight` mode.
- **Fix**: the **"Find: "/"Filter: "** captions of the ReBar band kept a residual white background under the dark theme — their caption background was fixed at creation time (before the first theme refresh) and wasn't retroactively updated by the control's global color change.
- Still respects Windows **High Contrast** mode, including when toggled live during execution.

## v1.22.0.0 — 2026-09-10

### Dark theme

- **New dark theme** available via **Options > Theme**, with 3 modes: **Auto** (follows the Windows theme), **Always Dark**, **Always Light**.
- **Live switching** without restart, including when the Windows theme changes during the session.
- Choice remembered and restored on next startup.
- Adapted colors in log views, the filter bar, and the Find box, including Quick Filter Highlight, without ever re-running the active filtering.
- Dark title bar on Windows 11 (native theme applied on a best-effort basis depending on the Windows version).
- Respects Windows **High Contrast** mode: it always takes precedence over the chosen theme.
- Custom per-process colors (Process Colors) are not affected by the theme change.

## v1.21.3.0 — 2026-09-09

### "What's New" box — Display and usability fixes

- **Accented characters**: fixed RTF Unicode escaping, accented letters (é, è, à...) now display correctly instead of a `?`.
- **Scrolling performance**: vertical scrolling is noticeably smoother (optimized line-by-line RTF formatting).
- **Font size**: reduced to stay consistent with the rest of the UI.
- **Text alignment**: content now displays aligned to the top on open, with no preselected text.
- **Remembered box size**: the window restores its last size on every open.
- **Centered "Close" button**: stays horizontally centered when the box is resized.

---

## v1.21.2.0 — 2026-09-08

### "What's New" box — Integrated release notes

- The **CHANGELOG** is now embedded in the executable as a resource.
- A **What's New** dialog displays the changelog content, with formatting: headings, bold text, lists, and code.
- On startup, if the installed version is newer than the previously recorded version (comparing the first 3 numbers), the box opens automatically.
- Accessible at any time via the **Help > What's New...** menu.
- The seen version is recorded in the registry; the box won't reappear until the next update.

---

## v1.21.1.0 — 2026-09-08

### Toolbar: capture control

Two new buttons added before the AutoScroll button:

**Stop Capture** ⏹
- Stops all active sources (Win32, Global Win32, Kernel) with a single click. A second click restarts capture.
- Logs `<stopped>` / `<started>` on every state change.

**Pause Display** ⏸
- Freezes the display without interrupting capture. Messages keep arriving in the background.
- On resume, accumulated lines display instantly, and a tooltip shows how many messages were loaded.
- Logs `<display paused>` / `<display resumed>`.

---

## v1.21.0.0 — 2026-09-07

### Quick filter bar (FilterBar)

New permanent "Filter: " bar in the toolbar, next to the search bar.

- **Text field**: ECMAScript regular expression, case-insensitive. `word1 AND word2` syntax to filter on several terms at once.
- **Debounced application**: 150 ms after the last keystroke so the UI never blocks. Checkboxes apply immediately.
- **Checkboxes**: Excl (exclude), Highlight, Token (word coloring), Track, Stop (stop on match).
- **Track and Stop are mutually exclusive**: checking one automatically unchecks the other.
- **Per tab**: each view keeps its own state, switched automatically when the tab changes.
- **Error indicator**: red background if the regex is invalid; the last valid filter stays active.
- **Green highlight** for Highlight mode, distinct from the Find bar's yellow.
- **Persistence**: the full state (text + checkboxes) is saved per tab across sessions.

### Search bar (Find bar)

- **Real-time search**: triggers automatically while typing (150 ms debounce).
- **Preserved focus**: the input field no longer loses focus on every match found.
- **X button**: clears the text and immediately removes highlights.
- **Empty field**: clearing the content removes highlights without a beep.

### Tab management

- The tab bar is **always visible**, even with a single view open.
- Permanent **+** tab at the end of the bar to create a new view with a single click.

### Keyboard shortcuts

| Shortcut | Action |
|---|---|
| `Ctrl+A` | Select all filtered lines |
| `Ctrl+C` | Copy the selection (full text) |
| `Ctrl+Shift+C` | Copy messages only |
| `Ctrl+W` | Close the active tab |
| `Ctrl+L` | Clear the view |
| `Ctrl+P` / `Pause` | Pause / resume capture |

### Version number in the title bar

The version number is shown in the window title (e.g. `DebugView++ v1.21.1.0`) to confirm a build is up to date.

---

## v1.20.0.0 — 2026-04-23

New features:
- Initial support for messages from **UWP** applications.
- **Kernel** message capture (verbose and pass-through modes).
- New `/tab:` command-line argument to select a tab on startup.

Fixes:
- Unicode (UTF-16) messages were sometimes corrupted depending on the Windows configuration.
- The 5000th line wasn't displayed in the view (regression since v1.9.0.28).

---

## v1.9.0.x — 2024 to 2026 (not published on GitHub)

Development continued actively between v1.9.0.28 and v1.20, but without an official GitHub release. The following changes were folded into v1.20:

- **Kernel** message capture: precise timestamps, verbose mode (off by default), pass-through mode.
- Support for the `Dbgv.sys` driver embedded directly in the executable.
- Fix: the **5000th line** wasn't displayed in the view.
- Migration to the **statically linked runtime** (fixes a regression since the move to CMake).
- New **`/tab:<name>`** argument to select a tab on startup.
- Correct permissions for packaged (UWP) applications.
- Improved accuracy of relative timestamps.
- Numerous compiler warning fixes and CMake refactoring.

---

## v1.9.0.28 — 2024-02-24

Maintenance update. Each ZIP archive now contains both the standard executable and the UPX-compressed version.

---

## v1.9.0.24 — 2024-02-22

- Fixed window geometry restoration.
- Made the NuGet path configurable from the command line.

---

## v1.8.0.103 — 2020-11-19

- Updated to WTL 10.0.320.
- Minor compiler warning fixes.

---

## v1.8.0.95 — 2020-05-24

- Added **SendMessage** support.
- Updated to WTL 10.0.10077.

---

## v1.8.0.86 — 2019-09-08

- Code cleanup with clang-tidy.
- Fixed a UDP bug: strings containing `\0` characters corrupted messages.

---

## v1.8.0.46 — 2019-05-14

- Fixed a crash when rendering off-screen highlights.

---

## v1.8.0.34 — 2018-08-30

- Added **case-sensitive** regex filters.

---

## v1.8.0.33 — 2018-08-26

- Fixed Unicode conversions when copying to the clipboard.
- Fixed a rare crash in the status bar.
- Added the **Copy Messages** menu entry (Message column only).
- Fixed `Ctrl+C` / `Ctrl+X` behavior.
- Fixed a memory corruption bug.
- Read very large log files without blocking the UI.
- Fixed detection of files that shrink in size.
