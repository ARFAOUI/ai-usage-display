#include "usage.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"

static const cJSON *get(const cJSON *o, const char *key) { return cJSON_GetObjectItemCaseSensitive(o, key); }

/* Kimi sends numbers as text. */
static bool number(const cJSON *item, double *out)
{
    if (cJSON_IsNumber(item)) { *out = item->valuedouble; return isfinite(*out); }
    if (cJSON_IsString(item) && item->valuestring[0]) {
        char *end;
        *out = strtod(item->valuestring, &end);
        return *end == 0 && isfinite(*out);
    }
    return false;
}

static int64_t days_from_civil(int y, int m, int d)
{
    y -= m <= 2;
    int era = (y >= 0 ? y : y - 399) / 400;
    int yoe = y - era * 400;
    int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (int64_t)era * 146097 + doe - 719468;
}

int64_t usage_parse_time(const char *text)
{
    int y, mo, d, h, mi, s, used = 0;
    if (!text || sscanf(text, "%d-%d-%dT%d:%d:%d%n", &y, &mo, &d, &h, &mi, &s, &used) != 6) return 0;
    if (mo < 1 || mo > 12 || d < 1 || d > 31) return 0;
    const char *p = text + used;
    if (*p == '.') { p++; p += strspn(p, "0123456789"); }
    int64_t t = days_from_civil(y, mo, d) * 86400 + h * 3600 + mi * 60 + s;
    int oh, om;
    if ((*p == '+' || *p == '-') && sscanf(p + 1, "%2d:%2d", &oh, &om) == 2)
        t -= (*p == '+' ? 1 : -1) * (oh * 3600 + om * 60);
    return t;
}

static int64_t when(const cJSON *item)
{
    if (cJSON_IsString(item)) return usage_parse_time(item->valuestring);
    if (cJSON_IsNumber(item)) return (int64_t)(item->valuedouble > 1e11 ? item->valuedouble / 1000 : item->valuedouble);
    return 0;
}

typedef struct { bool found; usage_t best; } pick_t;

/* Keep the tightest limit. On a tie the later reset is the one that blocks you. */
static void offer(pick_t *pick, double used_percent, int64_t resets_at)
{
    double left = 100 - used_percent;
    usage_t u = { .left = (int)lround(left < 0 ? 0 : left > 100 ? 100 : left), .resets_at = resets_at };
    if (!pick->found || u.left < pick->best.left || (u.left == pick->best.left && u.resets_at > pick->best.resets_at))
        pick->best = u;
    pick->found = true;
}

static void claude(const cJSON *root, pick_t *pick)
{
    const char *keys[] = { "five_hour", "seven_day" };
    for (int i = 0; i < 2; i++) {
        const cJSON *w = get(root, keys[i]);
        double used;
        if (number(get(w, "utilization"), &used)) offer(pick, used, when(get(w, "resets_at")));
    }
}

static void openai(const cJSON *root, pick_t *pick)
{
    const cJSON *limits = get(root, "rate_limit");
    const char *keys[] = { "primary_window", "secondary_window" };
    for (int i = 0; i < 2; i++) {
        const cJSON *w = get(limits, keys[i]);
        double used;
        if (number(get(w, "used_percent"), &used)) offer(pick, used, when(get(w, "reset_at")));
    }
}

static bool share(const cJSON *o, double *percent)
{
    double used, limit;
    if (!number(get(o, "used"), &used) || !number(get(o, "limit"), &limit) || limit <= 0) return false;
    *percent = 100 * used / limit;
    return true;
}

static void cursor(const cJSON *root, pick_t *pick)
{
    const cJSON *own = get(root, "individualUsage"), *plan = get(own, "plan");
    double used;
    if (number(get(plan, "totalPercentUsed"), &used) || share(plan, &used) || share(get(own, "overall"), &used))
        offer(pick, used, when(get(root, "billingCycleEnd")));
}

static void kimi_one(const cJSON *d, pick_t *pick)
{
    double limit, remaining, used;
    if (share(d, &used)) offer(pick, used, when(get(d, "resetTime")));
    else if (number(get(d, "limit"), &limit) && limit > 0 && number(get(d, "remaining"), &remaining))
        offer(pick, 100 * (limit - remaining) / limit, when(get(d, "resetTime")));
}

static void kimi(const cJSON *root, pick_t *pick)
{
    kimi_one(get(root, "usage"), pick);
    const cJSON *item;
    cJSON_ArrayForEach(item, get(root, "limits")) kimi_one(get(item, "detail"), pick);
}

static void glm(const cJSON *root, pick_t *pick)
{
    const cJSON *item;
    cJSON_ArrayForEach(item, get(get(root, "data"), "limits")) {
        const char *type = cJSON_GetStringValue(get(item, "type"));
        double used;
        /* TIME_LIMIT is the separate tool-call allowance, not the coding quota. */
        if (type && (!strcmp(type, "TOKENS_LIMIT") || !strcmp(type, "CREDIT_LIMIT")) &&
            number(get(item, "percentage"), &used))
            offer(pick, used, when(get(item, "nextResetTime")));
    }
}

bool usage_parse(plan_id_t plan, const char *json, usage_t *out)
{
    static void (*const parsers[PLAN_COUNT])(const cJSON *, pick_t *) = { claude, openai, cursor, kimi, glm };
    cJSON *root = json ? cJSON_Parse(json) : NULL;
    pick_t pick = { 0 };
    if (cJSON_IsObject(root)) parsers[plan](root, &pick);
    cJSON_Delete(root);
    if (pick.found) *out = pick.best;
    return pick.found;
}
