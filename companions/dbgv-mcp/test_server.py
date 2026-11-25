# /// script
# requires-python = ">=3.11"
# dependencies = ["mcp>=2,<3"]
# ///
"""Tests of the DebugView++ MCP server. Run: uv run --script test_server.py

Unit tests work on synthetic .dblog files. The integration tests start a real DebugViewConsole (skipped when it is not built, or when
another DebugView++ holds the debug output: set DBGV_TEST_CLOSE_OTHERS=1 to let the tests close it with WM_CLOSE first).
The protocol test starts the server over stdio like Claude Code does.
"""

import ctypes
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
from datetime import datetime, timedelta, timezone
from pathlib import Path
from unittest import mock

HERE = Path(__file__).resolve().parent
os.environ["DBGV_DATA_DIR"] = tempfile.mkdtemp(prefix="dbgv-mcp-test-")  # never touch the real state
sys.path.insert(0, str(HERE))
import server  # noqa: E402
from mcp.server.mcpserver.exceptions import ToolError  # noqa: E402

BASE = datetime(2026, 11, 10, 12, 0, 0)


def line(i: int, when: datetime, pid: int = 100, process: str = "app.exe", message: str | None = None) -> str:
    return f"0.{i:06d}\t{server._key(when)}\t{pid}\t{process}\t{message if message is not None else f'message {i}'}\n"


def write_log(path: Path, lines: list[str], tail: str = "") -> str:
    path.write_bytes(("".join(lines) + tail).encode("cp1252", errors="replace"))
    return str(path)


def fake_session(*segments: str) -> dict:
    return {"default": {"mode": "console", "pid": 1, "started": "x", "segments": list(segments), "filters": {}}}


class ParsingTests(unittest.TestCase):
    def test_parse_record(self):
        rec = server._parse(line(1, BASE, 42, "a b.exe", "hello\tworld").encode())
        self.assertEqual((rec["pid"], rec["process"], rec["message"], rec["time"]), (42, "a b.exe", "hello\tworld", "2026/11/10 12:00:00.000"))

    def test_parse_rejects_garbage(self):
        self.assertIsNone(server._parse(b"not a record\n"))
        self.assertIsNone(server._parse(b"0.1\tnot a date at all, not 23 \t1\tp\tm\n"))
        self.assertIsNone(server._parse(b"0.1\t2026/11/10 12:00:00.000\tx\tp\tm\n"))

    def test_when_relative_and_iso(self):
        self.assertAlmostEqual((datetime.now() - server._when("-10m")).total_seconds(), 600, delta=2)
        self.assertEqual(server._when("2026-11-10T14:30:00"), datetime(2026, 11, 10, 14, 30))
        self.assertEqual(server._when("2026/11/10 14:30:00"), datetime(2026, 11, 10, 14, 30))
        self.assertIsNone(server._when(None))
        with self.assertRaises(ToolError):
            server._when("yesterday-ish")

    def test_when_with_offset_becomes_local_naive(self):
        got = server._when("2026-11-10T12:00:00+00:00")
        self.assertIsNone(got.tzinfo)
        self.assertEqual(got, datetime(2026, 11, 10, 12, 0, tzinfo=timezone.utc).astimezone().replace(tzinfo=None))

    def test_key_orders_like_time(self):
        self.assertLess(server._key(BASE), server._key(BASE + timedelta(milliseconds=1)))
        self.assertLess(server._key(BASE + timedelta(seconds=9)), server._key(BASE + timedelta(seconds=10)))

    def test_range_around(self):
        k0, k1 = server._range(None, None, "2026-11-10T12:00:30", "10s")
        self.assertEqual((k0, k1), (server._key(BASE + timedelta(seconds=20)), server._key(BASE + timedelta(seconds=40))))


