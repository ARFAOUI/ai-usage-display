#include <stdio.h>
#include <string.h>
#include "lvgl.h"
#include "ui.h"

LV_FONT_DECLARE(font_name)
LV_FONT_DECLARE(font_text)

static lv_obj_t *s_home, *s_page, *s_status, *s_list, *s_scan, *s_scan_text, *s_forget;
static lv_obj_t *s_ask, *s_ask_title, *s_input, *s_keys;
static ui_network_t s_networks[UI_NETWORKS];
static int s_count = -1;
static char s_ssid[33];

static lv_obj_t *page(const char *title, void (*close)(void), lv_obj_t **title_label)
{
    lv_obj_t *screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(screen, lv_color_hex(INK), 0);
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *l = lv_label_create(screen);
    lv_obj_set_style_text_font(l, &font_name, 0);
    lv_obj_set_style_text_color(l, lv_color_white(), 0);
    lv_obj_align(l, LV_ALIGN_TOP_LEFT, 20, 24);
    lv_label_set_text(l, title);
    if (title_label) *title_label = l;
    lv_obj_align(ui_icon_button(screen, ICON_CLOSE, close), LV_ALIGN_TOP_RIGHT, -4, 6);
    return screen;
}

static lv_obj_t *button(lv_obj_t *parent, int w, uint32_t color, lv_event_cb_t cb, void *data, const char *text, lv_obj_t **label)
{
    lv_obj_t *b = lv_obj_create(parent);
    lv_obj_remove_style_all(b);
    lv_obj_clear_flag(b, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(b, w, 50);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(color), 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x5a45a0), LV_STATE_PRESSED);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, data);
    lv_obj_t *l = lv_label_create(b);
    lv_obj_set_style_text_font(l, &font_text, 0);
    lv_obj_set_style_text_color(l, lv_color_white(), 0);
    lv_label_set_text(l, text);
    lv_obj_center(l);
    if (label) *label = l;
    return b;
}

static void back_home(void) { lv_scr_load(s_home); }
static void back_settings(void)
{
    lv_textarea_set_text(s_input, "");
    lv_scr_load(s_page);
}

static void scan_tapped(lv_event_t *e) { on_wifi_scan(); }
static void forget_tapped(lv_event_t *e) { on_wifi_forget(); }

static void network_tapped(lv_event_t *e)
{
    const ui_network_t *n = &s_networks[(intptr_t)lv_event_get_user_data(e)];
    if (n->open) on_wifi_connect(n->ssid, "");
    else settings_ask_password(n->ssid);
}

/* Own layout: bigger keys than the standard one, and only what a password needs. */
static const char *LOWER[] = { "q","w","e","r","t","y","u","i","o","p","\n", "a","s","d","f","g","h","j","k","l","\n",
    "z","x","c","v","b","n","m",".","-","_","\n", "ABC","123"," ","DEL","OK","" };
static const char *UPPER[] = { "Q","W","E","R","T","Y","U","I","O","P","\n", "A","S","D","F","G","H","J","K","L","\n",
    "Z","X","C","V","B","N","M",".","-","_","\n", "abc","123"," ","DEL","OK","" };
static const char *SIGNS[] = { "1","2","3","4","5","6","7","8","9","0","\n", "!","@","#","$","%","^","&","*","(",")","\n",
    "-","_","=","+","/","\\",":",";","?","\n", "'","\"","<",">","[","]","{","}","|","~","`",",",".","\n", "abc","ABC"," ","DEL","OK","" };

static void layer(const char **map)
{
    lv_btnmatrix_set_map(s_keys, map);
    int count = 0;
    for (const char **k = map; **k; k++) count += **k != '\n';
    for (int i = 0; i < count - 5; i++) lv_btnmatrix_set_btn_width(s_keys, i, 2);
    for (int i = count - 5; i < count; i++) {
        bool space = i == count - 3;
        lv_btnmatrix_set_btn_width(s_keys, i, space ? 6 : 3);
        if (!space) lv_btnmatrix_set_btn_ctrl(s_keys, i, LV_BTNMATRIX_CTRL_CHECKED);
    }
}

static void keyboard_event(lv_event_t *e)
{
    uint16_t id = lv_btnmatrix_get_selected_btn(s_keys);
    const char *key = id == LV_BTNMATRIX_BTN_NONE ? NULL : lv_btnmatrix_get_btn_text(s_keys, id);
    if (!key) return;
    if (!strcmp(key, "ABC")) layer(UPPER);
    else if (!strcmp(key, "abc")) layer(LOWER);
    else if (!strcmp(key, "123")) layer(SIGNS);
    else if (!strcmp(key, "DEL")) lv_textarea_del_char(s_input);
    else if (!strcmp(key, "OK")) {
        const char *password = lv_textarea_get_text(s_input);
        if (strlen(password) < 8) return;  /* WPA passwords are never shorter */
        on_wifi_connect(s_ssid, password);
        back_settings();
    } else lv_textarea_add_text(s_input, key);
}

