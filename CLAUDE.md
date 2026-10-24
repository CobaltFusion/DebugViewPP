# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Build

La branche active est `develop` (v1.20). Build via CMake :

**Important :** le générateur `Visual Studio 18 2026` n'est supporté que par le CMake embarqué dans VS2026, pas par un CMake générique du `PATH` (ex: celui de Strawberry Perl, trop ancien). Utiliser le chemin complet si `cmake --version` sur le `PATH` est antérieur à la 4.x :
```
C:\Program Files\Microsoft Visual Studio\18\Enterprise\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe
```

```
# Génère la solution VS 2026 (une seule fois)
cmake -DCMAKE_INSTALL_PREFIX=install "-DCMAKE_GENERATOR_INSTANCE=C:\Program Files\Microsoft Visual Studio\18\Enterprise" -G "Visual Studio 18 2026" -A x64 -B vs2026 .

# Build (toutes les fois suivantes)
cmake --build vs2026 --config Release --parallel

# Rebuild complet
cmake --build vs2026 --config Release --parallel --clean-first
```

**Dépendance vcpkg (libarchive) :** l'import de jeux d'icônes ZIP/7z utilise libarchive, fournie par le manifeste `vcpkg.json` (triplet `x64-windows-static`, CRT statique). Le `CMakeLists.txt` racine choisit lui-même le toolchain vcpkg, dans l'ordre : `-DCMAKE_TOOLCHAIN_FILE` explicite, `VCPKG_ROOT`, `VCPKG_INSTALLATION_ROOT` (runners GitHub/Azure), puis le vcpkg livré avec Visual Studio (`<CMAKE_GENERATOR_INSTANCE>\VC\vcpkg`, d'où l'importance de `-DCMAKE_GENERATOR_INSTANCE` dans la commande de configuration ci-dessus). Le premier configure compile zlib, liblzma et libarchive (environ 5 minutes) ; les suivants réutilisent le cache binaire vcpkg (`%LOCALAPPDATA%\vcpkg\archives`). Version actuelle : libarchive 3.8.9 (baseline du manifeste). Si le proxy d'entreprise bloque le téléchargement de `pkgconf` depuis les miroirs msys2 (HTTP 403), définir `VCPKG_OVERLAY_TRIPLETS` vers un dossier contenant une copie de `x64-windows-static.cmake` où `PKGCONFIG` pointe vers un `pkgconf.exe` déjà installé.
Le pre-build tue automatiquement `Debugviewpp.exe` si en cours et le redémarre en post-build. L'exécutable principal est produit dans `bin/Release/Debugviewpp.exe`.

Après un déplacement du répertoire du dépôt (ou changement de jonction), `vs2026/CMakeCache.txt` garde l'ancien chemin absolu et le build échoue avec `CMake Error: The current CMakeCache.txt directory ... is different than the directory ... where CMakeCache.txt was created`. `vs2026/` est listé dans `.gitignore` (entièrement régénérable) : le supprimer et relancer la commande de configuration ci-dessus résout le problème.

**Ancienne branche `master`** (v1.8) utilisait `DebugView++.sln` avec MSBuild direct — plus la branche courante.

## Run tests

```
bin\Release\DebugviewppTest.exe
bin\Release\CobaltFusionTest.exe
```

## Code formatting

Formatting is enforced with the bundled `utils/clang-format.exe` and the `application/_clang-format` config file. `utils/apply-clang-format.py` requires a file mask and takes no action without `/f` (otherwise it only lists matching files):

```
python utils\apply-clang-format.py application\*.* /s /f
```

Key style rules: 4-space indent (no tabs), column limit disabled, Allman-style brace wrapping (braces on their own line for classes/functions/control flow), pointer alignment left (`T*`), `SortIncludes: false`.

ATL/WTL message map macros (`BEGIN_MSG_MAP`, `BEGIN_UPDATE_UI_MAP`, etc.) are declared as `MacroBlockBegin/End` in the config to prevent clang-format from reformatting them.

