#include "link.h"
#include <string.h>
#include "cJSON.h"

bool link_parse(const char *line, int64_t now, plan_view_t plans[PLAN_COUNT])
{
    static const char *KEYS[PLAN_COUNT] = { "claude", "openai", "cursor", "kimi", "glm" };
    cJSON *root = cJSON_Parse(line);
    const cJSON *all = cJSON_GetObjectItemCaseSensitive(root, "plans");
    bool valid = cJSON_IsObject(all);
    for (int i = 0; valid && i < PLAN_COUNT; i++) {
        const cJSON *p = cJSON_GetObjectItemCaseSensitive(all, KEYS[i]);
        const char *state = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(p, "state"));
        const cJSON *left = cJSON_GetObjectItemCaseSensitive(p, "left");
        const cJSON *in = cJSON_GetObjectItemCaseSensitive(p, "resets_in");
        if (!state) plans[i] = (plan_view_t){ .state = STATE_OFF };
        else if (!strcmp(state, "ok") && cJSON_IsNumber(left) && left->valueint >= 0 && left->valueint <= 100)
            plans[i] = (plan_view_t){ .state = STATE_OK, .has_usage = true,
                .usage = { left->valueint, cJSON_IsNumber(in) ? now + (int64_t)in->valuedouble : 0 } };
        else plans[i].state = !strcmp(state, "login") ? STATE_LOGIN : STATE_ERROR;  /* keeps the last numbers */
    }
    cJSON_Delete(root);
    return valid;
}
