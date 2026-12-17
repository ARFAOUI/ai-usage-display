#include "esp_heap_caps.h"
#include "lv_mem_psram.h"
void *lv_psram_malloc(size_t n) { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
void *lv_psram_realloc(void *p, size_t n) { return heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
void lv_psram_free(void *p) { heap_caps_free(p); }
