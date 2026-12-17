#pragma once
/* Reads the line the laptop sends. Plain C, tested on a computer. */
#include "ui.h"
/* Returns false, and changes nothing, if the line is not a valid answer. */
bool link_parse(const char *line, int64_t now, plan_view_t plans[PLAN_COUNT]);
