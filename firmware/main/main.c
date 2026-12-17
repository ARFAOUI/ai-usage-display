#include <stdio.h>
#include <string.h>
#include <time.h>
#include "bsp_board.h"
#include "config.h"
#include "driver/ledc.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_sntp.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "link.h"
#include "lv_port.h"
#include "net.h"
#include "nvs_flash.h"
#include "plans.h"

#if REFRESH_MINUTES < 1
#error "REFRESH_MINUTES must be 1 or more"
#endif

static plan_view_t s_plans[PLAN_COUNT];
static int64_t s_updated;         /* uptime in seconds of the last good round, 0 = never */
static volatile bool s_ask_now;   /* refresh button */
static SemaphoreHandle_t s_lock;  /* guards s_plans and s_updated */

static int64_t uptime(void) { return 1 + esp_timer_get_time() / 1000000; }

/* ---- Where the numbers come from: one of three builds ---- */

#if DEMO_MODE

static int64_t now_seconds(void) { return uptime(); }
static void footer_text(char *out, size_t size, const char *age) { snprintf(out, size, "SAMPLE NUMBERS"); }

static void refresh_task(void *arg)
{
    static const struct { int left, minutes; } SAMPLE[PLAN_COUNT] = {
        { 41, 4680 }, { 73, 6600 }, { 28, 17460 }, { 84, 7320 }, { 9, 52 } };
    xSemaphoreTake(s_lock, portMAX_DELAY);
    for (int i = 0; i < PLAN_COUNT; i++)
        s_plans[i] = (plan_view_t){ .state = STATE_OK, .has_usage = true,
            .usage = { SAMPLE[i].left, now_seconds() + SAMPLE[i].minutes * 60 } };
    xSemaphoreGive(s_lock);
    vTaskDelete(NULL);
}

#elif STANDALONE  /* the screen reads the plans itself */

static int64_t now_seconds(void) { time_t t = time(NULL); return t > 1700000000 ? t : 0; }

static void footer_text(char *out, size_t size, const char *age)
{
    if (!net_has_network()) snprintf(out, size, "TAP THE GEAR FOR WIFI");
    else if (net_connected()) snprintf(out, size, "%s", age[0] ? age : "READING PLANS");
    else if (age[0]) snprintf(out, size, "NO WIFI, %s", age);
    else snprintf(out, size, "CONNECTING TO WIFI");
}

static void refresh_task(void *arg)
{
    esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, "pool.ntp.org");
    esp_sntp_init();
    while (!net_connected()) vTaskDelay(pdMS_TO_TICKS(250));
    /* Certificates and countdowns need the real time. */
    for (int i = 0; i < 120 && !now_seconds(); i++) vTaskDelay(pdMS_TO_TICKS(250));
    for (;;) {
        int64_t started = uptime();
        bool any = false;
        s_ask_now = false;
        for (int i = 0; i < PLAN_COUNT; i++) {
            if (s_plans[i].state == STATE_OFF) continue;
            plan_view_t plan = s_plans[i];  /* only this task writes */
            any |= plans_read(i, &plan);
            xSemaphoreTake(s_lock, portMAX_DELAY);
            s_plans[i] = plan;
            xSemaphoreGive(s_lock);
        }
        if (any) {
            xSemaphoreTake(s_lock, portMAX_DELAY);
            s_updated = uptime();
            xSemaphoreGive(s_lock);
        }
        /* The button cannot ask the providers more than once a minute. */
        while (!net_connected() || uptime() - started < (s_ask_now ? 60 : REFRESH_MINUTES * 60))
            vTaskDelay(pdMS_TO_TICKS(500));
    }
}

#else  /* the laptop reads the plans and answers over USB */

#define ASK_AGAIN_SECONDS 10
static int64_t now_seconds(void) { return uptime(); }  /* countdowns are relative, no clock needed */

static void footer_text(char *out, size_t size, const char *age)
{
    snprintf(out, size, "%s", age[0] ? age : "WAITING FOR LAPTOP");
}

