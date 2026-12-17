#pragma once
/* Turns each provider's reply into "percent left" and "resets at".
 * Plain C with cJSON only, so it is tested on a computer (tests/). */
#include <stdbool.h>
#include <stdint.h>

typedef enum { PLAN_CLAUDE, PLAN_OPENAI, PLAN_CURSOR, PLAN_KIMI, PLAN_GLM, PLAN_COUNT } plan_id_t;

typedef struct {
    int left;           /* percent left on the limit closest to running out */
    int64_t resets_at;  /* unix seconds, 0 if unknown */
} usage_t;

/* False if the reply holds no usable limit. Never guesses 0% or 100%. */
bool usage_parse(plan_id_t plan, const char *json, usage_t *out);

/* ISO 8601 text to unix seconds, 0 if it cannot be read. */
int64_t usage_parse_time(const char *text);
