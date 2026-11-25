# /// script
# requires-python = ">=3.11"
# dependencies = ["mcp>=2,<3"]
# ///
"""MCP server that lets an AI agent start DebugView++ and read the OutputDebugString logs it captures.

Phase 1: the capture is a headless DebugViewConsole writing a .dblog file, the logs are read from that file. See README.md.
Run it with `uv run --script server.py` (uv installs the dependency declared above on the first run).
"""

from __future__ import annotations

import collections
import csv
import io
import json
import os
import re
import shutil
import subprocess
import time
from datetime import datetime, timedelta
from pathlib import Path
from typing import Any

from mcp.server import MCPServer
from mcp.server.mcpserver.exceptions import ToolError

REPO = Path(__file__).resolve().parents[2]
DATA = Path(os.environ.get("DBGV_DATA_DIR") or Path(os.environ.get("LOCALAPPDATA") or Path.home()) / "DebugViewPP-MCP")
STATE = DATA / "sessions.json"
CONSOLE, GUI = "DebugViewConsole.exe", "Debugviewpp.exe"
ENC = "mbcs" if os.name == "nt" else "utf-8"  # the log file holds the ANSI bytes of OutputDebugString
NO_WINDOW, DETACHED, NEW_GROUP = 0x08000000, 0x00000008, 0x00000200
SUSPICIOUS = re.compile(r"error|exception|fail|crash|assert|timeout|warn|fatal", re.IGNORECASE)

mcp = MCPServer(
    "dbgv",
    instructions=(
        "DebugView++ logs (OutputDebugString of every process of the Windows session). Typical flow: dbgv_start (mode console) -> reproduce "
        "the problem -> dbgv_summary (which processes wrote, how much, when, which repeated messages, how many errors) -> dbgv_get_logs with "
        "filters (process, exclude_process, pid, include, exclude, since/until, or around + window). Incremental reading: take cursor='end' "
        "before an action, then call again with the returned next_cursor (wait_seconds waits for new lines). Only one reader of the debug "
        "output can run per Windows session: dbgv_status shows who holds it."
    ),
)


# ---------------------------------------------------------------- processes and state


def _bin(exe: str) -> str:
    for folder in (os.environ.get("DBGV_BIN_DIR"), REPO / "bin" / "Release", REPO / "bin"):
        if folder and (Path(folder) / exe).is_file():
            return str(Path(folder) / exe)
    found = shutil.which(exe)
    if found:
        return found
    raise ToolError(f"{exe} not found: build the repository (bin/Release) or set DBGV_BIN_DIR")


def _tasklist(*flt: str) -> list[tuple[str, int]]:
    out = subprocess.run(["tasklist", "/FO", "CSV", "/NH", *flt], capture_output=True, text=True, creationflags=NO_WINDOW).stdout
    return [(r[0], int(r[1])) for r in csv.reader(io.StringIO(out)) if len(r) >= 2 and r[1].isdigit()]


def _alive(sess: dict) -> bool:
    exe = CONSOLE if sess["mode"] == "console" else GUI
    return any(pid == sess["pid"] and img.lower() == exe.lower() for img, pid in _tasklist("/FI", f"PID eq {sess['pid']}"))


