#include "config.h"
#if STANDALONE  /* otherwise no key is compiled in */
#include "plans.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "cJSON.h"
#include "esp_log.h"
#include "esp_rom_crc.h"
#include "esp_timer.h"
#include "net.h"
#include "nvs.h"

static const char *TAG = "plans";
static const char *NAMES[PLAN_COUNT] = { "Claude", "OpenAI", "Cursor", "Kimi", "GLM" };
static const char *SECRETS[PLAN_COUNT] = { CLAUDE_REFRESH_TOKEN, OPENAI_REFRESH_TOKEN, CURSOR_SESSION_TOKEN,
                                           KIMI_API_KEY, GLM_API_KEY };

/* --- Claude and OpenAI logins ---
 * An access token lasts hours to days. The refresh token gets a new one, and
 * is itself replaced each time, so the newest one must survive a power cut. */
typedef struct {
    const char *key, *url, *client_id, *seed;
    bool json;
    char *refresh, *access;
    int64_t good_until;  /* esp_timer seconds */
} login_t;

static login_t s_claude = { .key = "claude", .url = "https://platform.claude.com/v1/oauth/token",
    .client_id = "9d1c250a-e61b-44d9-88ed-5944d1962f5e", .seed = CLAUDE_REFRESH_TOKEN };
static login_t s_openai = { .key = "openai", .url = "https://auth.openai.com/oauth/token",
    .client_id = "app_EMoamEEZ73f0CkXaXp7hrann", .seed = OPENAI_REFRESH_TOKEN, .json = true };

static int64_t uptime(void) { return esp_timer_get_time() / 1000000; }

/* The stored token only counts if it grew out of the one in config.h, so
 * installing with a new login replaces the old one. */
static void login_load(login_t *l)
{
    nvs_handle_t nvs;
    char name[16];
    uint32_t seed = 0, want = esp_rom_crc32_le(0, (const uint8_t *)l->seed, strlen(l->seed));
    if (nvs_open("logins", NVS_READONLY, &nvs) == ESP_OK) {
        size_t size = 0;
        snprintf(name, sizeof(name), "%s_seed", l->key);
        if (nvs_get_u32(nvs, name, &seed) == ESP_OK && seed == want && nvs_get_str(nvs, l->key, NULL, &size) == ESP_OK) {
            l->refresh = malloc(size);
            if (l->refresh && nvs_get_str(nvs, l->key, l->refresh, &size) != ESP_OK) { free(l->refresh); l->refresh = NULL; }
        }
        nvs_close(nvs);
    }
    if (!l->refresh) l->refresh = strdup(l->seed);
}

static void login_save(login_t *l)
{
    nvs_handle_t nvs;
    char name[16];
    snprintf(name, sizeof(name), "%s_seed", l->key);
    esp_err_t err = nvs_open("logins", NVS_READWRITE, &nvs);
    if (err == ESP_OK) {
        err = nvs_set_str(nvs, l->key, l->refresh);
        if (err == ESP_OK) err = nvs_set_u32(nvs, name, esp_rom_crc32_le(0, (const uint8_t *)l->seed, strlen(l->seed)));
        if (err == ESP_OK) err = nvs_commit(nvs);
        nvs_close(nvs);
    }
    if (err != ESP_OK) ESP_LOGE(TAG, "could not store the %s login: %s", l->key, esp_err_to_name(err));
}

