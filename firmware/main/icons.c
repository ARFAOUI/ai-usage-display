/* Pixel icons, drawn at double size to match the pixel fonts. */
#include "lvgl.h"
#include "ui.h"

#define N 13
static const char *ART[ICON_COUNT][N] = {
    [ICON_REFRESH] = {
        "....#####..#.",
        "..##.....###.",
        ".##.......##.",
        ".#......####.",
        "##...........",
        "##...........",
        "##...........",
        "##.........##",
        "##.........##",
        ".#.........#.",
        ".##.......##.",
        "..##.....##..",
        "....#####....",
    },
    [ICON_GEAR] = {
        ".....###.....",
        ".##..###..##.",
        ".###########.",
        "..#########..",
        "..###...###..",
        "####.....####",
        "####.....####",
        "####.....####",
        "..###...###..",
        "..#########..",
        ".###########.",
        ".##..###..##.",
        ".....###.....",
    },
    [ICON_CLOSE] = {
        ".............",
        ".##.......##.",
        ".###.....###.",
        "..###...###..",
        "...###.###...",
        "....#####....",
        ".....###.....",
        "....#####....",
        "...###.###...",
        "..###...###..",
        ".###.....###.",
        ".##.......##.",
        ".............",
    },
};

static void tapped_cb(lv_event_t *e) { ((void (*)(void))lv_event_get_user_data(e))(); }

lv_obj_t *ui_icon_button(lv_obj_t *parent, icon_t icon, void (*tapped)(void))
{
    static uint8_t pixels[ICON_COUNT][N * 2 * N * 2];
    static lv_img_dsc_t images[ICON_COUNT];
    for (int y = 0; y < N * 2; y++)
        for (int x = 0; x < N * 2; x++) pixels[icon][y * N * 2 + x] = ART[icon][y / 2][x / 2] == '#' ? 255 : 0;
    images[icon] = (lv_img_dsc_t){ .header = { .cf = LV_IMG_CF_ALPHA_8BIT, .w = N * 2, .h = N * 2 },
                                   .data_size = sizeof(pixels[icon]), .data = pixels[icon] };
    lv_obj_t *button = lv_obj_create(parent);
    lv_obj_remove_style_all(button);
    lv_obj_clear_flag(button, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(button, 64, 54);  /* much larger than the icon, easy to hit */
    lv_obj_add_event_cb(button, tapped_cb, LV_EVENT_CLICKED, tapped);
    lv_obj_t *image = lv_img_create(button);
    lv_img_set_src(image, &images[icon]);
    lv_obj_set_style_img_recolor_opa(image, LV_OPA_COVER, 0);
    lv_obj_set_style_img_recolor(image, lv_color_hex(SOFT), 0);
    lv_obj_center(image);
    lv_obj_set_style_bg_color(button, lv_color_hex(EMPTY), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_STATE_PRESSED);
    return button;
}
