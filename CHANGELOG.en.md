# DebugView++ — Release Notes

## v1.31.9.30 — 2026-11-26

### Dark theme

- **Fix**: when the **Dark** theme is forced in **Options > Theme** while Windows is in light mode, the drop-down menus of the menu bar and the context menus are dark instead of staying white. They followed the Windows "app mode" setting.

### Installer

- The `.msi` installation file is a single file (embedded cabinet, no `.cab` next to it) and carries the version number of the application.

## v1.31.9.29 — 2026-11-25

### Icon sets

- The **Flat Mono Duo** icon set (`dark` and `light` folders) ships with the application, in the `res` folder next to `Debugviewpp.exe`, in the ZIP archive and in the installer, and it is the active set until you choose another one. **Default (built-in)** is still available: that choice is remembered. When the folder is missing (executable copied alone), the application starts with the built-in icons.

### Tabs and views

- **Fix**: closing the last view no longer crashes the application: the last view cannot be closed and **Close** is grayed in the tab menu.
- **Fix**: while the display is paused, the queue is no longer rescheduled for every line received, which kept the interface thread busy under a high rate.

### Filters

- **Fix**: a **Once** filter is no longer used up by a line that the quick filter hides: the first visible line is shown.
- **Fix**: the context menu opened with the keyboard on an empty list opens at a defined place.

### Dark theme

- **Fix**: in the **Open/Save** dialogs only the dialog itself is hidden while it opens: the overwrite confirmation is no longer invisible for a few seconds.

## v1.31.9.28 — 2026-11-25

### Icon sets

- **Fix**: importing a ZIP/7z archive no longer fails when a virus scanner or an indexer briefly holds the new folder open: the final rename is retried for about a second before giving up.

## v1.31.9.27 — 2026-11-25

### Processes

- The context menu of a line (**Process** column) has a **Kill process...** entry that terminates the process of the selected line(s). It sits under **Once**, before **Clear View**.

## v1.31.9.25 — 2026-11-03

### New application icon

