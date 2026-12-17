"""Laptop program, and the message between laptop and screen."""
import contextlib
import io
import json
import os
import pty
import select
import subprocess
import sys
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "laptop"))
import usage

CJSON = sys.argv.pop(1)
CHECK = ROOT / "build" / "link_check"
subprocess.run(["cc", "-Wall", "-Werror", "-I", str(ROOT / "firmware/main"), "-I", CJSON, str(ROOT / "tests/link_check.c"),
                str(ROOT / "firmware/main/link.c"), f"{CJSON}/cJSON.c", "-lm", "-o", str(CHECK)], check=True)


def screen(line):
    return subprocess.run([CHECK], input=line + "\n", text=True, capture_output=True, check=True).stdout


class Readers(unittest.TestCase):
    def check(self, read, reply, expected):
        self.assertEqual(usage.tightest(read(reply)), expected)

    def test_claude(self):
        self.check(usage.read_claude, {
            "five_hour": {"utilization": 38, "resets_at": "2026-01-01T02:00:00.123+00:00"},
            "seven_day": {"utilization": 59, "resets_at": "2026-01-04T00:00:00Z"}}, (41, 1767484800))

    def test_used_up_twice_later_reset_counts(self):
        self.assertEqual(usage.tightest([(100, 50), (104, 90)]), (0, 90))

    def test_openai_weekly_only(self):
        self.check(usage.read_openai, {"rate_limit": {
            "primary_window": {"used_percent": 27, "reset_at": 1767232800}, "secondary_window": None}}, (73, 1767232800))

    def test_cursor(self):
        self.check(usage.read_cursor, {"individualUsage": {"plan": {"used": 1440, "limit": 2000}}}, (28, None))

    def test_kimi(self):
        self.check(usage.read_kimi, {"usage": {"limit": "2048", "used": "1024", "resetTime": "2026-01-09T15:23:13.716839300Z"},
                                     "limits": [{"detail": {"limit": "200", "remaining": "150"}}]}, (50, 1767972193))

    def test_glm(self):
        self.check(usage.read_glm, {"data": {"limits": [
            {"type": "TIME_LIMIT", "percentage": 99},
            {"type": "TOKENS_LIMIT", "percentage": 91, "nextResetTime": 1767232800000}]}}, (9, 1767232800))


class Laptop(unittest.TestCase):
    def test_placeholders_are_skipped(self):
        self.assertEqual(usage.collect(usage.load_env(ROOT / ".env.example")), {})

    def test_rejected_key_is_reported_without_the_key(self):
        original = usage.get_json
        def reject(url, headers):
            raise usage.LoginError("login rejected (HTTP 401)")
        usage.get_json = reject
        try:
            with contextlib.redirect_stderr(io.StringIO()) as log:
                plans = usage.collect({"KIMI_API_KEY": "abc123"})
        finally:
            usage.get_json = original
        self.assertEqual(plans, {"kimi": {"state": "login"}})
        self.assertNotIn("abc123", log.getvalue())


class Link(unittest.TestCase):
    def test_screen_understands_the_laptop(self):
        line = usage.message({"claude": {"state": "login"}, "openai": {"state": "ok", "left": 73, "resets_at": 600},
                              "cursor": {"state": "error"}, "glm": {"state": "ok", "left": 9, "resets_at": None}}, 100)
        # a failed plan keeps its last numbers; a missing one is hidden
        self.assertEqual(screen(line), "1 3:55:7 2:73:1500 4:-1:0 0:-1:0 2:9:0")

    def test_screen_ignores_noise(self):
        self.assertEqual(screen("I (312) boot: hello").split()[0:2], ["0", "2:55:7"])

    def test_answers_only_when_asked(self):
        master, slave = pty.openpty()
        process = subprocess.Popen([sys.executable, str(ROOT / "laptop/usage.py"), "--demo", "--port", os.ttyname(slave)],
                                   stdout=subprocess.DEVNULL)
        try:
            time.sleep(1)
            os.write(master, b"I (312) boot: hello\n")
            self.assertFalse(select.select([master], [], [], 0.5)[0])
            os.write(master, b'\n{"cmd":"refresh"}\n')
            data = b""
            while not data.endswith(b"\n"):
                self.assertTrue(select.select([master], [], [], 5)[0], "no answer")
                data += os.read(master, 4096)
            self.assertEqual(len(json.loads(data)["plans"]), 5)
            self.assertTrue(screen(data.decode().strip()).startswith("1 2:41:"))
        finally:
            process.terminate()
            process.wait()


if __name__ == "__main__":
    unittest.main()