## Architecture

**`develop` layout:** all source projects live under `application/` (e.g. `application/DebugViewpp/`, `application/DebugViewppLib/`); public headers live under `application/include/` (e.g. `application/include/DebugViewppLib/`). Paths below are relative to `application/` unless stated otherwise.

The codebase is split into layered static libraries with a strict dependency order:

```
DebugViewpp (WTL/ATL GUI, exe: Debugviewpp.exe)
DebugViewConsole (command-line)
    └── DebugViewppLib  (core logic, no UI)
            ├── CobaltFusion  (C++11 utilities, no Win32)
            ├── Win32Lib      (Win32-specific utilities)
            └── IndexedStorageLib  (compressed string storage)
```

### CobaltFusion (`include/CobaltFusion/`)

Platform-agnostic C++11/14 utilities. Key types:
- **Executor / TimedExecutor / ActiveExecutor** — active-object pattern (Sean Parent's "Concurrency" design): a thread-safe task queue executed on a dedicated thread. Used throughout to marshal work between threads without explicit locking.
- **ExecutorClient / ActiveExecutorClient** — RAII wrappers that post tasks to an Executor and manage lifetime.
- **CircularBuffer** — fixed-size ring buffer used for the in-memory log buffer.
- **SynchronizedQueue** — thread-safe queue backing the Executor.
- **Throttle** — rate-limits signal emissions (used to cap UI update callbacks).

### Win32Lib (`include/Win32/`, `Win32Lib/`)

Win32 wrappers: process management, registry, sockets, HANDLE RAII.

### IndexedStorageLib

Two indexed string storage strategies backed by Google Snappy compression (typically −50% RAM): `VectorStorage` and `SnappyStorage`.

### DebugViewppLib (`include/DebugViewppLib/`, `DebugViewppLib/`)

Core domain logic. Central classes:

**LogSource** (`LogSource.h`) — abstract base for every input source. Subclasses implement:
- `GetHandle()` — returns a Win32 HANDLE to wait on (or `INVALID_HANDLE_VALUE` for polled sources).
- `Notify()` — called when the handle is signaled; appends `Line`s to the shared `ILineBuffer`.
- `PreProcess(Line&)` — optional post-processing before a line reaches the view (e.g. resolving PID → process name).

Concrete sources: `DBWinReader` (Win32 OutputDebugString), `FileReader` / `AnyFileReader` / `BinaryFileReader` (file tailing), `PipeReader`, `SocketReader` (UDP), `DbgviewReader` (Sysinternals agent), `ProcessReader`.

**LogSources** (`LogSources.h`) — owns all active `LogSource` instances and runs a dedicated listening thread (`m_listenThread` via `ActiveExecutorClient`). Thread-safe add/remove uses two mutex-protected staging vectors (`m_sourcesScheduleToAdd`, `m_sourcesScheduledToRemove`) committed on each `Listen()` iteration. Emits a throttled `UpdateSignal` (boost::signals2) so the UI polls `GetLines()`.

**Line / LineBuffer / VectorLineBuffer** — the data model for a single captured log line and the buffer that flows from `LogSource` producers to `LogSources` consumers.

**Filter / LogFilter** — filter types (include, exclude, highlight, token, track, stop, once, beep) with regex support. Filters are per-view, not per-source.

### DebugViewpp (`DebugViewpp/`)

WTL/ATL GUI. All UI code lives here.

- **MainFrame** (`MainFrame.cpp`, 49 KB) — main window, menus, tab management, log source orchestration, settings persistence.
- **LogView** (`LogView.cpp`, 60 KB) — virtual list control displaying log lines with per-view filtering, highlighting, bookmarks, autoscroll, and search-as-you-type.
- **CLogViewTabItem2** — tab container wrapping a `LogView` with its filter set.
- **FilterDlg / FilterPage** — filter editing UI.
- **FilterBar** — quick-filter toolbar (ReBar band) driven by `QuickFilterState`, separate from the per-view `FilterDlg` filters.

### Dark theme / theming

Palette definitions (`ThemePalette`, `ThemeKind`) live in `DebugViewppLib` (`include/DebugViewppLib/ThemePalette.h`) so they're available without pulling in UI code. The UI layer (`DebugViewpp/`) builds on top:
- **ThemeState** — value types describing theme environment, override, and refresh decisions (`NativeProcessMode`, `ThemeEnvironment`, `ThemeRefreshReason/Decision`).
- **ThemeManager** — applies the active theme to the app and its windows.
- **DarkModeCompatibility** — detects OS dark-mode support (official DWM attribute on Windows 11 22000+ vs. legacy private APIs) per `NativeControlRole` (ListView, Header, Toolbar, Rebar, Tab, ...) and must be initialized before `CMainFrame` is created.

Dialogs (dark theme):
- **DarkDialogCore** (`DarkDialogCore.h/.cpp`) — stateless core (background, `WM_CTLCOLOR*`, push buttons, title bar, `ApplyTree`, dark painting of `SysTabControl32`). **CDarkDialogImpl<T, TBase>** (`DarkDialog.h`) is the mixin of the application dialogs: put `CHAIN_MSG_MAP(CDarkDialogImpl<T>)` first in the message map; it registers the window in `ThemeManager` (`ThemeWindowRegistry`) so an open dialog follows a theme change; override `OnThemeApplied()` for more.
- **System dialogs**: open/save use `IFileDialog` (`FileDialogs.h`, which is dark, unlike `CFileDialog`; the filter string is parsed by `FileDialogFilter`); message boxes go through `DarkMessageBox::Show` (a thread `WH_CBT` hook limited to the call); the font choice is `CFontPickerDlg` (the `ChooseFont` lists are painted with system colors and stay light); the color choice is `ColorDialog` (hook of WTL, `CDarkDialogImpl` on top).
- **Property grid**: `CPropertyGridCtrl::SetColors` and `OnInplaceCreated` (library `Libraries/PropertyGrid`), applied by `ApplyGridTheme` (`GridTheme.h`), which also paints the header of the grid in the dark theme.
- `utils/dark-dialog-audit.ps1 -Exe bin\Release\Debugviewpp.exe -OutDir <dir>` opens the dialogs in the dark theme and measures the share of light pixels (< 15 % expected); it exports and re-imports the registry key of the application.

### DPI

`CMainFrame::OnDpiChanged` ignores the message sent from `OnCreate` (the controls do not exist yet); the dialogs of the rebar (`FindDlg`, `FilterBar`) are scaled by Windows itself on a live change (`RescaleDialogForDpi` only updates the `CDialogResize` layout when the dialog font shows it); the widths of the rebar bands given in `OnCreate` are multiplied by `m_dpi / 96`.

### Namespaces

All library code lives in `namespace fusion::debugviewpp`. CobaltFusion utilities are in `namespace fusion`.

### Threading model

The `LogSources` listening loop runs on `m_listenThread` (an `ActiveExecutorClient`). The GUI runs on the UI thread via a `GuiExecutor`. Cross-thread communication goes through `IExecutor::Call` / `CallAsync` — never through raw shared state outside the Executor abstraction.

## graphify

This project has a knowledge graph at graphify-out/ with god nodes, community structure, and cross-file relationships.

Rules:
- For codebase questions, first run `graphify query "<question>"` when graphify-out/graph.json exists. Use `graphify path "<A>" "<B>"` for relationships and `graphify explain "<concept>"` for focused concepts. These return a scoped subgraph, usually much smaller than GRAPH_REPORT.md or raw grep output.
- If graphify-out/wiki/index.md exists, use it for broad navigation instead of raw source browsing.
- Read graphify-out/GRAPH_REPORT.md only for broad architecture review or when query/path/explain do not surface enough context.
- After modifying code, run `graphify update .` to keep the graph current (AST-only, no API cost).
