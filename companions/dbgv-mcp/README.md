# DebugView++ MCP server (`dbgv`)

Lets an AI agent (Claude Code) start DebugView++ and read the `OutputDebugString` logs of the Windows session, with filters by
process, text and date. Phase 1: the capture is a headless `DebugViewConsole.exe` writing a `.dblog` file, and the server reads that file.

## Install in Claude Code

Prerequisites: [`uv`](https://docs.astral.sh/uv/) and the `claude` CLI in `PATH`, and the repository built (`bin\Release\DebugViewConsole.exe`,
`Debugviewpp.exe`). From the root of the repository:

```powershell
pwsh companions\dbgv-mcp\install.ps1            # user scope: every project, no approval prompt (default)
pwsh companions\dbgv-mcp\install.ps1 -Scope project   # .mcp.json of the repository, shared (each user approves it once)
pwsh companions\dbgv-mcp\install.ps1 -Uninstall
```

The script calls `claude mcp add` and checks the connection (`claude mcp get`). Restart Claude Code sessions that were already open: tools
are listed at startup. `uv run --script` installs the dependency of `server.py` (`mcp>=2,<3`, see its header) on the first start.

Environment variables of the server: `DBGV_BIN_DIR` (folder of the executables, default `bin\Release` of the repository),
`DBGV_DATA_DIR` (sessions and logs, default `%LOCALAPPDATA%\DebugViewPP-MCP`).

## How an agent finds out how to use it

Nothing to write for the agent: Claude Code lists the tool names and the `instructions` of the server at startup and fetches a tool's
description and parameter schema when it needs it (MCP tool search). The `instructions` in `server.py` give the flow, each tool description
says when to use it. A fresh agent given only "a server named dbgv is installed" discovered the tools and used them in the right order
(`dbgv_start`, `dbgv_status`, `dbgv_summary`, `dbgv_stop`).

## Tools

| Tool | Use |
|---|---|
| `dbgv_start` | Start DebugView++: `mode="console"` (headless capture, logs readable) or `mode="gui"` (window, optional `.dbconf` session, `/tab`, `/min`). Capture filters: `include`, `exclude`, `include_process`, `exclude_process`. |
| `dbgv_status` | Sessions, their log files, and DebugView++ processes started by someone else (they may hold the reader). |
| `dbgv_summary` | Before reading: lines, period, rate, the processes that wrote, the most frequent messages (numbers replaced by `#`), error/warning counts per process. |
| `dbgv_get_logs` | Read: `since`/`until` (ISO 8601 or `-10m`), `around` + `window`, `process`, `exclude_process`, `pid`, `include`, `exclude`, `regex`, `tail`, `cursor` (`"end"` = from now, then `next_cursor`), `wait_seconds`, `format` (`text` compact or `json`), size limits. |
| `dbgv_set_filters` | Change the capture filters (restart into a new segment; the earlier lines stay readable). |
| `dbgv_stop` | Stop a session (the logs stay readable). |

Typical use: `dbgv_start` -> `dbgv_get_logs(cursor="end")` -> run the scenario -> `dbgv_get_logs(cursor=<next_cursor>, wait_seconds=10)` or
`dbgv_summary(since="-5m")` then `dbgv_get_logs(process=["myapp"], include=["error"], since="-5m")`.

## Limits to know

- **One reader of the debug output per Windows session**: the GUI and the console cannot capture at the same time, nor can another viewer
  (Sysinternals DebugView). `dbgv_start` refuses to start and names the other DebugView++ process.
- **Logs of a GUI session cannot be read** by this server (the GUI has no control channel yet): use `mode="console"` to read.
- Capture filters are DebugView++'s own and permanent for the lines they drop; filters of `dbgv_get_logs` lose nothing.
- `dbgv_stop` uses `DebugViewConsole -x`, which signals **every** running DebugViewConsole instance.
- A console capture file grows without limit (no rotation yet), and the processes of other accounts show their name only when the capture
  runs elevated.
- The logs contain everything the programs of the session write with `OutputDebugString`, secrets included: the server is local, per user,
  and listens on nothing (stdio only).

## Tests

```powershell
uv run --script companions\dbgv-mcp\test_server.py                       # unit + stdio protocol; integration is skipped if another DebugView++ runs
$env:DBGV_TEST_CLOSE_OTHERS = '1'; uv run --script companions\dbgv-mcp\test_server.py   # integration closes it (WM_CLOSE) first
```
