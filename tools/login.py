#!/usr/bin/env python3
"""Makes a login for the screen only and writes it to firmware/config.h.

    python3 tools/login.py claude
    python3 tools/login.py openai

The screen must not share the login of the computer: each renewal replaces the
refresh token, so whichever of the two renews second would be logged out.
Needs the Claude Code (`claude`) or Codex (`codex`) command. Never prints a token.
"""
import json
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

CONFIG = Path(__file__).resolve().parent.parent / "firmware" / "config.h"
KEYCHAIN_NAME = "Claude Code-credentials"


def keychain_names():
    if sys.platform != "darwin":
        return set()
    dump = subprocess.run(["security", "dump-keychain"], capture_output=True, text=True, errors="replace").stdout
    return set(re.findall(r'"svce"<blob>="(%s-[^"]+)"' % KEYCHAIN_NAME, dump))


def claude(folder):
    before = keychain_names()
    subprocess.run(["claude", "auth", "login", "--claudeai"], check=True, env={**os.environ, "CLAUDE_CONFIG_DIR": folder})
    path = Path(folder) / ".credentials.json"
    if path.exists():
        raw = path.read_text()
    else:
        new = keychain_names() - before
        if len(new) != 1:
            sys.exit("Could not find the new Claude login. Nothing was changed.")
        name = new.pop()
        raw = subprocess.run(["security", "find-generic-password", "-s", name, "-w"],
                             capture_output=True, text=True, check=True).stdout
        subprocess.run(["security", "delete-generic-password", "-s", name], capture_output=True)
    return {"CLAUDE_REFRESH_TOKEN": json.loads(raw)["claudeAiOauth"]["refreshToken"]}


def openai(folder):
    subprocess.run(["codex", "login", "-c", 'cli_auth_credentials_store="file"'], check=True,
                   env={**os.environ, "CODEX_HOME": folder})
    tokens = json.loads((Path(folder) / "auth.json").read_text())["tokens"]
    return {"OPENAI_REFRESH_TOKEN": tokens["refresh_token"], "OPENAI_ACCOUNT_ID": tokens.get("account_id") or ""}


def write(config, values):
    for key, value in values.items():
        if not re.fullmatch(r"[\x21\x23-\x5b\x5d-\x7e]*", value):
            sys.exit("The login has an unexpected format. Nothing was changed.")
        config, count = re.subn(r'(#define %s\s+)"[^"]*"' % key, lambda m: f'{m[1]}"{value}"', config)
        if count != 1:
            sys.exit(f"{key} is missing from config.h. Nothing was changed.")
    return config


def main():
    makers = {"claude": claude, "openai": openai}
    if len(sys.argv) != 2 or sys.argv[1] not in makers:
        sys.exit(__doc__)
    if not CONFIG.exists():
        sys.exit("Run `make setup` first.")
    with tempfile.TemporaryDirectory() as folder:
        values = makers[sys.argv[1]](folder)
    CONFIG.write_text(write(CONFIG.read_text(), values))
    CONFIG.chmod(0o600)
    print("Done. Install with `make flash`.")


if __name__ == "__main__":
    main()
