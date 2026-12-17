#!/usr/bin/env python3
"""Reads what is left on your AI plans and answers the USB screen when it asks.

Standard library only. Your keys stay on this laptop: the screen receives
percentages and countdowns, nothing else.
"""
import argparse
import glob
import json
import os
import subprocess
import sys
import time
import urllib.error
import urllib.request
from datetime import datetime
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MIN_SECONDS = 60  # never ask the providers more often than this


class ProviderError(Exception):
    """A message that is safe to print: never contains a key."""


class LoginError(ProviderError):
    pass


def load_env(path):
    values = {}
    if path.exists():
        for line in path.read_text().splitlines():
            line = line.strip()
            if line and not line.startswith("#") and "=" in line:
                key, value = line.split("=", 1)
                values[key.strip()] = value.strip().strip("\"'")
    return values


def secret(env, key):
    value = env.get(key, "")
    return "" if value.startswith("your-") else value


class NoRedirect(urllib.request.HTTPRedirectHandler):
    """Following a redirect would hand the key to another address."""

    def redirect_request(self, *args, **kwargs):
        return None


OPENER = urllib.request.build_opener(NoRedirect)


def get_json(url, headers):
    if not url.startswith("https://"):
        raise ProviderError("refusing a non-HTTPS address")
    request = urllib.request.Request(
        url, headers={"Accept": "application/json", "User-Agent": "ai-usage-display/0.1", **headers})
    try:
        with OPENER.open(request, timeout=15) as response:
            return json.load(response)
    except urllib.error.HTTPError as error:
        if error.code == 401:
            raise LoginError("login rejected (HTTP 401)") from None
        raise ProviderError(f"HTTP {error.code}") from None
    except (OSError, ValueError) as error:
        raise ProviderError(type(error).__name__) from None


def epoch(value):
    """ISO 8601 text, seconds or milliseconds -> unix seconds, or None."""
    if value in (None, ""):
        return None
    if isinstance(value, (int, float)):
        return int(value / 1000 if value > 1e11 else value)
    text = value.replace("Z", "+00:00")
    if "." in text:  # some services send nanoseconds
        head, tail = text.split(".", 1)
        digits = len(tail) - len(tail.lstrip("0123456789"))
        text = head + tail[digits:]
    return int(datetime.fromisoformat(text).timestamp())


# --- readers: reply -> list of (percent used, resets at) ---

def read_claude(data):
    windows = [data.get("five_hour") or {}, data.get("seven_day") or {}]
    return [(w["utilization"], epoch(w.get("resets_at"))) for w in windows if w.get("utilization") is not None]


def read_openai(data):
    limits = data.get("rate_limit") or {}
    windows = [limits.get("primary_window") or {}, limits.get("secondary_window") or {}]
    return [(w["used_percent"], epoch(w.get("reset_at"))) for w in windows if w.get("used_percent") is not None]


def read_cursor(data):
    own = data.get("individualUsage") or {}
    plan = own.get("plan") or {}
    used = plan.get("totalPercentUsed")
    for item in (plan, own.get("overall") or {}):
        if used is None and item.get("limit") and item.get("used") is not None:
            used = 100 * item["used"] / item["limit"]
    return [] if used is None else [(used, epoch(data.get("billingCycleEnd")))]


def read_kimi(data):
    out = []
    for item in [data.get("usage") or {}] + [i.get("detail") or {} for i in data.get("limits") or []]:
        limit = float(item.get("limit") or 0)
        if limit > 0 and (item.get("used") is not None or item.get("remaining") is not None):
            used = float(item["used"]) if item.get("used") is not None else limit - float(item["remaining"])
            out.append((100 * used / limit, epoch(item.get("resetTime"))))
    return out


def read_glm(data):
    if data.get("success") is False:
        raise LoginError("request rejected, check the key")
    # TIME_LIMIT is the separate tool-call allowance, not the coding quota.
    return [(i["percentage"], epoch(i.get("nextResetTime"))) for i in (data.get("data") or {}).get("limits") or []
            if i.get("type") in ("TOKENS_LIMIT", "CREDIT_LIMIT") and i.get("percentage") is not None]


# --- fetchers: None means the plan is not set up ---

def local_claude_token():
    path = Path.home() / ".claude" / ".credentials.json"
    raw = ""
    if path.exists():
        raw = path.read_text()
    elif sys.platform == "darwin":
        raw = subprocess.run(["security", "find-generic-password", "-s", "Claude Code-credentials", "-w"],
                             capture_output=True, text=True).stdout
    try:
        return json.loads(raw)["claudeAiOauth"]["accessToken"]
    except (ValueError, KeyError, TypeError):
        raise LoginError("no Claude Code login found on this laptop") from None


def fetch_claude(env):
    token = local_claude_token() if env.get("CLAUDE_USE_LOCAL_LOGIN") == "1" else secret(env, "CLAUDE_ACCESS_TOKEN")
    return read_claude(get_json("https://api.anthropic.com/api/oauth/usage", {
        "Authorization": f"Bearer {token}", "anthropic-beta": "oauth-2025-04-20"})) if token else None


def fetch_openai(env):
    if env.get("OPENAI_USE_LOCAL_LOGIN") == "1":
        try:
            tokens = json.loads((Path.home() / ".codex" / "auth.json").read_text())["tokens"]
            token, account = tokens["access_token"], tokens.get("account_id")
        except (OSError, ValueError, KeyError, TypeError):
            raise LoginError("no Codex login found on this laptop") from None
    else:
        token, account = secret(env, "OPENAI_ACCESS_TOKEN"), secret(env, "OPENAI_ACCOUNT_ID")
    if not token:
        return None
    headers = {"Authorization": f"Bearer {token}", **({"ChatGPT-Account-Id": account} if account else {})}
    return read_openai(get_json("https://chatgpt.com/backend-api/wham/usage", headers))