static void refresh_task(void *arg)
{
    static char line[2048];
    size_t length = 0;
    bool skip = false;
    int64_t ask_at = 0;
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, 4096, 0, 0, NULL, 0));
    for (;;) {
        if (s_ask_now || uptime() >= ask_at) {
            s_ask_now = false;
            printf("\n{\"cmd\":\"refresh\"}\n");
            fflush(stdout);
            ask_at = uptime() + ASK_AGAIN_SECONDS;  /* until there is an answer */
        }
        char c;
        while (uart_read_bytes(UART_NUM_0, &c, 1, pdMS_TO_TICKS(200)) == 1) {
            if (c != '\n') {
                if (length < sizeof(line) - 1) line[length++] = c;
                else skip = true;
                continue;
            }
            line[length] = 0;
            length = 0;
            if (!skip) {
                xSemaphoreTake(s_lock, portMAX_DELAY);
                bool ok = link_parse(line, now_seconds(), s_plans);
                if (ok) s_updated = uptime();
                xSemaphoreGive(s_lock);
                if (ok) ask_at = uptime() + REFRESH_MINUTES * 60;
            }
            skip = false;
        }
    }
}

#endif

/* ---- Buttons ---- */

void on_refresh_button(void) { s_ask_now = true; }
#if STANDALONE && !DEMO_MODE
void on_wifi_scan(void) { net_scan(); }
void on_wifi_connect(const char *ssid, const char *password) { net_connect(ssid, password); }
void on_wifi_forget(void) { net_forget(); }

static void update_settings(void)
{
    static ui_network_t networks[UI_NETWORKS];
    char status[80];
    net_poll();
    int count = net_networks(networks);
    net_status(status, sizeof(status));
    lv_port_sem_take();
    settings_show(status, net_has_network(), net_scanning(), networks, count);
    lv_port_sem_give();
}
#define WITH_SETTINGS true
#else
void on_wifi_scan(void) {}
void on_wifi_connect(const char *ssid, const char *password) {}
void on_wifi_forget(void) {}
#define WITH_SETTINGS false
#endif

static void backlight_on(void)
{
    const ledc_timer_config_t timer = { .speed_mode = LEDC_LOW_SPEED_MODE, .timer_num = LEDC_TIMER_1,
        .duty_resolution = LEDC_TIMER_13_BIT, .freq_hz = 5000, .clk_cfg = LEDC_AUTO_CLK };
    const ledc_channel_config_t channel = { .speed_mode = LEDC_LOW_SPEED_MODE, .channel = LEDC_CHANNEL_1,
        .timer_sel = LEDC_TIMER_1, .intr_type = LEDC_INTR_DISABLE, .gpio_num = 45, .duty = 8191 * 80 / 100 };
    ESP_ERROR_CHECK(ledc_timer_config(&timer));
    ESP_ERROR_CHECK(ledc_channel_config(&channel));
}

void app_main(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
    s_lock = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(bsp_board_init());
    backlight_on();
    lv_port_init();
    lv_port_sem_take();
    ui_init(WITH_SETTINGS);
    lv_port_sem_give();
#if STANDALONE && !DEMO_MODE
    plans_init(s_plans);
    net_start();
#endif
    xTaskCreate(refresh_task, "refresh", 12 * 1024, NULL, 4, NULL);

    int64_t shown = 0;
    for (;;) {
        plan_view_t plans[PLAN_COUNT];
        xSemaphoreTake(s_lock, portMAX_DELAY);
        memcpy(plans, s_plans, sizeof(plans));
        int64_t updated = s_updated;
        xSemaphoreGive(s_lock);

        char age[32] = "", footer[64];
        int minutes = (int)((uptime() - updated) / 60);
        if (updated && minutes < 1) snprintf(age, sizeof(age), "UPDATED JUST NOW");
        else if (updated) snprintf(age, sizeof(age), "UPDATED %d MIN AGO", minutes);
        footer_text(footer, sizeof(footer), age);
        bool any = false;
        for (int i = 0; i < PLAN_COUNT; i++) any |= plans[i].state != STATE_OFF;
        if (updated && !any) snprintf(footer, sizeof(footer), "NO PLANS SET UP YET");

        lv_port_sem_take();
        ui_show(plans, now_seconds(), footer);
        if (updated != shown) {
            if (shown) ui_play_shine();
            else ui_play_intro();  /* first real numbers */
            shown = updated;
        }
        lv_port_sem_give();
#if STANDALONE && !DEMO_MODE
        update_settings();
#endif
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
