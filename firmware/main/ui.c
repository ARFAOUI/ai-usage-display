#include "ui.h"
#include <stdio.h>
#include <string.h>
#include "lvgl.h"

LV_FONT_DECLARE(font_name)
LV_FONT_DECLARE(font_percent)
LV_FONT_DECLARE(font_reset)
LV_FONT_DECLARE(font_footer)

#define BLOCKS 10
#define PITCH  85

/* Intro, in ms: READY? flashes, rows power up one after another, then a shine. */
#define READY_END  1300
#define ROW_STEP   330
#define LETTER_MS  45
#define BLOCK_MS   75
#define ROW_MS     (BLOCK_MS * BLOCKS)
#define SHINE_MS   700
#define INTRO_END(count) (READY_END + (count) * ROW_STEP + ROW_MS + 250)
#define CHANGE_MS  3000 /* a bar blinks this long before its number changes */
#define CHANGE_BLINK_MS 300
#define LOW_LEFT   15   /* below this the last block blinks */

static const struct { const char *name; uint32_t color, last; } LOOK[PLAN_COUNT] = {
    [PLAN_CLAUDE] = { "CLAUDE",  0xD97757, 0xD97757 },
    [PLAN_OPENAI] = { "OPENAI",  0xFFFFFF, 0xFFFFFF },
    [PLAN_CURSOR] = { "CURSOR",  0xF54E00, 0xF54E00 },
    [PLAN_KIMI]   = { "KIMI K3", 0xFFFFFF, 0x4E6EF2 },
    [PLAN_GLM]    = { "GLM",     0x4268FA, 0x4268FA },
};

static struct { lv_obj_t *box, *name, *reset, *percent, *block[BLOCKS]; } rows[PLAN_COUNT];
static lv_obj_t *s_footer, *s_ready;

static plan_view_t s_plans[PLAN_COUNT];  /* on screen */
static plan_view_t s_next[PLAN_COUNT];   /* waiting while the bar blinks */
static bool s_changing[PLAN_COUNT], s_shine[PLAN_COUNT];
static uint32_t s_change_at[PLAN_COUNT], s_shine_at[PLAN_COUNT];
static int64_t s_now;
static char s_text[64];
static uint32_t s_intro_at;
static bool s_intro = true;

/* Setting the same value again would redraw it for nothing. */
static void set_text(lv_obj_t *l, const char *text)
{
    if (strcmp(lv_label_get_text(l), text)) lv_label_set_text(l, text);
}

static void set_color(lv_obj_t *o, uint32_t color)
{
    lv_color_t c = lv_color_hex(color);
    if (lv_obj_get_style_bg_color(o, 0).full != c.full) lv_obj_set_style_bg_color(o, c, 0);
}

static void set_visible(lv_obj_t *o, bool visible)
{
    if (visible == lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN))
        (visible ? lv_obj_clear_flag : lv_obj_add_flag)(o, LV_OBJ_FLAG_HIDDEN);
}

static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, lv_align_t align, int x, int y)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_obj_align(l, align, x, y);
    lv_label_set_text(l, "");
    return l;
}

static lv_obj_t *rect(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    return o;
}

static void draw(void);
static void on_frame(lv_timer_t *t) { draw(); }
static void refresh_tapped(void)
{
    ui_play_intro();
    on_refresh_button();
}

void ui_play_intro(void)
{
    s_intro = true;
    s_intro_at = lv_tick_get();
    memset(s_shine, 0, sizeof(s_shine));
}

static void shine(int i, int delay_ms)
{
    s_shine[i] = true;
    s_shine_at[i] = lv_tick_get() + delay_ms;
}