def fetch_cursor(env):
    token = secret(env, "CURSOR_SESSION_TOKEN")
    return read_cursor(get_json("https://cursor.com/api/usage-summary", {
        "Cookie": f"WorkosCursorSessionToken={token}"})) if token else None


def fetch_kimi(env):
    token = secret(env, "KIMI_API_KEY")
    return read_kimi(get_json("https://api.kimi.com/coding/v1/usages", {
        "Authorization": f"Bearer {token}"})) if token else None


def fetch_glm(env):
    token = secret(env, "GLM_API_KEY")
    base = env.get("GLM_BASE_URL", "https://api.z.ai").rstrip("/")
    return read_glm(get_json(f"{base}/api/monitor/usage/quota/limit", {
        "Authorization": f"Bearer {token}"})) if token else None


FETCHERS = {"claude": fetch_claude, "openai": fetch_openai, "cursor": fetch_cursor,
            "kimi": fetch_kimi, "glm": fetch_glm}


def tightest(windows):
    """The limit closest to running out; on a tie the later reset blocks you."""
    used, resets_at = min(((max(0.0, min(100.0, float(u))), r) for u, r in windows),
                          key=lambda w: (-w[0], -(w[1] or 0)))
    return int(100 - used + 0.5), resets_at


def collect(env):
    """{plan: {"state", "left", "resets_at"}}. A plan that fails is never shown as 0%."""
    plans = {}
    for name, fetch in FETCHERS.items():
        try:
            windows = fetch(env)
            if windows is None:
                continue
            if not windows:
                raise ProviderError("reply holds no limits")
            left, resets_at = tightest(windows)
            plans[name] = {"state": "ok", "left": left, "resets_at": resets_at}
        except LoginError as error:
            plans[name] = {"state": "login"}
            print(f"{name}: {error}", file=sys.stderr)
        except ProviderError as error:
            plans[name] = {"state": "error"}
            print(f"{name}: {error}", file=sys.stderr)
        except (KeyError, TypeError, ValueError, AttributeError) as error:
            plans[name] = {"state": "error"}
            print(f"{name}: unexpected reply ({type(error).__name__})", file=sys.stderr)
    return plans


def demo():
    sample = {"claude": (41, 4680), "openai": (73, 6600), "cursor": (28, 17460), "kimi": (84, 7320), "glm": (9, 52)}
    return {name: {"state": "ok", "left": left, "resets_at": int(time.time()) + minutes * 60}
            for name, (left, minutes) in sample.items()}


def message(plans, now):
    """One line for the screen. Countdowns are relative, so it needs no clock."""
    out = {}
    for name, plan in plans.items():
        out[name] = {"state": plan["state"]}
        if plan["state"] == "ok":
            out[name]["left"] = plan["left"]
            if plan["resets_at"]:
                out[name]["resets_in"] = max(0, plan["resets_at"] - now)
    return json.dumps({"plans": out}, separators=(",", ":"))


def wants_refresh(line):
    """The screen also prints boot messages; those are ignored."""
    try:
        data = json.loads(line)
    except ValueError:
        return False
    return isinstance(data, dict) and data.get("cmd") == "refresh"


def find_port():
    ports = sorted(glob.glob("/dev/cu.usbserial-*") + glob.glob("/dev/ttyUSB*"))
    return ports[0] if ports else None


def open_port(path):
    import termios
    import tty
    fd = os.open(path, os.O_RDWR | os.O_NOCTTY)
    tty.setraw(fd)
    settings = termios.tcgetattr(fd)
    settings[2] |= termios.CLOCAL | termios.CREAD
    settings[4] = settings[5] = termios.B115200
    termios.tcsetattr(fd, termios.TCSANOW, settings)
    return fd


def serve(fd, read_plans):
    """Answers until the screen is unplugged. The screen owns the timer."""
    buffer, plans, read_at = b"", None, 0.0
    while True:
        chunk = os.read(fd, 1024)
        if not chunk:
            return
        *lines, buffer = (buffer + chunk)[-8192:].split(b"\n")
        if any(wants_refresh(line) for line in lines):
            if plans is None or time.monotonic() - read_at >= MIN_SECONDS:
                plans, read_at = read_plans(), time.monotonic()
            data = message(plans, int(time.time())).encode() + b"\n"
            while data:
                data = data[os.write(fd, data):]
            print(time.strftime("%H:%M"), "sent", len(plans), "plans", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--demo", action="store_true", help="sample numbers, no keys needed")
    parser.add_argument("--once", action="store_true", help="print the numbers and stop, no screen needed")
    parser.add_argument("--port", help="serial port of the screen (found automatically)")
    args = parser.parse_args()

    def read_plans():
        return demo() if args.demo else collect(load_env(ROOT / ".env"))

    if args.once:
        print(message(read_plans(), int(time.time())))
        return
    waiting = False
    while True:
        port = args.port or find_port()
        fd = None
        try:
            if port:
                fd = open_port(port)
                print("Screen found on", port, flush=True)
                waiting = False
                serve(fd, read_plans)
        except OSError as error:
            if not waiting:
                print("Screen not available:", error.strerror, flush=True)
        finally:
            if fd is not None:
                os.close(fd)
        if not waiting:
            print("Waiting for the screen...", flush=True)
            waiting = True
        time.sleep(3)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