class LogReadingTests(unittest.TestCase):
    def setUp(self):
        self.dir = Path(tempfile.mkdtemp(prefix="dbgv-mcp-unit-"))
        self.lines = [line(i, BASE + timedelta(seconds=i), 100 + i % 3, "even.exe" if i % 2 == 0 else "odd.exe") for i in range(2000)]
        self.log = write_log(self.dir / "a.dblog", self.lines)

    def get(self, segments=None, **kw):
        kw.setdefault("format", "json")
        kw.setdefault("max_total_chars", 10**9)  # the size budget has its own test
        with mock.patch.object(server, "_load", return_value=fake_session(*(segments or [self.log]))):
            return server.dbgv_get_logs(**kw)

    def messages(self, r):
        return [x["message"] for x in r["lines"]]

    def test_first_at_or_after(self):
        size = os.path.getsize(self.log)
        offsets = [0]
        for ln in self.lines:
            offsets.append(offsets[-1] + len(ln.encode("cp1252")))
        for second in (-5, 0, 1, 999, 1000, 1999):
            self.assertEqual(server._first_at_or_after(self.log, server._key(BASE + timedelta(seconds=second))), offsets[max(second, 0)], second)
        self.assertEqual(server._first_at_or_after(self.log, server._key(BASE + timedelta(seconds=5000))), size)
        self.assertEqual(server._first_at_or_after(self.log, server._key(BASE + timedelta(milliseconds=1500))), offsets[2])

    def test_since_until_window(self):
        r = self.get(since=(BASE + timedelta(seconds=100)).isoformat(), until=(BASE + timedelta(seconds=109)).isoformat(), limit=1000)
        self.assertEqual(self.messages(r), [f"message {i}" for i in range(100, 110)])
        self.assertFalse(r["truncated"])

    def test_around_window(self):
        r = self.get(around=(BASE + timedelta(seconds=500)).isoformat(), window="3s", limit=1000)
        self.assertEqual(self.messages(r), [f"message {i}" for i in range(497, 504)])

    def test_cursor_pages_have_no_gap_and_no_duplicate(self):
        got, cursor = [], None
        for _ in range(100):
            r = self.get(limit=300, cursor=cursor)
            got += self.messages(r)
            cursor = r["next_cursor"]
            if not r["truncated"]:
                break
        self.assertEqual(got, [f"message {i}" for i in range(2000)])
        self.assertEqual(self.get(cursor=cursor)["lines"], [])  # nothing new

    def test_cursor_with_filters_does_not_skip_lines(self):
        got, cursor = [], None
        for _ in range(100):
            r = self.get(limit=50, cursor=cursor, process=["odd"])
            got += self.messages(r)
            cursor = r["next_cursor"]
            if not r["truncated"]:
                break
        self.assertEqual(got, [f"message {i}" for i in range(1, 2000, 2)])

    def test_cursor_end_then_only_new_lines(self):
        end = self.get(cursor="end")
        self.assertEqual(end["count"], 0)
        with open(self.log, "ab") as f:
            f.write(line(2000, BASE + timedelta(seconds=2000), message="fresh").encode())
        r = self.get(cursor=end["next_cursor"])
        self.assertEqual(self.messages(r), ["fresh"])

    def test_cursor_end_ignores_an_unfinished_line(self):
        path = self.dir / "u.dblog"
        full = line(2, BASE + timedelta(seconds=2))
        write_log(path, [line(1, BASE + timedelta(seconds=1))], tail=full[:20])
        end = self.get(segments=[str(path)], cursor="end")
        with open(path, "ab") as f:
            f.write(full[20:].encode())
        self.assertEqual(self.messages(self.get(segments=[str(path)], cursor=end["next_cursor"])), ["message 2"])

    def test_wait_seconds_returns_when_a_line_arrives(self):
        end = self.get(cursor="end")
        import threading

        def later():
            time.sleep(1.0)
            with open(self.log, "ab") as f:
                f.write(line(2000, BASE + timedelta(seconds=2000), message="late").encode())

        threading.Thread(target=later).start()
        t = time.time()
        r = self.get(cursor=end["next_cursor"], wait_seconds=10)
        self.assertEqual(self.messages(r), ["late"])
        self.assertLess(time.time() - t, 6)

    def test_wait_seconds_gives_up(self):
        end = self.get(cursor="end")
        t = time.time()
        r = self.get(cursor=end["next_cursor"], wait_seconds=1)
        self.assertEqual(r["count"], 0)
        self.assertGreaterEqual(time.time() - t, 0.9)

    def test_tail_returns_last_lines(self):
        self.assertEqual(self.messages(self.get(limit=5, tail=True)), [f"message {i}" for i in range(1995, 2000)])

    def test_filters(self):
        self.assertEqual(self.get(include=["message 19"], limit=5000)["count"], 111)  # 19, 190-199, 1900-1999
        # "message 190" is a substring of 190 and of 1900-1909: 11 lines leave the 111
        self.assertEqual(self.get(include=["message 19"], exclude=["message 190"], limit=5000)["count"], 100)
        self.assertEqual(self.get(pid=[100], limit=5000)["count"], len([i for i in range(2000) if i % 3 == 0]))
        self.assertEqual(self.get(pid=[100, 101], limit=5000)["count"], len([i for i in range(2000) if i % 3 != 2]))
        self.assertEqual(self.get(include=[r"message 1\d\d$"], regex=True, limit=5000)["count"], 100)
        self.assertEqual(self.get(include=["MESSAGE 7"], limit=5000)["count"], self.get(include=["message 7"], limit=5000)["count"])
        self.assertEqual(self.get(process=["even"], limit=5000)["count"], 1000)
        self.assertEqual(self.get(exclude_process=["even"], limit=5000)["count"], 1000)
        self.assertEqual(self.get(process=["app"], limit=5000)["count"], 0)

    def test_two_segments_in_order(self):
        second = write_log(self.dir / "b.dblog", [line(i, BASE + timedelta(seconds=3000 + i)) for i in range(10)])
        r = self.get(segments=[self.log, second], since=(BASE + timedelta(seconds=1998)).isoformat(), limit=100)
        self.assertEqual(self.messages(r), ["message 1998", "message 1999"] + [f"message {i}" for i in range(10)])
        self.assertEqual(self.get(segments=[self.log, second], cursor=r["next_cursor"])["lines"], [])
        self.assertEqual(self.get(segments=[self.log, second], cursor="end")["next_cursor"], f"1:{os.path.getsize(second)}")

    def test_unfinished_last_line_is_not_consumed_then_read_later(self):
        path = self.dir / "c.dblog"
        full = line(2, BASE + timedelta(seconds=2))
        write_log(path, [line(1, BASE + timedelta(seconds=1))], tail=full[:20])
        r = self.get(segments=[str(path)])
        self.assertEqual(self.messages(r), ["message 1"])
        with open(path, "ab") as f:
            f.write(full[20:].encode())
        self.assertEqual(self.messages(self.get(segments=[str(path)], cursor=r["next_cursor"])), ["message 2"])

    def test_multi_line_message_is_one_record(self):
        path = self.dir / "d.dblog"
        write_log(path, [line(1, BASE, message="first\nsecond part"), line(2, BASE + timedelta(seconds=1))])
        self.assertEqual(self.messages(self.get(segments=[str(path)])), ["first\nsecond part", "message 2"])

    def test_long_message_is_truncated(self):
        path = self.dir / "e.dblog"
        write_log(path, [line(1, BASE, message="x" * 500)])
        self.assertTrue(self.get(segments=[str(path)], max_message_chars=100)["lines"][0]["message"].endswith("...[truncated]"))

    def test_total_size_budget_stops_the_page_and_the_cursor_continues(self):
        path = self.dir / "f.dblog"
        write_log(path, [line(i, BASE + timedelta(seconds=i), message="y" * 1000) for i in range(100)])
        got, cursor, pages = [], None, 0
        while True:
            r = self.get(segments=[str(path)], cursor=cursor, max_total_chars=10000, limit=5000)
            self.assertLessEqual(r["count"], 10)
            got += self.messages(r)
            cursor, pages = r["next_cursor"], pages + 1
            if not r["truncated"]:
                break
        self.assertEqual(len(got), 100)
        self.assertGreater(pages, 5)

    def test_text_format_is_compact_with_one_date(self):
        r = self.get(format="text", limit=3, process=["odd"])
        self.assertEqual(r["date"], "2026-11-10")
        self.assertEqual(r["text"].splitlines(), ["12:00:01.000 [odd.exe 101] message 1", "12:00:03.000 [odd.exe 100] message 3", "12:00:05.000 [odd.exe 102] message 5"])

    def test_text_format_shows_dates_when_the_lines_span_days(self):
        path = self.dir / "g.dblog"
        write_log(path, [line(1, BASE), line(2, BASE + timedelta(days=1))])
        text = self.get(segments=[str(path)], format="text")["text"].splitlines()
        self.assertTrue(text[0].startswith("2026-11-10 12:00:00.000 [") and text[1].startswith("2026-11-11 12:00:00.000 ["))

    def test_summary(self):
        path = self.dir / "h.dblog"
        rows = [line(i, BASE + timedelta(seconds=i), 7, "svc.exe", f"request {i} done") for i in range(300)]
        rows += [line(300 + i, BASE + timedelta(seconds=300 + i), 8, "ui.exe", "ERROR: connection failed code 0x80004005") for i in range(5)]
        rows += [line(305, BASE + timedelta(seconds=305), 9, "ui.exe", "all good")]
        write_log(path, rows)
        with mock.patch.object(server, "_load", return_value=fake_session(str(path))):
            s = server.dbgv_summary()
            window = server.dbgv_summary(since=(BASE + timedelta(seconds=300)).isoformat())
        self.assertEqual(s["total_lines"], 306)
        self.assertEqual((s["first"], s["last"]), ("2026-11-10T12:00:00.000", "2026-11-10T12:05:05.000"))
        self.assertEqual([(p["process"], p["lines"], p["pids"]) for p in s["processes"]], [("svc.exe", 300, [7]), ("ui.exe", 6, [8, 9])])
        self.assertEqual(s["top_messages"][0]["pattern"], "request # done")
        self.assertEqual(s["top_messages"][0]["count"], 300)
        self.assertEqual(s["top_messages"][1]["pattern"], "ERROR: connection failed code #")
        self.assertEqual(s["suspicious"]["lines"], 5)
        self.assertEqual(s["suspicious"]["by_process"], {"ui.exe": 5})
        self.assertLessEqual(len(s["rate"]), 12)
        self.assertEqual(sum(b["lines"] for b in s["rate"]), 306)
        self.assertEqual(window["total_lines"], 6)
        self.assertEqual([p["process"] for p in window["processes"]], ["ui.exe"])

    def test_the_file_header_is_not_a_log_line(self):
        path = self.dir / "i.dblog"
        header = line(0, BASE, 0, "DebugView++.exe", "File Identification Header, DebugView++ Format Version 1")
        write_log(path, [header, line(1, BASE + timedelta(seconds=1), message="real")])
        r = self.get(segments=[str(path)])
        self.assertEqual(self.messages(r), ["real"])
        with mock.patch.object(server, "_load", return_value=fake_session(str(path))):
            s = server.dbgv_summary()
        self.assertEqual((s["total_lines"], [p["process"] for p in s["processes"]]), (1, ["app.exe"]))
        self.assertEqual(self.get(segments=[str(path)], cursor=r["next_cursor"])["lines"], [])

    def test_errors(self):
        with mock.patch.object(server, "_load", return_value={}):
            with self.assertRaises(ToolError):
                server.dbgv_get_logs(name="nothing")
            with self.assertRaises(ToolError):
                server.dbgv_summary(name="nothing")
        with mock.patch.object(server, "_load", return_value={"g": {"mode": "gui", "pid": 1, "started": "x"}}):
            with self.assertRaises(ToolError):
                server.dbgv_get_logs(name="g")
        with self.assertRaises(ToolError):
            self.get(format="xml")


