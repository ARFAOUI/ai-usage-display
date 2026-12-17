#include <stdio.h>
#include <stdlib.h>
#include "usage.h"

static int failures;
static void expect(const char *name, plan_id_t plan, const char *json, bool ok, int left, int64_t resets_at)
{
    usage_t u = { -1, -1 };
    bool got = usage_parse(plan, json, &u);
    bool good = got == ok && (!ok || (u.left == left && u.resets_at == resets_at));
    printf("%s %s\n", good ? "ok  " : "FAIL", name);
    if (!good) { printf("     got %d left=%d resets=%lld\n", got, u.left, (long long)u.resets_at); failures++; }
}

int main(void)
{
    expect("claude: tightest limit wins", PLAN_CLAUDE,
        "{\"five_hour\":{\"utilization\":38.0,\"resets_at\":\"2026-01-01T02:00:00.123+00:00\"},"
        "\"seven_day\":{\"utilization\":59,\"resets_at\":\"2026-01-04T00:00:00Z\"}}", true, 41, 1767484800);
    expect("claude: no five-hour limit", PLAN_CLAUDE,
        "{\"five_hour\":null,\"seven_day\":{\"utilization\":10,\"resets_at\":null}}", true, 90, 0);
    expect("claude: both used up, later reset counts", PLAN_CLAUDE,
        "{\"five_hour\":{\"utilization\":100,\"resets_at\":\"2026-01-01T02:00:00Z\"},"
        "\"seven_day\":{\"utilization\":104,\"resets_at\":\"2026-01-04T00:00:00Z\"}}", true, 0, 1767484800);
    expect("openai: weekly only", PLAN_OPENAI,
        "{\"rate_limit\":{\"primary_window\":{\"used_percent\":27,\"reset_at\":1767232800},\"secondary_window\":null}}",
        true, 73, 1767232800);
    expect("cursor: percent below one", PLAN_CURSOR,
        "{\"billingCycleEnd\":\"2026-02-01T00:00:00.000Z\",\"individualUsage\":{\"plan\":{\"totalPercentUsed\":0.4}}}",
        true, 100, 1769904000);
    expect("cursor: used and limit", PLAN_CURSOR,
        "{\"individualUsage\":{\"plan\":{\"used\":1440,\"limit\":2000}}}", true, 28, 0);
    expect("kimi: numbers as text, nanoseconds", PLAN_KIMI,
        "{\"usage\":{\"limit\":\"2048\",\"used\":\"1024\",\"resetTime\":\"2026-01-09T15:23:13.716839300Z\"},"
        "\"limits\":[{\"detail\":{\"limit\":\"200\",\"remaining\":\"150\"}}]}", true, 50, 1767972193);
    expect("glm: tool allowance ignored", PLAN_GLM,
        "{\"data\":{\"limits\":[{\"type\":\"TIME_LIMIT\",\"percentage\":99},"
        "{\"type\":\"TOKENS_LIMIT\",\"percentage\":91,\"nextResetTime\":1767232800000}]}}", true, 9, 1767232800);
    expect("glm: rejected key", PLAN_GLM, "{\"code\":401,\"success\":false,\"data\":null}", false, 0, 0);
    expect("empty reply is not 0%", PLAN_CLAUDE, "{}", false, 0, 0);
    expect("web page instead of data", PLAN_OPENAI, "<html>Just a moment...</html>", false, 0, 0);
    expect("no reply", PLAN_KIMI, NULL, false, 0, 0);
    bool zone = usage_parse_time("2026-01-01T02:00:00+02:00") == 1767225600 && usage_parse_time("soon") == 0;
    printf("%s time zones\n", zone ? "ok  " : "FAIL");
    failures += !zone;
    return failures != 0;
}