void settings_init(void)
{
    s_home = lv_scr_act();
    s_page = page("SETTINGS", back_home, NULL);
    s_status = lv_label_create(s_page);
    lv_obj_set_style_text_font(s_status, &font_text, 0);
    lv_obj_set_style_text_color(s_status, lv_color_hex(SOFT), 0);
    lv_label_set_long_mode(s_status, LV_LABEL_LONG_DOT);
    lv_obj_set_size(s_status, 440, 30);
    lv_obj_set_pos(s_status, 20, 72);
    s_list = lv_obj_create(s_page);
    lv_obj_remove_style_all(s_list);
    lv_obj_set_pos(s_list, 20, 112);
    lv_obj_set_size(s_list, 440, 286);
    lv_obj_set_flex_flow(s_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(s_list, 8, 0);
    lv_obj_set_scroll_dir(s_list, LV_DIR_VER);
    s_scan = button(s_page, 214, EMPTY, scan_tapped, NULL, "SCAN", &s_scan_text);
    lv_obj_set_pos(s_scan, 20, 412);
    s_forget = button(s_page, 214, EMPTY, forget_tapped, NULL, "FORGET WIFI", NULL);
    lv_obj_set_pos(s_forget, 246, 412);

    s_ask = page("", back_settings, &s_ask_title);
    lv_obj_set_style_text_font(s_ask_title, &font_text, 0);
    lv_label_set_long_mode(s_ask_title, LV_LABEL_LONG_DOT);
    lv_obj_set_size(s_ask_title, 380, 30);
    s_input = lv_textarea_create(s_ask);
    lv_textarea_set_one_line(s_input, true);
    lv_textarea_set_max_length(s_input, 63);
    lv_obj_set_pos(s_input, 20, 84);
    lv_obj_set_width(s_input, 440);
    lv_obj_set_style_text_font(s_input, &font_text, 0);
    lv_obj_set_style_text_color(s_input, lv_color_white(), 0);
    lv_obj_set_style_bg_color(s_input, lv_color_hex(EMPTY), 0);
    lv_obj_set_style_border_width(s_input, 0, 0);
    lv_obj_set_style_radius(s_input, 0, 0);
    lv_obj_set_style_border_color(s_input, lv_color_white(), LV_PART_CURSOR | LV_STATE_FOCUSED);
    lv_obj_t *hint = lv_label_create(s_ask);
    lv_obj_set_style_text_font(hint, &font_text, 0);
    lv_obj_set_style_text_color(hint, lv_color_hex(SOFT), 0);
    lv_label_set_text(hint, "At least 8 characters");
    lv_obj_set_pos(hint, 20, 148);
    s_keys = lv_btnmatrix_create(s_ask);
    lv_obj_set_size(s_keys, 480, 284);
    lv_obj_align(s_keys, LV_ALIGN_BOTTOM_MID, 0, 0);
    layer(LOWER);
    lv_obj_set_style_bg_color(s_keys, lv_color_hex(INK), 0);
    lv_obj_set_style_pad_all(s_keys, 6, 0);
    lv_obj_set_style_pad_gap(s_keys, 6, 0);
    lv_obj_set_style_text_font(s_keys, &font_text, LV_PART_ITEMS);
    lv_obj_set_style_text_color(s_keys, lv_color_white(), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(s_keys, lv_color_hex(EMPTY), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(s_keys, lv_color_hex(0x2c1e55), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(s_keys, lv_color_hex(SOFT), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(s_keys, lv_color_hex(0x5a45a0), LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_set_style_radius(s_keys, 0, LV_PART_ITEMS);
    lv_obj_set_style_shadow_width(s_keys, 0, LV_PART_ITEMS);
    lv_obj_set_style_border_width(s_keys, 0, 0);
    lv_obj_set_style_radius(s_keys, 0, 0);
    lv_obj_add_event_cb(s_keys, keyboard_event, LV_EVENT_VALUE_CHANGED, NULL);
}

void settings_open(void)
{
    lv_scr_load(s_page);
    on_wifi_scan();
}

void settings_ask_password(const char *ssid)
{
    char title[64];
    snprintf(s_ssid, sizeof(s_ssid), "%s", ssid);
    snprintf(title, sizeof(title), "Password for %s", s_ssid);
    lv_label_set_text(s_ask_title, title);
    lv_textarea_set_text(s_input, "");
    layer(LOWER);
    lv_scr_load(s_ask);
}

void settings_show(const char *status, bool can_forget, bool scanning, const ui_network_t *list, int count)
{
    if (strcmp(lv_label_get_text(s_status), status)) lv_label_set_text(s_status, status);
    const char *text = scanning ? "SCANNING..." : "SCAN AGAIN";
    if (strcmp(lv_label_get_text(s_scan_text), text)) lv_label_set_text(s_scan_text, text);
    if (can_forget) lv_obj_clear_flag(s_forget, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(s_forget, LV_OBJ_FLAG_HIDDEN);

    if (count > UI_NETWORKS) count = UI_NETWORKS;
    bool same = count == s_count;
    for (int i = 0; same && i < count; i++)
        same = !strcmp(list[i].ssid, s_networks[i].ssid) && list[i].open == s_networks[i].open;
    if (same) return;  /* rebuilding would swallow a tap */
    s_count = count;
    if (count) memcpy(s_networks, list, count * sizeof(*list));
    lv_obj_clean(s_list);
    for (intptr_t i = 0; i < count; i++) {
        lv_obj_t *l, *b = button(s_list, 440, EMPTY, network_tapped, (void *)i, s_networks[i].ssid, &l);
        lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
        lv_obj_set_size(l, 330, lv_font_get_line_height(&font_text));
        lv_obj_align(l, LV_ALIGN_LEFT_MID, 14, 0);
        if (s_networks[i].open) {
            lv_obj_t *o = lv_label_create(b);
            lv_obj_set_style_text_font(o, &font_text, 0);
            lv_obj_set_style_text_color(o, lv_color_hex(SOFT), 0);
            lv_label_set_text(o, "open");
            lv_obj_align(o, LV_ALIGN_RIGHT_MID, -14, 0);
        }
    }
}
