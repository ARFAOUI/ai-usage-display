/* Reads one laptop message from stdin and prints what the screen understood. */
#include <stdio.h>
#include "link.h"
int main(void)
{
    static char line[4096];
    plan_view_t p[PLAN_COUNT] = { [PLAN_CLAUDE] = { STATE_OK, true, { 55, 7 } } };
    if (!fgets(line, sizeof(line), stdin)) return 2;
    printf("%d", link_parse(line, 1000, p));
    for (int i = 0; i < PLAN_COUNT; i++)
        printf(" %d:%d:%lld", p[i].state, p[i].has_usage ? p[i].usage.left : -1, (long long)p[i].usage.resets_at);
    return 0;
}