/* Returns an HTTP status: 200 when l->access is usable, 0 for no answer. */
static int login_renew(login_t *l)
{
    if (l->access && uptime() < l->good_until) return 200;
    if (!l->refresh) login_load(l);
    if (!l->refresh) return 0;
    char *post = NULL, *body;
    if (l->json) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "client_id", l->client_id);
        cJSON_AddStringToObject(o, "grant_type", "refresh_token");
        cJSON_AddStringToObject(o, "refresh_token", l->refresh);
        post = cJSON_PrintUnformatted(o);
        cJSON_Delete(o);
    } else {
        char *safe = malloc(strlen(l->refresh) * 3 + 1), *w = safe;
        if (!safe) return 0;
        for (const char *r = l->refresh; *r; r++) {
            bool plain = strchr("-_.~", *r) || (*r >= '0' && *r <= '9') || ((*r | 32) >= 'a' && (*r | 32) <= 'z');
            w += plain ? sprintf(w, "%c", *r) : sprintf(w, "%%%02X", (unsigned char)*r);
        }
        *w = 0;
        if (asprintf(&post, "grant_type=refresh_token&refresh_token=%s&client_id=%s", safe, l->client_id) < 0) post = NULL;
        free(safe);
    }
    if (!post) return 0;
    int status = net_request(l->url, NULL, post, l->json ? "application/json" : "application/x-www-form-urlencoded", &body);
    free(post);
    if (status == 200) {
        cJSON *o = cJSON_Parse(body);
        const char *access = cJSON_GetStringValue(cJSON_GetObjectItem(o, "access_token"));
        const char *refresh = cJSON_GetStringValue(cJSON_GetObjectItem(o, "refresh_token"));
        const cJSON *seconds = cJSON_GetObjectItem(o, "expires_in");
        if (refresh && strcmp(refresh, l->refresh)) {
            char *copy = strdup(refresh);
            if (copy) { free(l->refresh); l->refresh = copy; login_save(l); }
        }
        free(l->access);
        l->access = access ? strdup(access) : NULL;
        l->good_until = uptime() + (cJSON_IsNumber(seconds) && seconds->valueint > 600 ? seconds->valueint - 300 : 3300);
        if (!l->access) status = 0;
        cJSON_Delete(o);
    }
    free(body);
    /* 400 is how these services say "this refresh token is no longer valid". */
    return status == 400 ? 401 : status;
}

/* --- requests --- */

static int request(const char *url, const char *name, const char *format, const char *secret, header_t extra, char **body)
{
    char *value;
    *body = NULL;
    if (asprintf(&value, format, secret) < 0) return 0;
    header_t headers[] = { { name, value }, extra, { NULL, NULL } };
    int status = net_request(url, headers, NULL, NULL, body);
    free(value);
    return status;
}

static int with_login(login_t *l, const char *url, header_t extra, char **body)
{
    *body = NULL;
    int status = login_renew(l);
    if (status != 200) return status;
    status = request(url, "Authorization", "Bearer %s", l->access, extra, body);
    if (status == 401) l->good_until = 0;  /* renew before the next try */
    return status;
}

static int ask(plan_id_t id, char **body)
{
    const header_t none = { NULL, NULL };
    switch (id) {
    case PLAN_CLAUDE:
        return with_login(&s_claude, "https://api.anthropic.com/api/oauth/usage",
                          (header_t){ "anthropic-beta", "oauth-2025-04-20" }, body);
    case PLAN_OPENAI:
        return with_login(&s_openai, "https://chatgpt.com/backend-api/wham/usage",
                          strncmp(OPENAI_ACCOUNT_ID, "your-", 5) ? (header_t){ "ChatGPT-Account-Id", OPENAI_ACCOUNT_ID } : none, body);
    case PLAN_CURSOR:
        return request("https://cursor.com/api/usage-summary", "Cookie", "WorkosCursorSessionToken=%s", SECRETS[id], none, body);
    case PLAN_KIMI:
        return request("https://api.kimi.com/coding/v1/usages", "Authorization", "Bearer %s", SECRETS[id], none, body);
    case PLAN_GLM:
        return request(GLM_BASE_URL "/api/monitor/usage/quota/limit", "Authorization", "Bearer %s", SECRETS[id], none, body);
    default:
        *body = NULL;
        return 0;
    }
}

void plans_init(plan_view_t plans[PLAN_COUNT])
{
    for (int i = 0; i < PLAN_COUNT; i++)
        plans[i] = (plan_view_t){ .state = SECRETS[i][0] && strncmp(SECRETS[i], "your-", 5) ? STATE_WAITING : STATE_OFF };
}

bool plans_read(plan_id_t id, plan_view_t *plan)
{
    char *body;
    usage_t usage;
    int status = ask(id, &body);
    bool ok = status == 200 && usage_parse(id, body, &usage);
    free(body);
    if (ok) *plan = (plan_view_t){ .state = STATE_OK, .has_usage = true, .usage = usage };
    else if (status == 401) plan->state = STATE_LOGIN;
    else if (status || !plan->has_usage) plan->state = STATE_ERROR;  /* a short network gap keeps the old numbers */
    ESP_LOGI(TAG, "%s: HTTP %d, %s", NAMES[id], status, ok ? "ok" : "no usage");
    return ok;
}
#endif
