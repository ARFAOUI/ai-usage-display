#pragma once
/* `make setup` copies this to config.h. Edit that copy. Never commit config.h. */

/* How often the screen gets new numbers, in minutes. */
#define REFRESH_MINUTES 5

/* 1 = sample numbers, no laptop program and no keys. For trying the screen or filming it. */
#define DEMO_MODE 0

/* 0 = recommended. The laptop reads your plans and sends only the numbers over
 *     USB. Nothing below this line is put on the device.
 * 1 = standalone. The device reads the plans itself over WiFi. You choose the
 *     network on the screen: tap the gear.
 *     WARNING: this puts your WiFi password, keys and logins on the device,
 *     UNENCRYPTED. Anyone who holds the device can copy them and use your
 *     accounts. Read "Standalone mode" in README.md first. */
#define STANDALONE 0

/* ---------- Only for STANDALONE 1. Otherwise leave as it is. ---------- */

/* Claude and OpenAI: run `python3 tools/login.py claude` / `... openai`.
 * It makes a login for this screen only and fills these in for you. */
#define CLAUDE_REFRESH_TOKEN "your-claude-refresh-token"
#define OPENAI_REFRESH_TOKEN "your-openai-refresh-token"
#define OPENAI_ACCOUNT_ID    "your-openai-account-id"

/* Cursor: value of the WorkosCursorSessionToken cookie on cursor.com */
#define CURSOR_SESSION_TOKEN "your-cursor-session-token"

/* Kimi: API key from https://www.kimi.com/code/console */
#define KIMI_API_KEY "your-kimi-api-key"

/* GLM: Z.ai Coding Plan API key. Mainland China: https://open.bigmodel.cn */
#define GLM_API_KEY  "your-glm-api-key"
#define GLM_BASE_URL "https://api.z.ai"