- The application has a new flat icon (blue insect with amber marks) in place of the former round cyan one: window, taskbar, shortcuts, Alt+Tab, notification area and the **About** box.
- An icon set (and the `res` folder next to `Debugviewpp.exe`, or `%LOCALAPPDATA%\DebugView++\res\`) can provide its own application icon as an optional **`IDR_MAINFRAME.ico`** (16 to 256 px). Order of use: the icon set in place, then `res\IDR_MAINFRAME.ico`, then the embedded icon; a missing or unreadable file is skipped without a message.
- The icon follows the theme (`dark` / `light` folders of a set), the display scaling and **Default (built-in)** without a restart, also while the window is hidden in the notification area. Importing a ZIP/7z archive takes `IDR_MAINFRAME.ico` when present and never reports it as missing.

### Dark theme

- The pastel colors (process colors, highlights) are adapted in the Oklab color space: same hue, lightness in one dark band, softer chroma, so the text stays readable on any color.
- The drop-down list of every combo box has the theme colors, with a slide-down animation; the **Find** and **Filter** fields keep a history (30 entries, suggestions while typing, list resizable by its bottom edge). The system animation setting is restored after an abnormal exit.
- The check boxes, drop-down arrows and text editor of the property grid, the tooltips, the exception messages and the size grip of resizable dialogs are dark; the **+** tab is drawn as two centered bars.
- The **Open/Save** boxes no longer flash white before turning dark.

### Filters

- The context menu of a line (**Process** column, and highlighted text of the **Message** column) has a **Clear filter** entry: **Include**, **Exclude** and **Clear filter** form a group above **Highlight**. It removes the enabled Include and Exclude filters of the view (the other filter types and the Quick Filter are kept) and is grayed out when there is none. **Undo** (Ctrl+Z) brings them back.
- A right click in the empty area of the list (for example when the filters hide every line) opens a small menu with **Clear filter**, **Reset View** and **Clear View**.
- The filters added from a context menu (Include, Exclude, Highlight, Track, Once, Token, Exclude line(s)) last as long as the application runs: they are no longer saved in the registry, and a restart starts without them. The filters of the **Filter** box are still saved.

### Fixes

- **Fix**: restoring the window from the taskbar no longer flashes white, and the message list no longer shows a blank area when the window is restored or when auto-scroll is switched back on (dark theme).
- **Fix**: at startup the system opening animation plays again (the window is no longer cloaked), and the list is created in the dark colors.
- **Fix**: the DPI is saved with the column widths and the size of "What's New", and the widths are scaled when the window opens at another scaling.
- **Fix**: the tooltip of the Message column only shows for a text cut by the column or containing a line break, and follows the monitor scaling.
- **Change**: the text of the quick filter is no longer saved and restored between runs (the history of the field is).
- **Performance**: capturing with `OutputDebugString` no longer opens the sending process for every message (150 000 messages: about 2 s before, about 0.2 s now), and the list is painted with fewer messages and GDI calls (about 460 to about 310 µs per drawn line).
- **Build**: the build closes a running DebugView++ with `WM_CLOSE` (settings saved) instead of killing it, waits about 15 s and stops with an error if it is still running.

## v1.31.9.0 — 2026-10-19

### Light/dark icon sets

- An icon set can contain a **`dark`** and/or **`light`** sub-folder (any letter case), each with the `ID_*.ico` series: the menu entry is named after the folder and the toolbar shows the variant of the current theme.
- The variant is reloaded immediately when the theme changes (**Auto**, **Always Dark**, **Always Light** or the Windows setting), without a restart.
- As soon as a folder contains `dark` or `light`, the icons at its root are ignored. When the variant of the current mode is missing, or in high contrast, the built-in icons are used; a simple set (`ID_*.ico` at the root) is still used in every mode.
- Importing a ZIP/7z archive puts the `dark/ID_*.ico` and `light/ID_*.ico` entries (optionally under a single wrapper folder) into the matching sub-folders, the others at the root. Paths containing `..` are skipped.
- The "N of M icons imported" message counts, for each variant present in the archive (root, ``dark``, ``light``), the 15 toolbar icons; menu icons are optional and are never reported as missing.
- Icons are also shown in **all menus** (menu bar and context menus), with the same `ID_<COMMAND>.ico` naming as the toolbar (for example `ID_APP_EXIT.ico`); these icons are optional: without a file, a command keeps its built-in icon if it has one, otherwise none.
- The icon size follows the display scaling (DPI), for the toolbar and the menus alike, built-in icons included; an icon that only has a 16 px image is simply resized.

### Dialogs in the dark theme

- A common core (`DarkDialogCore`, `CDarkDialogImpl`) replaces the four copies of the button painting: the Find bar, the Filter bar, "What's New" and the icon set name box use it. **About**, **Log History** and **Run** are now dark; **Rename process**, **Source** (drop-down list and IP address) and **RegEx** use the core but were not checked.
- A disabled button has a face color of its own; the default button has an accent border; the button colors are part of the theme palette.
- An open dialog follows a theme change (Auto, Always Dark, Always Light) without being closed.
- **Filter** (grid, header and tabs) and **Input Sources** are dark; the **Open/Save** boxes use the common item dialogs of the system (`IFileDialog`), dark as well; the message boxes go through `DarkMessageBox` (a `WH_CBT` hook limited to the call).
- The font choice has a dialog of its own (name, size, bold, italic, sample): the one of the system has lists painted with the system colors, so they stay light. The color choice keeps the system dialog with the theme applied (not checked live).
- The `utils/dark-dialog-audit.ps1` script opens the dialogs in the dark theme and measures the share of light pixels (threshold 15 %).

### Merge with remote 1.30

- Merged with upstream (remote) v1.30; its notes are included below, as entries **v1.31.0.0** to **v1.21.0.0**.
- The legacy `DarkTheme` registry value (the simple dark theme of upstream v1.22) is migrated to the new theme setting.
- The Quick Filter uses PCRE2 like the filters: a pattern that was valid with ECMAScript but is not in PCRE2 is shown as invalid.
- Boost.Test is replaced by GoogleTest.
- Copying a view keeps the Quick Filter.
- The status bar shows the "Log" pane.

### Fixes

- **Fix**: startup no longer flashes white in the dark theme.
- **Fix**: the UI resizes correctly when the display scaling changes while the application is running (menu bar, toolbar, tabs, list header).
- **Fix**: the Find and Filter fields of the toolbar are wider (Find +50 %, Filter 50 % more than that) and their Next/Previous buttons are no longer hidden on a high scaling display; the widths of the bands follow the display scaling from the start.
- **Fix**: after a live scaling change the controls of the Find and Filter bars were scaled twice (font and height too big); a window restored on a high scaling monitor no longer doubles in size at startup.
- **Fix**: the text of the list header in the dark theme uses the font of the list (not the small system font), and the close button of the tabs follows the scaling.
- **Fix**: the "What's New" box follows the display scaling (its text was drawn at the scaling of the system).
- **Fix**: a saved window position larger than the monitor, or straddling two monitors, is brought back into the work area of the monitor that has most of it; the menus then open at the same scaling as the window.
- **Fix**: at startup on a monitor whose scaling differs from the one of the system, the menu bar, the tabs and the status bar use the scaling of the window (they stayed tiny).
- **Fix**: in the grid of **Filter**, the cell being edited is dark in the dark theme; the column widths follow the display scaling and the "Filter" column takes all the remaining width, also when the box is resized.
- **Fix**: the capture goes on after a UDP datagram larger than the buffer (it is kept truncated instead of stopping the whole capture) or after a source fails: the error is written to the log and the listen loop goes on; a display refresh that fails no longer blocks the next ones.
- **Fix**: reducing the history size (Log, History...) also removes, in every view, the lines that refer to the removed messages; dropping a `.cmd` or `.bat` script on the window asks for a confirmation before running it; a source of an unsupported type no longer throws; TCP is no longer offered in the source box (not implemented); an empty drop or a drop of several files is ignored; the name of a loaded filter no longer has corrupted accents.
- **Fix**: reading an old XML configuration file refuses elements nested more than 128 levels (a clear error instead of a stack overflow on a corrupted file).
- **Fix**: icons with transparency (32 bits) or with a mask are read reliably: GDI is flushed (`GdiFlush`) before the pixels of the bitmap of the menu and toolbar icons are read.
- **Fix**: `DebugViewConsole`: the `-q` (performance counter) and `-t` (tabs) options were swapped.
- **Fix**: a followed log file can now be renamed (rotated) or deleted while it is open in DebugView++.
- **Fix**: a file loaded without following now shows its last line even without a trailing newline, and is no longer kept open.
- **Fix**: UTF-16 and UTF-8 (with BOM) files are now really followed (appended lines show up) without blocking the capture while they are read; the BOM is no longer displayed.
- **Fix**: the process lookup is instant, even with thousands of distinct sources (for example a UDP source with a different source port per message).
- **Performance**: the quick filter "word1 AND word2" is much faster (the pattern is tried once per line instead of once per character), and filtering reads the text and the process name without building a full message (about 6 times faster to read).

## v1.31.8.0 — 2026-10-16

### Toolbar icon sets

- The **View > Themes > Icon Set** menu lets you choose the icon set of the main toolbar. A set is a folder of `ID_*.ico` files (for example `ID_FILE_OPEN.ico`), placed either in `res\` next to `Debugviewpp.exe` or in `%LOCALAPPDATA%\DebugView++\res\`. Icons with transparency (32-bit alpha) are supported, which suits the dark theme.
- The choice applies immediately, without a restart, and is remembered. An icon missing from a set falls back to the built-in icon of the same button; **Default (built-in)** restores the original icons. The active set is checked in the menu.
- If the same set name exists in both locations, the one next to the executable is used. Only folders count: a file with the same name does not hide a set.
- Set names: ASCII letters, digits, space and `- _ . ( ) +`, 64 characters at most; reserved Windows names (`CON`, `NUL`, `COM1`...) are refused. A folder whose name breaks these rules is not offered in the menu, which lists at most 64 sets.
- If the requested set has disappeared (for example on removable media), the built-in icons are used without an error message; the choice stays remembered and is picked up again when the set comes back.
- The three color theme choices (**Auto**, **Always Dark**, **Always Light**) are now grouped under the **View > Themes > Color Theme** submenu.

### Importing an icon set from an archive

- **View > Themes > Icon Set > Add from archive...** imports a set from a **ZIP** or **7z** archive (libarchive). Only recognized `ID_*.ico` files are extracted: inner archive paths are ignored, each file is 1 MiB at most and must be a real ICO file, and the first file of a given name is kept.
- The set name is the archive file name. If it is invalid or already taken, the **Add icon set** box (dark-theme aware) asks for another name: the OK button stays disabled until the name is valid and free.
- The set is installed next to the executable when that folder is writable, otherwise in `%LOCALAPPDATA%\DebugView++\res\`, then applied immediately. It is never half written: extraction to a temporary folder, then rename.
- A partial archive is accepted (message "N of M icons imported"); an encrypted, unreadable or icon-less archive is refused with a message, and nothing is created.
- The import runs in the background: the interface stays responsive and closing the window is never blocked by an import in progress.

### Fixes

- **Fix**: the toolbar's image list was never released on exit.
- **Fix**: at startup the window is now positioned before the controls are created, which avoids a second, visible layout pass (window or view "jumping" into place).
- **Fix**: the strip behind the view tabs turned white again under the dark theme after a system settings-change message (for example one sent by Explorer, such as a wallpaper change); the dark theme is now re-applied right after.

### Build

- libarchive 3.8.9 comes from vcpkg (`vcpkg.json` manifest, `x64-windows-static` triplet). `CMakeLists.txt` selects the vcpkg toolchain by itself; see the Build section of `CLAUDE.md`. The first configure builds zlib, liblzma and libarchive (about 5 minutes).

## v1.31.7.0 — 2026-10-09

### Single instance

- Launching DebugView++ while an instance is already running no longer opens a second window: the existing instance is restored (if minimized) and brought to the foreground.

### Dark theme — toolbar

- **Fix**: main toolbar buttons (Open, Save, Pause, Stop Capture...) showed Windows' native light-blue background on hover under the dark theme; persistent toggle buttons (e.g. Clock Time) kept that same native blue when checked. Both now use rounded, dark-theme-appropriate colors (neutral gray on hover, a lighter blue-gray when checked).

### Dark theme — follow-up fixes

- **Fix**: the dark theme could stay stuck in light mode after Windows reloaded its native visual-style engine (`WM_THEMECHANGED` — resume from sleep, RDP reconnect, end of logon initialization) even though the system color hadn't actually changed; the full re-apply to views and controls was wrongly skipped in that case.
- **Fix**: the **What's New** dialog (release notes) did not follow the dark theme at all — the RichEdit, title bar, scrollbar, and **Close** button stayed light regardless of the active theme.

### View tabs

- **Tab width**: a closable tab is at least 100 px wide (DPI-scaled) and grows with its text, instead of the former heuristic (natural width × 3). The **+** tab keeps a fixed square width, independent of its text, and its glyph (now ✚) is drawn in pure black or white instead of the muted gray of inactive tabs.
- The "*" modified-tab marker was removed, and the tab layout is now properly repainted after a change.
- **Fix**: dragging a tab can no longer move the permanent **+** tab away from the last position.

### Dark theme — buttons and bars

- **Fix**: the buttons (`Clear`, `Next`, `Previous`...) of the filter bar and the Find box had a near-white border under the dark theme; they are now fully painted (face, border, text, keyboard focus).
- The bars (toolbar, ReBar, status bar) have an "elevated" tint distinct from the content background.

### Light theme

- **Fix**: under the light theme, the background of the ReBar and of the Find/Filter boxes stayed Windows' native gray or lavender; it is now white. The unused resize gripper of these boxes was removed.

### Find and filters

- **Fix**: the `Next` and `Previous` buttons of the Find box now show their disabled state (dimmed text), and the Enter key no longer bypasses that state — a race with the 150 ms debounce could make it act on a stale result.
- **Fix**: the quick filter text is no longer converted to narrow characters with loss (non-ASCII characters are kept, including for regular-expression validation); the text of disabled checkboxes is dimmed.

### Robustness

- **Fix**: the **What's New** box no longer crashes when its resource is missing; two consecutive headings and a table's indentation no longer leak into the following paragraphs.
- **Fix**: the incoming message queue is capped (200 buckets) while the display is paused, to bound memory under heavy log volume.
- **Fix**: under a custom **High Contrast** theme, the text color replaces the button shadow color when the latter does not reach a 3:1 contrast with the background.
- Internal fixes with no visible effect: executor-client destructors, assertion macro, `%lu` format specifiers, signed/unsigned comparisons, Win32 structure initializers, `uxtheme.dll` loading.

### English changelog

- The changelog is now available in English; the **What's New** dialog automatically shows the French or English version based on the user's Windows display language.

## v1.31.6.0 — 2026-09-11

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

## v1.31.5.0 — 2026-09-10

### Dark theme

- **New dark theme** available via **Options > Theme**, with 3 modes: **Auto** (follows the Windows theme), **Always Dark**, **Always Light**.
- **Live switching** without restart, including when the Windows theme changes during the session.
- Choice remembered and restored on next startup.
- Adapted colors in log views, the filter bar, and the Find box, including Quick Filter Highlight, without ever re-running the active filtering.
- Dark title bar on Windows 11 (native theme applied on a best-effort basis depending on the Windows version).
- Respects Windows **High Contrast** mode: it always takes precedence over the chosen theme.
- Custom per-process colors (Process Colors) are not affected by the theme change.

## v1.31.4.0 — 2026-09-09

### "What's New" box — Display and usability fixes

- **Accented characters**: fixed RTF Unicode escaping, accented letters (é, è, à...) now display correctly instead of a `?`.
- **Scrolling performance**: vertical scrolling is noticeably smoother (optimized line-by-line RTF formatting).
- **Font size**: reduced to stay consistent with the rest of the UI.
- **Text alignment**: content now displays aligned to the top on open, with no preselected text.
- **Remembered box size**: the window restores its last size on every open.
- **Centered "Close" button**: stays horizontally centered when the box is resized.

---

## v1.31.3.0 — 2026-09-08

### "What's New" box — Integrated release notes

- The **CHANGELOG** is now embedded in the executable as a resource.
- A **What's New** dialog displays the changelog content, with formatting: headings, bold text, lists, and code.
- On startup, if the installed version is newer than the previously recorded version (comparing the first 3 numbers), the box opens automatically.
- Accessible at any time via the **Help > What's New...** menu.
- The seen version is recorded in the registry; the box won't reappear until the next update.

---

## v1.31.2.0 — 2026-09-08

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

## v1.31.1.0 — 2026-09-07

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

The version number is shown in the window title (e.g. `DebugView++ v1.31.2.0`) to confirm a build is up to date.

---

## v1.31.0.0 — unreleased

### New

- **PCRE2 filters**: the regular expressions of the filters are PCRE2 instead of `std::regex`. Lookbehind works: `(?<=id=)\d+` highlights only the number after `id=` (fixes #411), and so do lookahead, named groups and possessive quantifiers.
- Filtering is about 3 times faster (150000 lines in 60 ms instead of 200 ms).
- A pattern that backtracks without end no longer freezes the window, it counts as "no match".
- Patterns are written as before, except for the rare differences between the two syntaxes. An invalid pattern is reported when you press OK in the filter dialog, with the position of the problem; PCRE2 syntax: https://www.pcre.org/current/doc/html/pcre2syntax.html
- Highlighting of token filters is case insensitive like the filter itself.
- The Quick Filter of this branch uses the same PCRE2 engine as the filters.

### Fixes

- **Fix**: after "Reset View to this line" the offset time (the Time column when it does not show the clock time) is relative to that line, it starts at 0.000000 again (fixes #282).

## v1.30.0.0 — 2026-10-18

### New

- The configuration (`.dbconf`) and the filter files are saved as JSON. Files of older versions (XML) are still read: they are converted when loaded and the old file is kept as `.archived`.

### Fixes

- **Fix**: the window froze while a large amount of debug output was received (2 million lines took 30 seconds), it responds immediately now.
- **Fix**: `DebugViewConsole -u` crashed, it sends a default test message now.

### Build

- boost is no longer used: the build does not download it any more, the unit tests use GoogleTest (fetched by CMake when it configures).
- Releases are made with `utils/release.py` (clean build, git tag, zip and GitHub release); see the top of the script.

## v1.22.0.0 — 2026-10-18

### New

- The whole message is shown in a tooltip when hovering the Message column (fixes #372).
- Changes of the filters of a view can be undone with Ctrl+Z and redone with Ctrl+Y (or Ctrl+Shift+Z) while the log has the focus, also in the View menu: adding a filter with Ctrl+E, Ctrl+I, Ctrl+H, Ctrl+K, excluding lines, adding process filters and the filter dialog (fixes #278).
- **Dark theme** (simple **Options > Dark Theme** entry) for the log: dark background, text, selection and match colors, dark header and scrollbars and a dark title bar. It is remembered between runs. The menu, toolbar and status bar were drawn by Windows and kept their colors (fixes #368).
- **Note**: this simple entry is replaced in this branch by the full Auto/Dark/Light theme of versions 1.31.1.0 to 1.31.8.0 (menus, toolbar, status bar, tabs...); the old `DarkTheme` registry value is migrated to the new theme setting.
- DebugView++ is per-monitor DPI aware: on a monitor with scaling (125%, 150%, ...) it is no longer stretched (blurry) by Windows, the font and columns are scaled and are scaled again when the window is moved to another monitor (fixes #321). The toolbar icons are not scaled yet.
- Pressing Enter in the log view sends an Enter to the stdin of the processes that DebugView++ is running (for batch files with `pause`, or programs that wait for Enter) (fixes #293).
- The command line of a process is logged with its "has terminated" message (fixes #401); this needs Windows 8.1 or later.
- Documentation: `doc/views.md` (Views, filters and the log buffer) explains what a view is, how filters apply to views (not to the memory buffer), and how reset view, reset to line and clear view work (fixes #316).

### Fixes

- **Fix**: dropping an empty file on the window no longer fails, it is tailed until content appears.
- **Fix**: Copy View is faster for a large log: when the filters are not changed in the dialog, the lines of the view are copied instead of filtering the whole log buffer again (fixes #284).
- **Fix**: the history size (Log, History...) works: the oldest messages are removed when there are more, in blocks of 400, and the setting is remembered between runs (fixes #409).
- **Fix**: the width and order of the columns, as changed by the user, are saved in the dbconf (and in the settings) and are kept when columns are shown or hidden (fixes #346).
- **Fix**: DebugViewConsole (and DebugView++) can run as a Windows service: in session 0 the global `DBWIN_BUFFER` is the same as the local one, so no second reader is created (fixes #349).
- **Fix**: the status bar shows "Searching", "Found" or "Not found" for the text being searched, as soon as the search starts and ends (fixes #366).

## v1.21.0.0 — 2026-10-18

### New

- New command-line argument `/delay:<milliseconds>` to deliberately slow down every process that calls `OutputDebugString` (fixes #400).
- UTF-8 messages are decoded properly (falling back to the ANSI code page for invalid UTF-8) and a leading UTF-8 BOM is stripped, contributed by Shan Zhou (#425).
- Kernel messages: the driver is now loaded with `NtLoadDriver` and is placed in `System32\drivers` (it was `System32\driver`), a different driver file is replaced, and failures give a clear error message, thanks to x64bugreport (#413).
- Kernel messages: fixed lost messages caused by the 1Hz poll rate and stale capture state on start/stop, contributed by Jiahe Wang.

### Fixes

- **Fix** (#415): lines longer than ~2340 characters were invisible (GDI cannot draw text wider than 32767 pixels); selecting text in such lines works too.
- **Fix** (#301): loading a DebugView++ logfile no longer replaces the process names with the filename.
- **Fix**: wildcard filters: `?` matches exactly one character instead of also matching nothing.
- **Fix**: a crash when a tailed file disappears or is rotated.
- **Fix**: lines from tailed Sysinternals and DebugView++ logfiles occasionally being parsed as plain text (a race when the file reader started).
- **Fix**: an out-of-bounds read when receiving a short message from a Dbgview agent.
- **Fix**: a data race between adding/removing log sources and processing messages, and a process handle leak for messages of removed sources.
- **Fix**: timestamps going back a day after midnight in Sysinternals logfiles saved in a US region format, which also failed for logs spanning more than a month.

### Tests and build

- More reliable tests (tailing tests no longer depend on fixed sleeps), contributed by Shan Zhou; stricter `Str()`/`WStr()` conversions that no longer print a pointer instead of text.
- Build: all compiler and linker warnings are errors now, third party headers are included as SYSTEM, vscode settings and recommended extensions were added, and CI was updated.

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
