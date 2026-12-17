#pragma once
/* The arcade screen and its settings. LVGL only, so it can be drawn on a computer too. */
#include <stdbool.h>
#include <stdint.h>
#include "usage.h"

typedef enum {
    STATE_OFF,      /* not set up: row hidden */
    STATE_WAITING,  /* no numbers yet */
    STATE_OK,
    STATE_LOGIN,    /* provider rejected the credential */
    STATE_ERROR,    /* reply could not be read */
} plan_state_t;

typedef struct { plan_state_t state; bool has_usage; usage_t usage; } plan_view_t;

void ui_init(bool with_settings);  /* the gear is only useful in standalone mode */
/* now = 0 while the clock is not set yet. */
void ui_show(const plan_view_t plans[PLAN_COUNT], int64_t now, const char *footer);
void ui_play_intro(void);  /* also plays at start and from the refresh button */
void ui_play_shine(void);  /* short sweep for "new numbers have arrived" */

/* Settings */
#define UI_NETWORKS 12
typedef struct { char ssid[33]; bool open; } ui_network_t;

void settings_init(void);
void settings_open(void);
void settings_show(const char *status, bool can_forget, bool scanning, const ui_network_t *list, int count);
void settings_ask_password(const char *ssid);

/* What the buttons do. Provided by main.c. */
void on_refresh_button(void);
void on_wifi_scan(void);
void on_wifi_connect(const char *ssid, const char *password);
void on_wifi_forget(void);

/* Shared look */
#define INK   0x1b0f3b
#define EMPTY 0x3b2a6b
#define SOFT  0xd9cfff
#define SPARK 0xffe45c
typedef enum { ICON_REFRESH, ICON_GEAR, ICON_CLOSE, ICON_COUNT } icon_t;
struct _lv_obj_t;
struct _lv_obj_t *ui_icon_button(struct _lv_obj_t *parent, icon_t icon, void (*tapped)(void));