def send_debug_string(text: str) -> None:
    ctypes.windll.kernel32.OutputDebugStringW(text)


def wait_for(predicate, seconds=8.0):
    end = time.time() + seconds
    while time.time() < end:
        value = predicate()
        if value:
            return value
        time.sleep(0.2)
    return predicate()


class IntegrationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if os.name != "nt":
            raise unittest.SkipTest("Windows only")
        try:
            server._bin(server.CONSOLE)
        except ToolError as e:
            raise unittest.SkipTest(str(e))
        others = server._foreign({})
        if others and os.environ.get("DBGV_TEST_CLOSE_OTHERS") == "1":
            for o in others:
                subprocess.run(["taskkill", "/PID", str(o["pid"])], capture_output=True)  # WM_CLOSE
            wait_for(lambda: not server._foreign({}), 15)
            others = server._foreign({})
        if others:
            raise unittest.SkipTest(f"another DebugView++ holds the debug output: {others} (DBGV_TEST_CLOSE_OTHERS=1 closes it)")

    def tearDown(self):
        for sess in server._load().values():
            server._stop(sess)
        server._save({})

    def test_start_capture_read_by_date_filters_and_stop(self):
        before = datetime.now() - timedelta(seconds=1)
        started = server.dbgv_start(name="default", exclude=["DBGV-SECRET"])
        self.assertTrue(started["running"])
        with self.assertRaises(ToolError):  # a second start without replace is refused
            server.dbgv_start(name="default")
        baseline = server.dbgv_get_logs(cursor="end")["next_cursor"]
        for i in range(5):
            send_debug_string(f"dbgv-test one {i}")
        send_debug_string("dbgv-test DBGV-SECRET hidden by the capture filter")
        got = wait_for(lambda: (r := server.dbgv_get_logs(since=before.isoformat(), include=["dbgv-test"], format="json")) and r["count"] >= 5 and r)
        self.assertEqual([x["message"] for x in got["lines"]], [f"dbgv-test one {i}" for i in range(5)])
        self.assertTrue(all(x["process"] for x in got["lines"]))
        self.assertEqual(server.dbgv_get_logs(include=["DBGV-SECRET"])["count"], 0, "the capture filter must drop the line for good")
        waited = server.dbgv_get_logs(cursor=baseline, include=["dbgv-test"], wait_seconds=5)
        self.assertEqual(waited["count"], 5)
        summary = server.dbgv_summary(since=before.isoformat())
        self.assertGreaterEqual(summary["total_lines"], 5)  # other programs of the machine may write too
        self.assertEqual(summary["total_lines"], sum(p["lines"] for p in summary["processes"]))
        self.assertNotIn("DebugView++.exe", [p["process"] for p in summary["processes"]])
        self.assertIn(os.path.basename(sys.executable).lower(), [p["process"].lower() for p in summary["processes"]])

        cursor = got["next_cursor"]
        restarted = server.dbgv_set_filters(name="default")  # no capture filter any more: a new segment
        self.assertEqual(len(restarted["segments"]), 2)
        send_debug_string("dbgv-test two DBGV-SECRET now captured")
        after = wait_for(lambda: (r := server.dbgv_get_logs(cursor=cursor, include=["dbgv-test"], format="json")) and r["count"] >= 1 and r)
        self.assertEqual([x["message"] for x in after["lines"]], ["dbgv-test two DBGV-SECRET now captured"])
        self.assertEqual(server.dbgv_get_logs(since=before.isoformat(), include=["dbgv-test"], limit=100)["count"], 6, "both segments are read, in order")

        self.assertTrue(server.dbgv_status()["sessions"][0]["running"])
        self.assertEqual(server.dbgv_stop()["result"], "stopped")
        self.assertFalse(server.dbgv_status()["sessions"][0]["running"])
        self.assertEqual(server.dbgv_get_logs(include=["dbgv-test"])["count"], 6, "the logs stay readable after the stop")

    def test_restart_after_stop_and_replace(self):
        server.dbgv_start()
        server.dbgv_stop()
        again = server.dbgv_start()
        self.assertTrue(again["running"])
        replaced = server.dbgv_start(replace=True)
        self.assertTrue(replaced["running"])
        self.assertNotEqual(again["pid"], replaced["pid"])
        self.assertEqual(len(replaced["segments"]), 3)


