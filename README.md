# AI usage display

A small desk screen that shows how much is left on your AI plans, and how long until each one resets. Claude, OpenAI (ChatGPT/Codex), Cursor, Kimi and GLM.

![The screen powering up, with sample numbers](docs/demo.gif)

A small program on your laptop reads the plans and sends the numbers to the screen over USB. The screen asks for new ones every few minutes; you choose how often.

> **Status:** laptop mode works on a real screen (D1L/D1Pro) with real Claude, OpenAI, Cursor and GLM accounts. Not yet tried on real hardware or accounts: Kimi, standalone mode and the D1/D1S boards.

## Design decision: your keys stay on your laptop

Reading your plans needs keys and logins that give access to your accounts. The screen has no safe place to keep them, so by default **it never gets them**.

| | Laptop mode (default) | Standalone mode (optional) |
|---|---|---|
| Who reads your plans | The program on your laptop | The screen itself |
| Where your keys are | On your laptop only | **On the screen, unencrypted** |
| What the screen receives | Percentages and countdowns | Everything |
| If someone takes the screen | They get no keys | **They can copy your keys, logins and WiFi password** |
| Connection | USB. WiFi stays off | WiFi, chosen on the screen |
| Buttons on the screen | Refresh | Refresh and settings |
| Works while the laptop is off | No, it shows the last numbers and their age | Yes |

**Why no WiFi in laptop mode?** The laptop already sends the numbers over USB, so WiFi would add nothing except one more password stored on the screen. That is also why the settings button only appears in standalone mode.

If you are unsure, use laptop mode. If you want standalone anyway, read [Standalone mode](#standalone-mode) first.

## What you need

- A [Seeed SenseCAP Indicator](https://github.com/Seeed-Solution/SenseCAP_Indicator_ESP32) (4 inch, 480 x 480) and a USB cable
- A Mac or Linux computer with Python 3.9 or newer. No packages to install
- To install the screen software: [ESP-IDF 5.1.4](https://docs.espressif.com/projects/esp-idf/en/v5.1.4/esp32s3/get-started/) in `~/esp/esp-idf`, or set `IDF_PATH`

## Install

**1. The screen.** This replaces whatever is on it now.

```
make setup                      # gets Seeed's display code, creates firmware/config.h
make flash                      # D1L and D1Pro
make flash BOARD=d1             # D1 and D1S
```

Set `REFRESH_MINUTES` in `firmware/config.h` before `make flash`. The default is 5. To change it later, edit and install again.

**2. The laptop.**

```
cp .env.example .env            # then fill in the plans you use
python3 laptop/usage.py --once  # check the numbers without the screen
make run                        # keep this running while you use the screen
```

No keys at hand? `python3 laptop/usage.py --demo` sends sample numbers. `DEMO_MODE` in `config.h` shows them without a laptop program.

## Using it

- **Refresh button (bottom left):** replays the animation and asks for new numbers. The providers are asked at most once a minute, however often you tap.
- **By itself:** it refreshes every `REFRESH_MINUTES`. When a percentage is about to change, only that bar blinks for 3 seconds, then shows the new number. Countdowns keep running in between.
- **WAITING FOR LAPTOP:** the laptop program is not running or the cable is out.
- **LOGIN AGAIN** or **NO ANSWER** next to a plan: that plan could not be read. The last numbers stay on screen.

## Where the numbers come from

| Plan | Source | What to put in `.env` |
|---|---|---|
| Claude | `api.anthropic.com/api/oauth/usage` | `CLAUDE_USE_LOCAL_LOGIN=1` to use Claude Code's login |
| OpenAI | `chatgpt.com/backend-api/wham/usage` | `OPENAI_USE_LOCAL_LOGIN=1` to use Codex's login |
| Cursor | `cursor.com/api/usage-summary` | The `WorkosCursorSessionToken` cookie from cursor.com. It starts with `user_`; a Cursor API key does not work |
| Kimi | `api.kimi.com/coding/v1/usages` | Kimi Code API key. A Moonshot developer platform key does not work |
| GLM | `api.z.ai/api/monitor/usage/quota/limit` | Z.ai API key |

Each plan shows whichever of its limits is closest to running out. The last block blinks below 15%.

These addresses are used by the providers' own apps and can change or be blocked without notice. Pay-as-you-go API keys for Claude and OpenAI cannot see plan limits. **Check each provider's terms before you use this.**

When the screen says LOGIN AGAIN, a login has run out. For Claude and OpenAI, open Claude Code or Codex once. For Cursor, paste a new cookie.

## Standalone mode

The screen can join your WiFi and read the plans without a laptop. Know what that means first:

- **Your keys, logins and WiFi password are stored on the screen unencrypted.** Anyone who holds it can copy them with a USB cable and use your accounts.
- **A compiled firmware file contains them too.** Never share or upload one.
- **The Claude and OpenAI logins are full account logins**, made through the sign-in of Claude Code and Codex. They are not limited to reading usage.
- **If the screen is lost, sold or given away:** run `make erase` if you still can, sign out its logins in your account settings, and replace the keys and your WiFi password.

To turn it on, set `STANDALONE` to 1 in `firmware/config.h`, fill in the keys below it, and install. `make flash` shows this warning again and asks you to confirm. Then tap the gear on the screen, choose your WiFi and type its password.

```
python3 tools/login.py claude   # makes a separate Claude login for the screen
python3 tools/login.py openai   # the same for OpenAI
```

The screen needs its own logins because each renewal replaces the old one; sharing yours could log you out on the laptop. Only 2.4 GHz WiFi works. **Forget WiFi** in the settings removes the network, but not your keys; only `make erase` does.

With `STANDALONE` at 0, the keys in `config.h` are not compiled in, even if you filled them in. Switching back from standalone? Run `make erase` before `make flash`, because the old logins stay in the memory of the screen otherwise.

## Keeping your accounts safe

- `.env` and `firmware/config.h` are ignored by git. Never commit them.
- Both modes only use HTTPS, check certificates, and never follow redirects.

## For developers

`make test` checks the plan readers, the laptop program and the messages between laptop and screen. `make preview` draws the real screen code on your computer and writes `docs/demo.gif` (needs ffmpeg).

## Credits

- Display setup in `lv_port.c` from [Seeed's SenseCAP Indicator SDK](https://github.com/Seeed-Solution/SenseCAP_Indicator_ESP32) ([Apache 2.0](LICENSES/Apache-2.0.txt)), modified
- Reply formats worked out from [CodexBar](https://github.com/steipete/CodexBar) by Peter Steinberger (MIT)
- Fonts: Press Start 2P and VT323 (SIL Open Font License, texts in `firmware/main/fonts`)

Not affiliated with any of the providers or with Seeed Studio. Product names and colors belong to their owners.

## License

MIT, except for the parts listed above.