void ui_init(bool with_settings)
{
    lv_obj_t *screen = lv_scr_act();
    lv_obj_set_style_bg_color(screen, lv_color_hex(INK), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    for (int i = 0; i < PLAN_COUNT; i++) {
        lv_obj_t *box = rows[i].box = rect(screen, 20, 18 + i * PITCH, 440, 64, INK);
        rows[i].name = label(box, &font_name, 0xFFFFFF, LV_ALIGN_TOP_LEFT, 0, 4);
        rows[i].reset = label(box, &font_reset, SOFT, LV_ALIGN_TOP_RIGHT, 0, 0);
        rows[i].percent = label(box, &font_percent, LOOK[i].color, LV_ALIGN_TOP_RIGHT, 0, 37);
        for (int b = 0; b < BLOCKS; b++) rows[i].block[b] = rect(box, b * 36, 35, 32, 24, EMPTY);
    }
    s_ready = label(screen, &font_percent, 0xFFFFFF, LV_ALIGN_CENTER, 0, 0);
    s_footer = label(screen, &font_footer, SOFT, LV_ALIGN_BOTTOM_MID, 0, -15);
    lv_obj_align(ui_icon_button(screen, ICON_REFRESH, refresh_tapped), LV_ALIGN_BOTTOM_LEFT, 0, 0);
    if (with_settings) {
        lv_obj_align(ui_icon_button(screen, ICON_GEAR, settings_open), LV_ALIGN_BOTTOM_RIGHT, 0, 0);
        settings_init();
    }
    lv_timer_create(on_frame, 33, NULL);
    ui_play_intro();
}

static void reset_text(char *out, size_t size, const plan_view_t *p, int64_t now)
{
    if (p->state == STATE_LOGIN) { snprintf(out, size, "LOGIN AGAIN"); return; }
    if (p->state == STATE_ERROR) { snprintf(out, size, "NO ANSWER"); return; }
    if (!p->has_usage) { snprintf(out, size, "LOADING"); return; }
    if (!p->usage.resets_at || !now) { out[0] = 0; return; }
    int minutes = (int)((p->usage.resets_at - now + 59) / 60);
    if (minutes <= 0) snprintf(out, size, "RESET NOW");
    else if (minutes < 60) snprintf(out, size, "RESET %d MIN", minutes);
    else if (minutes < 1440) snprintf(out, size, "RESET %dH %dM", minutes / 60, minutes % 60);
    else snprintf(out, size, "RESET %dD %dH", minutes / 1440, minutes % 1440 / 60);
}

static int lit_blocks(const plan_view_t *p)
{
    if (!p->has_usage) return 0;
    int lit = (p->usage.left + 5) / 10;
    return lit || !p->usage.left ? lit : 1;
}

/* Everything on screen follows from the stored plans and the time. */
static void draw(void)
{
    int count = 0, row = 0;
    for (int i = 0; i < PLAN_COUNT; i++) count += s_plans[i].state != STATE_OFF;
    int t = s_intro ? (int)lv_tick_elaps(s_intro_at) : 1 << 20;
    if (s_intro && t >= INTRO_END(count)) {
        s_intro = false;
        /* runs across all rows, one slightly after another */
        for (int i = 0, n = 0; i < PLAN_COUNT; i++)
            if (s_plans[i].state != STATE_OFF) shine(i, 60 * n++);
    }
    bool blink = lv_tick_get() / 450 % 2;

    set_text(s_ready, "READY?");
    set_visible(s_ready, t < READY_END && t / 220 % 2 == 0);

    for (int i = 0; i < PLAN_COUNT; i++) {
        const plan_view_t *p = &s_plans[i];
        if (s_changing[i] && (s_intro || lv_tick_elaps(s_change_at[i]) >= CHANGE_MS)) {
            s_changing[i] = false;
            s_plans[i] = s_next[i];
            if (!s_intro) shine(i, 0);
        }
        bool off = s_changing[i] && lv_tick_elaps(s_change_at[i]) / CHANGE_BLINK_MS % 2 == 0;
        int sweep = s_shine[i] ? (int)(lv_tick_get() - s_shine_at[i]) : -1;
        if (sweep >= SHINE_MS) s_shine[i] = false;
        int r = t - READY_END - row * ROW_STEP;  /* ms since this row started */
        bool on = p->state != STATE_OFF;
        set_visible(rows[i].box, on && r >= 0);
        if (!on) continue;
        int y = 18 + (PLAN_COUNT - count) * PITCH / 2 + row * PITCH;
        if (lv_obj_get_style_y(rows[i].box, 0) != y) lv_obj_set_y(rows[i].box, y);

        char text[24];
        size_t letters = r < 0 ? 0 : r / LETTER_MS;
        snprintf(text, sizeof(text), "%.*s", (int)(letters > 20 ? 20 : letters), LOOK[i].name);
        set_text(rows[i].name, text);

        int lit = lit_blocks(p), shown = r >= ROW_MS ? lit : r / BLOCK_MS + 1;
        if (shown > lit) shown = lit;
        reset_text(text, sizeof(text), p, s_now);
        set_text(rows[i].reset, r >= ROW_MS ? text : "");
        if (!p->has_usage) snprintf(text, sizeof(text), "--");
        else {
            int left = p->usage.left, climb = r >= ROW_MS ? left : (r < 0 ? 0 : r) * 100 / ROW_MS;
            snprintf(text, sizeof(text), "%d%%", climb < left ? climb : left);
        }
        set_text(rows[i].percent, text);

        for (int b = 0; b < BLOCKS; b++) {
            uint32_t c = b >= shown ? EMPTY : b == lit - 1 ? LOOK[i].last : LOOK[i].color;
            /* the newest block flashes while the bar powers up */
            if (r < ROW_MS && b == shown - 1 && r % BLOCK_MS < BLOCK_MS / 2) c = SPARK;
            if (sweep >= 0 && b == sweep * BLOCKS / SHINE_MS && b < lit) c = SPARK;
            if (r >= ROW_MS && p->has_usage && p->usage.left < LOW_LEFT && b == lit - 1 && blink) c = EMPTY;
            if (off) c = EMPTY;
            set_color(rows[i].block[b], c);
        }
        row++;
    }
    set_text(s_footer, s_intro ? "" : s_text);
}

void ui_show(const plan_view_t plans[PLAN_COUNT], int64_t now, const char *footer)
{
    for (int i = 0; i < PLAN_COUNT; i++) {
        const plan_view_t *old = &s_plans[i], *new = &plans[i];
        bool changes = !s_intro && old->state != STATE_OFF && new->state != STATE_OFF &&
                       old->has_usage && new->has_usage && old->usage.left != new->usage.left;
        if (changes && !s_changing[i]) s_change_at[i] = lv_tick_get();
        s_changing[i] = changes;
        if (changes) s_next[i] = *new;
        else s_plans[i] = *new;
    }
    s_now = now;
    snprintf(s_text, sizeof(s_text), "%s", footer);
}