def _load() -> dict[str, dict]:
    try:
        return json.loads(STATE.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return {}


def _save(sessions: dict[str, dict]) -> None:
    DATA.mkdir(parents=True, exist_ok=True)
    tmp = STATE.with_suffix(".tmp")
    tmp.write_text(json.dumps(sessions, indent=1), encoding="utf-8")
    tmp.replace(STATE)


def _foreign(sessions: dict[str, dict]) -> list[dict]:
    """DebugView++ processes that this server did not start: each one may hold the (single) reader of the debug output."""
    ours = {s["pid"] for s in sessions.values()}
    return [{"image": img, "pid": pid} for exe in (CONSOLE, GUI) for img, pid in _tasklist("/FI", f"IMAGENAME eq {exe}") if pid not in ours]


# ---------------------------------------------------------------- log file
# A record is "offset<TAB>YYYY/MM/DD HH:MM:SS.mmm<TAB>pid<TAB>process<TAB>message" (local time). The time stays a string: in that
# fixed-width format the text order is the time order, so dates are compared as text (fast), never parsed in the hot path.


def _parse(raw: bytes) -> dict | None:
    parts = raw.decode(ENC, errors="replace").rstrip("\r\n").split("\t", 4)
    if len(parts) < 5 or len(parts[1]) != 23 or parts[1][4] != "/" or not parts[2].isdigit():
        return None
    return {"time": parts[1], "pid": int(parts[2]), "process": parts[3], "message": parts[4]}


def _records(path: str, offset: int):
    """Yields (record, offset after it). A line that is not finished yet (no newline) is not consumed; a line that is not a record
    (a message that holds a newline) continues the previous message.
    shortcut: a continuation that is written after the record was yielded is lost, acceptable for the rare multi-line messages."""
    with open(path, "rb") as f:
        f.seek(offset)
        pending, end = None, offset
        while True:
            raw = f.readline()
            if not raw or not raw.endswith(b"\n"):
                break
            rec = _parse(raw)
            if rec is None:
                if pending is not None:
                    pending["message"] += "\n" + raw.decode(ENC, errors="replace").rstrip("\r\n")
                    end = f.tell()
                continue
            if pending is not None:
                yield pending, end
            pending, end = rec, f.tell()
        if pending is not None:
            yield pending, end


def _first_at_or_after(path: str, key: str) -> int:
    """Offset of the first record whose time is >= key (binary search: the lines are in chronological order)."""
    size = os.path.getsize(path)
    lo, hi = 0, size
    with open(path, "rb") as f:
        while lo < hi:
            mid = (lo + hi) // 2
            f.seek(max(mid - 1, 0))
            if mid and f.read(1) != b"\n":
                f.readline()  # mid is inside a line: skip its end (when mid is a line start, that line is kept)
            elif not mid:
                f.seek(0)
            start = f.tell()
            raw = f.readline()
            rec = _parse(raw) if raw else None
            if not raw or start >= hi:
                hi = mid
            elif rec is None or rec["time"] < key:
                lo = f.tell()
            else:
                hi = mid
        if lo and lo < size:  # make lo a line start
            f.seek(lo - 1)
            if f.read(1) != b"\n":
                f.readline()
                lo = f.tell()
    return min(lo, size)


def _end_offset(path: str) -> int:
    """Offset after the last finished line (a line that is being written is not counted)."""
    size = os.path.getsize(path)
    with open(path, "rb") as f:
        n = min(size, 1 << 20)
        f.seek(size - n)
        cut = f.read(n).rfind(b"\n")
    return size - n + cut + 1 if cut >= 0 else 0


def _key(dt: datetime) -> str:
    return dt.strftime("%Y/%m/%d %H:%M:%S.") + f"{dt.microsecond // 1000:03d}"


def _duration(text: str) -> timedelta:
    m = re.fullmatch(r"(\d+)([smhd])", text.strip())
    if not m:
        raise ToolError(f"invalid duration {text!r}: use 30s, 10m, 2h or 1d")
    return timedelta(seconds=int(m[1]) * {"s": 1, "m": 60, "h": 3600, "d": 86400}[m[2]])


def _when(text: str | None) -> datetime | None:
    """ISO 8601 (a time without offset is local time) or relative: -30s, -10m, -2h, -1d."""
    if not text:
        return None
    if text.strip().startswith("-"):
        return datetime.now() - _duration(text.strip()[1:])
    try:
        dt = datetime.fromisoformat(text.strip().replace("/", "-"))
    except ValueError as e:
        raise ToolError(f"invalid date {text!r}: use ISO 8601 (2026-11-10T14:30:00) or relative (-10m)") from e
    return dt.astimezone().replace(tzinfo=None) if dt.tzinfo else dt


def _range(since: str | None, until: str | None, around: str | None, window: str) -> tuple[str | None, str | None]:
    if around:
        centre, half = _when(around), _duration(window)
        return _key(centre - half), _key(centre + half)
    t0, t1 = _when(since), _when(until)
    return (_key(t0) if t0 else None), (_key(t1) if t1 else None)


def _matcher(terms: list[str] | None, regex: bool):
    if not terms:
        return None
    if regex:
        pats = [re.compile(t, re.IGNORECASE) for t in terms]
        return lambda s: any(p.search(s) for p in pats)
    low = [t.lower() for t in terms]
    return lambda s: any(t in s.lower() for t in low)


def _session(name: str) -> dict:
    sess = _load().get(name)
    if not sess:
        raise ToolError(f"no session named {name!r}: call dbgv_start first (dbgv_status lists the sessions)")
    if sess["mode"] != "console":
        raise ToolError("the logs of a GUI session are not readable through this server (phase 2): start a console session")
    return sess


def _scan(sess: dict, key0: str | None, key1: str | None, cursor: str | None):
    """Yields (segment index, offset, record). record is None for the position where a segment starts being read."""
    seg_i, offset = (int(x) for x in cursor.split(":")) if cursor else (0, 0)
    for i in range(seg_i, len(sess["segments"])):
        path = sess["segments"][i]
        if not os.path.exists(path):
            continue
        start = offset if (cursor and i == seg_i) else (_first_at_or_after(path, key0) if key0 else 0)
        yield i, start, None
        for rec, end in _records(path, start):
            if key1 and rec["time"] > key1:
                return
            if rec["pid"] == 0 and rec["process"] == "DebugView++.exe" and rec["message"].startswith("File Identification Header"):
                yield i, end, None  # the header DebugViewConsole writes at the top of every file is not a log line
                continue
            yield i, end, rec


def _iso(key: str) -> str:
    return key.replace("/", "-", 2).replace(" ", "T")


# ---------------------------------------------------------------- capture


def _start_console(name: str, sessions: dict[str, dict], include, exclude, include_process, exclude_process) -> dict:
    # the name becomes a file name under DATA/logs: no separator, no ".." (it comes from the MCP caller)
    if not re.fullmatch(r"[A-Za-z0-9_-]{1,40}", name):
        raise ToolError(f"invalid session name {name!r}: use 1 to 40 letters, digits, '-' or '_'")
    DATA.mkdir(parents=True, exist_ok=True)
    stamp = time.strftime("%Y%m%d-%H%M%S")
    segment = DATA / "logs" / f"{name}-{stamp}.dblog"
    segment.parent.mkdir(parents=True, exist_ok=True)
    out = segment.with_suffix(".out")
    args = [_bin(CONSOLE), "-a", "-f", "-d", str(segment)]  # -f: flush every 250 ms, so that the file can be read while capturing
    for flag, values in (("-i", include), ("-e", exclude), ("--include-process", include_process), ("--exclude-process", exclude_process)):
        for v in values or []:
            args += [flag, v]
    with open(out, "wb") as o:
        proc = subprocess.Popen(args, stdin=subprocess.DEVNULL, stdout=o, stderr=subprocess.STDOUT, creationflags=DETACHED | NEW_GROUP)
    deadline = time.time() + 4
    while time.time() < deadline:
        text = out.read_text(errors="replace")
        if proc.poll() is not None:
            raise ToolError(f"DebugViewConsole ended at once (code {proc.returncode}): {text.strip() or 'no output'}")
        if "Listening for OutputDebugString" in text and segment.exists():
            break
        time.sleep(0.1)
    else:
        proc.terminate()
        raise ToolError("DebugViewConsole did not start capturing within 4 s: " + out.read_text(errors="replace").strip())
    old = sessions.get(name, {})
    sess = {
        "mode": "console", "pid": proc.pid, "started": datetime.now().isoformat(timespec="seconds"),
        "segments": old.get("segments", []) + [str(segment)],
        "filters": {"include": include or [], "exclude": exclude or [], "include_process": include_process or [], "exclude_process": exclude_process or []},
    }
    sessions[name] = sess
    _save(sessions)
    return sess


def _stop(sess: dict) -> str:
    if not _alive(sess):
        return "was not running"
    if sess["mode"] == "console":
        # -x signals every DebugViewConsole instance (named event): the capture closes its file cleanly
        subprocess.run([_bin(CONSOLE), "-x"], capture_output=True, creationflags=NO_WINDOW, timeout=15)
        wait = 8
    else:
        subprocess.run(["taskkill", "/PID", str(sess["pid"])], capture_output=True, creationflags=NO_WINDOW)  # WM_CLOSE, not a kill
        wait = 15
    for _ in range(wait * 10):
        if not _alive(sess):
            return "stopped"
        time.sleep(0.1)
    raise ToolError(f"process {sess['pid']} is still running after {wait} s")


def _describe(name: str, sess: dict) -> dict:
    info: dict[str, Any] = {"name": name, "mode": sess["mode"], "pid": sess["pid"], "running": _alive(sess), "started": sess["started"]}
    if sess["mode"] == "console":
        info["filters"] = sess["filters"]
        info["segments"] = [{"file": p, "bytes": os.path.getsize(p) if os.path.exists(p) else None} for p in sess["segments"]]
    return info


@mcp.tool()
def dbgv_start(
    name: str = "default",
    mode: str = "console",
    include: list[str] | None = None,
    exclude: list[str] | None = None,
    include_process: list[str] | None = None,
    exclude_process: list[str] | None = None,
    config: str | None = None,
    tab: str | None = None,
    minimized: bool = False,
    replace: bool = False,
) -> dict:
    """Start DebugView++. mode "console": headless capture into a file that dbgv_get_logs and dbgv_summary read. The include/exclude/
    include_process/exclude_process arguments are CAPTURE filters (a line that does not pass is never written, so leave them empty to keep
    everything and filter when reading). mode "gui": starts Debugviewpp.exe (optional config = a .dbconf session file, tab = tab to select,
    minimized); its logs cannot be read by this server yet. Only one reader of the debug output can run per Windows session: if another
    DebugView++ runs, the call fails and names it. replace=true restarts a session of the same name."""
    if mode not in ("console", "gui"):
        raise ToolError("mode must be 'console' or 'gui'")
    sessions = _load()
    current = sessions.get(name)
    if current and _alive(current):
        if not replace:
            raise ToolError(f"session {name!r} is already running (pid {current['pid']}): use replace=true, dbgv_set_filters or dbgv_stop")
        _stop(current)
    others = _foreign({k: v for k, v in sessions.items() if k != name})
    if others and not (mode == "gui" and all(o["image"].lower() == GUI.lower() for o in others)):
        raise ToolError(f"another DebugView++ process runs and may hold the debug output reader: {others}. Stop it first (dbgv_status shows it).")
    if mode == "console":
        return _describe(name, _start_console(name, sessions, include, exclude, include_process, exclude_process)) | {"started_now": True}
    args = [_bin(GUI)] + (["/min"] if minimized else []) + ([f"/tab:{tab}"] if tab else []) + ([config] if config else [])
    proc = subprocess.Popen(args, stdin=subprocess.DEVNULL, creationflags=DETACHED | NEW_GROUP)
    time.sleep(1.5)
    if proc.poll() is not None and not others:  # a second launch hands over to the running instance and exits at once
        raise ToolError(f"Debugviewpp.exe ended at once (code {proc.returncode})")
    pid = others[0]["pid"] if others else proc.pid
    sessions[name] = {"mode": "gui", "pid": pid, "started": datetime.now().isoformat(timespec="seconds")}
    _save(sessions)
    return _describe(name, sessions[name]) | {"started_now": not others, "note": "GUI mode: logs are not readable through this server (phase 2)"}


@mcp.tool()
def dbgv_set_filters(
    name: str = "default",
    include: list[str] | None = None,
    exclude: list[str] | None = None,
    include_process: list[str] | None = None,
    exclude_process: list[str] | None = None,
) -> dict:
    """Change the CAPTURE filters of a console session: the capture is stopped and restarted into a new log segment (a gap of about a
    second, the earlier lines stay readable). An empty list removes that filter. To narrow what you READ, use the filters of dbgv_get_logs
    instead: they lose nothing."""
    sessions = _load()
    sess = sessions.get(name)
    if not sess or sess["mode"] != "console":
        raise ToolError(f"no console session named {name!r}")
    _stop(sess)
    return _describe(name, _start_console(name, sessions, include, exclude, include_process, exclude_process)) | {"restarted": True}


@mcp.tool()
def dbgv_stop(name: str = "default") -> dict:
    """Stop a session. A console capture is stopped with -x, which signals EVERY running DebugViewConsole instance; the GUI gets WM_CLOSE.
    The log files are kept and stay readable."""
    sessions = _load()
    if name not in sessions:
        raise ToolError(f"no session named {name!r}")
    return {"name": name, "result": _stop(sessions[name])}


@mcp.tool()
def dbgv_status() -> dict:
    """Sessions started through this server (running or not, with their log files) and DebugView++ processes started by someone else,
    which may hold the single reader of the debug output."""
    sessions = _load()
    described = [_describe(n, s) for n, s in sessions.items()]
    foreign = _foreign(sessions)
    hint = "no session: call dbgv_start" if not described else ("a DebugView++ process that this server did not start is running: it may block dbgv_start" if foreign else "ok")
    return {"sessions": described, "foreign_processes": foreign, "hint": hint, "data_dir": str(DATA)}


# ---------------------------------------------------------------- reading


def _read(sess, key0, key1, cursor, limit, inc, exc, prc, xprc, pids, tail, max_chars, budget):
    out: collections.deque = collections.deque(maxlen=limit if tail else None)
    scanned, size, truncated = 0, 0, False
    last = (int(cursor.split(":")[0]), int(cursor.split(":")[1])) if cursor else (0, 0)
    for i, end, rec in _scan(sess, key0, key1, cursor):
        if rec is None:
            last = (i, end)
            continue
        msg = rec["message"]
        keep = not (
            (inc and not inc(msg)) or (exc and exc(msg)) or (prc and not prc(rec["process"])) or (xprc and xprc(rec["process"]))
            or (pids and rec["pid"] not in pids)
        )
        if keep:
            msg = msg if len(msg) <= max_chars else msg[:max_chars] + "...[truncated]"
            if not tail and (len(out) >= limit or (out and size + len(msg) + 60 > budget)):
                truncated = True  # this line is not consumed: the cursor stays after the previous one
                break
        scanned += 1
        last = (i, end)
        if keep:
            out.append({"time": rec["time"], "pid": rec["pid"], "process": rec["process"], "message": msg})
            size += len(msg) + 60
    if tail:
        while len(out) > 1 and sum(len(r["message"]) + 60 for r in out) > budget:
            out.popleft()
    return list(out), scanned, truncated, f"{last[0]}:{last[1]}"


@mcp.tool()
def dbgv_get_logs(
    name: str = "default",
    since: str | None = None,
    until: str | None = None,
    around: str | None = None,
    window: str = "30s",
    cursor: str | None = None,
    limit: int = 200,
    include: list[str] | None = None,
    exclude: list[str] | None = None,
    process: list[str] | None = None,
    exclude_process: list[str] | None = None,
    pid: list[int] | None = None,
    regex: bool = False,
    tail: bool = False,
    format: str = "text",
    wait_seconds: float = 0,
    max_message_chars: int = 2000,
    max_total_chars: int = 30000,
) -> dict:
    """Read the logs of a console session. When to use: after dbgv_summary told you which processes and periods matter.
    TIME: since/until are ISO 8601 (a time without offset is local time) or relative (-30s, -10m, -2h, -1d); around + window (default 30s)
    reads the lines around one moment, for example around an error time. FILTERS (all combine): include = keep lines whose message contains ANY
    of the terms (case-insensitive; regular expressions with regex=true); exclude = drop lines that contain ANY term; process = keep lines
    whose process name contains ANY of these (see dbgv_summary for the names); exclude_process = drop them; pid = keep these process ids.
    INCREMENTAL READ: cursor="end" returns nothing but the position of now; pass the returned next_cursor to the next call to get only
    what is new; wait_seconds (max 60) waits for new lines when there are none. SIZE: limit lines (max 5000) and max_total_chars protect
    your context; truncated=true means there is more, continue with next_cursor. tail=true keeps the LAST lines of the range instead of
    the first ones. format "text" (compact, default): one line per record "HH:MM:SS.mmm [process pid] message"; "json": a list of objects."""
    if format not in ("text", "json"):
        raise ToolError("format must be 'text' or 'json'")
    sess = _session(name)
    limit = max(1, min(limit, 5000))
    key0, key1 = _range(since, until, around, window)
    inc, exc, prc, xprc = _matcher(include, regex), _matcher(exclude, regex), _matcher(process, False), _matcher(exclude_process, False)
    pids = set(pid or [])
    if cursor == "end":
        path = sess["segments"][-1]
        return {"name": name, "count": 0, "truncated": False, "next_cursor": f"{len(sess['segments']) - 1}:{_end_offset(path) if os.path.exists(path) else 0}"}
    deadline = time.time() + max(0.0, min(wait_seconds, 60))
    while True:
        rows, scanned, truncated, nxt = _read(sess, key0, key1, cursor, limit, inc, exc, prc, xprc, pids, tail, max_message_chars, max_total_chars)
        if rows or tail or time.time() >= deadline:
            break
        cursor = nxt  # nothing yet: look again from where this read stopped
        time.sleep(0.5)
    result: dict[str, Any] = {"name": name, "count": len(rows), "scanned": scanned, "truncated": truncated, "next_cursor": nxt}
    days = {r["time"][:10] for r in rows}
    if format == "json":
        result["lines"] = [{"time": _iso(r["time"]), "pid": r["pid"], "process": r["process"], "message": r["message"]} for r in rows]
    else:
        if len(days) == 1:
            result["date"] = _iso(next(iter(days))[:10] + " 00:00:00.000")[:10]
        result["text"] = "\n".join(
            f"{r['time'][11:] if len(days) == 1 else _iso(r['time']).replace('T', ' ')} [{r['process']} {r['pid']}] {r['message']}" for r in rows
        )
    return result


@mcp.tool()
def dbgv_summary(
    name: str = "default",
    since: str | None = None,
    until: str | None = None,
    around: str | None = None,
    window: str = "30s",
    top: int = 10,
    max_lines: int = 2_000_000,
) -> dict:
    """Overview of a console session before reading it, to choose filters without fetching lines: total lines, first and last time, lines
    per period (rate), the processes that wrote (name, pids, lines, first/last time), the most frequent messages (digits and hex numbers
    replaced by #, with one example), and how many lines look like errors or warnings (error, exception, fail, crash, assert, timeout, warn,
    fatal) in total and per process, with the first and last one. Same time arguments as dbgv_get_logs. max_lines bounds the scan
    (partial=true when it was reached)."""
    sess = _session(name)
    key0, key1 = _range(since, until, around, window)
    total, first, last, partial = 0, None, None, False
    procs: dict[str, dict] = {}
    patterns: collections.Counter = collections.Counter()
    examples: dict[str, str] = {}
    seconds: collections.Counter = collections.Counter()
    bad_total, bad_by_proc, bad_first, bad_last = 0, collections.Counter(), None, None
    number = re.compile(r"0x[0-9a-fA-F]+|\d+")
    for _, _, rec in _scan(sess, key0, key1, None):
        if rec is None:
            continue
        if total >= max_lines:
            partial = True
            break
        total += 1
        t = rec["time"]
        first = first or t
        last = t
        seconds[t[:19]] += 1
        p = procs.setdefault(rec["process"], {"process": rec["process"], "pids": set(), "lines": 0, "first": t, "last": t})
        p["pids"].add(rec["pid"])
        p["lines"] += 1
        p["last"] = t
        pat = number.sub("#", rec["message"])[:120]
        if pat in patterns or len(patterns) < 20000:  # bounded memory
            patterns[pat] += 1
            examples.setdefault(pat, rec["message"][:200])
        if SUSPICIOUS.search(rec["message"]):
            bad_total += 1
            bad_by_proc[rec["process"]] += 1
            bad_first = bad_first or {"time": _iso(t), "process": rec["process"], "message": rec["message"][:300]}
            bad_last = {"time": _iso(t), "process": rec["process"], "message": rec["message"][:300]}
    rate: list[dict] = []
    if seconds:
        t0 = datetime.strptime(min(seconds), "%Y/%m/%d %H:%M:%S")
        span = (datetime.strptime(max(seconds), "%Y/%m/%d %H:%M:%S") - t0).total_seconds() + 1
        width = max(1, int(-(-span // 12)))  # at most 12 periods
        buckets: collections.Counter = collections.Counter()
        for sec, n in seconds.items():
            buckets[int((datetime.strptime(sec, "%Y/%m/%d %H:%M:%S") - t0).total_seconds() // width)] += n
        rate = [{"from": (t0 + timedelta(seconds=b * width)).isoformat(), "seconds": width, "lines": n} for b, n in sorted(buckets.items())]
    return {
        "name": name, "total_lines": total, "partial": partial, "first": _iso(first) if first else None, "last": _iso(last) if last else None,
        "rate": rate,
        "processes": sorted(
            ({**p, "pids": sorted(p["pids"]), "first": _iso(p["first"]), "last": _iso(p["last"])} for p in procs.values()), key=lambda p: -p["lines"]
        ),
        "top_messages": [{"count": n, "pattern": pat, "example": examples[pat]} for pat, n in patterns.most_common(max(1, top))],
        "suspicious": {"lines": bad_total, "by_process": dict(bad_by_proc.most_common()), "first": bad_first, "last": bad_last},
    }


if __name__ == "__main__":
    mcp.run()
