#pragma once
#include "ui.h"

/* Marks plans without a credential as STATE_OFF. */
void plans_init(plan_view_t plans[PLAN_COUNT]);
/* Reads one plan. Returns false if there was no usable answer. */
bool plans_read(plan_id_t id, plan_view_t *plan);
