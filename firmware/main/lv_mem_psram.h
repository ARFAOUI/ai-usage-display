#pragma once
/* LVGL heap goes to PSRAM so WiFi/TLS keep the internal heap (plan §8). */
#include <stddef.h>
void *lv_psram_malloc(size_t n);
void *lv_psram_realloc(void *p, size_t n);
void lv_psram_free(void *p);