class ProtocolTest(unittest.TestCase):
    def test_stdio_handshake_lists_the_tools_and_calls_one(self):
        uv = shutil.which("uv")
        if not uv:
            self.skipTest("uv not found")
        proc = subprocess.Popen([uv, "run", "--script", str(HERE / "server.py")], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=dict(os.environ))
        try:
            def rpc(message):
                proc.stdin.write((json.dumps(message) + "\n").encode())
                proc.stdin.flush()

            def read(expected_id):
                end = time.time() + 120
                while time.time() < end:
                    raw = proc.stdout.readline()
                    if not raw:
                        break
                    msg = json.loads(raw)
                    if msg.get("id") == expected_id:
                        return msg
                self.fail(f"no answer to request {expected_id}: {proc.stderr.read(2000)!r}")

            rpc({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "test", "version": "0"}}})
            init = read(1)
            self.assertEqual(init["result"]["serverInfo"]["name"], "dbgv")
            self.assertIn("dbgv_summary", init["result"]["instructions"])
            rpc({"jsonrpc": "2.0", "method": "notifications/initialized"})
            rpc({"jsonrpc": "2.0", "id": 2, "method": "tools/list"})
            tools = {t["name"]: t for t in read(2)["result"]["tools"]}
            self.assertEqual(sorted(tools), ["dbgv_get_logs", "dbgv_set_filters", "dbgv_start", "dbgv_status", "dbgv_stop", "dbgv_summary"])
            props = tools["dbgv_get_logs"]["inputSchema"]["properties"]
            for expected in ("since", "until", "around", "cursor", "process", "exclude_process", "pid", "include", "exclude", "wait_seconds", "format"):
                self.assertIn(expected, props)
            rpc({"jsonrpc": "2.0", "id": 3, "method": "tools/call", "params": {"name": "dbgv_status", "arguments": {}}})
            result = read(3)["result"]
            self.assertFalse(result.get("isError"), result)
            rpc({"jsonrpc": "2.0", "id": 4, "method": "tools/call", "params": {"name": "dbgv_get_logs", "arguments": {"name": "no-such-session"}}})
            self.assertTrue(read(4)["result"]["isError"])
        finally:
            proc.stdin.close()
            proc.terminate()
            proc.wait(timeout=10)
            proc.stdout.close()
            proc.stderr.close()


if __name__ == "__main__":
    unittest.main(verbosity=2)
