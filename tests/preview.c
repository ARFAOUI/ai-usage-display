/* Draws the real screen code into image files, one per animation frame. */
#include <stdio.h>
#include "lvgl.h"
#include "ui.h"

static lv_color_t fb[480 * 480], work[480 * 480];
static void flush(lv_disp_drv_t *d, const lv_area_t *a, lv_color_t *c)
{
    for (int y = a->y1; y <= a->y2; y++) for (int x = a->x1; x <= a->x2; x++) fb[y * 480 + x] = *c++;
    lv_disp_flush_ready(d);
}
static void save(const char *dir, int n)
{
    char name[300];
    snprintf(name, sizeof(name), "%s/%04d.ppm", dir, n);
    FILE *f = fopen(name, "wb");
    if (!f) return;
    fprintf(f, "P6 480 480 255\n");
    for (int i = 0; i < 480 * 480; i++) {
        uint32_t c = lv_color_to32(fb[i]);
        fputc(c >> 16, f); fputc(c >> 8, f); fputc(c, f);
    }
    fclose(f);
}
void on_refresh_button(void) {}
void on_wifi_scan(void) {}
void on_wifi_connect(const char *ssid, const char *password) {}
void on_wifi_forget(void) {}

static void run(int steps) { while (steps--) { lv_tick_inc(5); lv_timer_handler(); } }

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    lv_init();
    static lv_disp_draw_buf_t buf;
    static lv_disp_drv_t drv;
    lv_disp_draw_buf_init(&buf, work, NULL, 480 * 480);
    lv_disp_drv_init(&drv);
    drv.hor_res = drv.ver_res = 480;
    drv.draw_buf = &buf;
    drv.flush_cb = flush;
    lv_disp_drv_register(&drv);
    ui_init(argc > 2);
    const int64_t now = 1800000000;
    plan_view_t plans[PLAN_COUNT] = {
        { STATE_OK, true, { 41, now + 4680 * 60 } }, { STATE_OK, true, { 73, now + 6600 * 60 } },
        { STATE_OK, true, { 28, now + 17460 * 60 } }, { STATE_OK, true, { 84, now + 7320 * 60 } },
        { STATE_OK, true, { 9, now + 52 * 60 } } };
    if (argc > 2) {  /* problem states */
        plans[0].state = STATE_LOGIN;
        plans[2].state = STATE_OFF;
        plans[3] = (plan_view_t){ STATE_WAITING };
        plans[4] = (plan_view_t){ STATE_ERROR };
    }
    ui_show(plans, now, "UPDATED JUST NOW");
    for (int n = 0; n < 200; n++) {  /* 8 s at 25 frames a second */
        run(8);
        save(dir, n);
    }
    if (argc > 2) {
        const ui_network_t list[] = { { "Home" }, { "Home-Guest" }, { "Cafe Corner", true }, { "Office_5th_floor_long_name_2G" }, { "Printer" }, { "Attic" } };
        settings_open();
        settings_show("WiFi: connected to Home", true, false, list, 6);
        run(20);
        save(dir, 900);
        settings_ask_password("Home-Guest");
        run(20);
        save(dir, 901);
    }
    if (argc == 2) {  /* only Cursor changes: it blinks, then 28 becomes 21 */
        plans[2].usage.left = 21;
        for (int n = 1000; n < 1110; n++) {
            if (n % 25 == 0) ui_show(plans, now, "UPDATED JUST NOW");
            run(8);
            save(dir, n);
        }
    }
    return 0;
}
