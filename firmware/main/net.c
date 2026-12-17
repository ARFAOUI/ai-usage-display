#include "net.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_http_client.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#define MAX_BODY (64 * 1024)
static const char *TAG = "net";
static volatile bool s_connected, s_has_network, s_wrong_password, s_scanning, s_want_scan;
static esp_timer_handle_t s_retry;
static SemaphoreHandle_t s_lock;
static char s_ssid[33];
static ui_network_t s_found[UI_NETWORKS];
static int s_found_count;

static void retry(void *arg)
{
    if (s_has_network && !s_connected && !s_scanning && !s_want_scan) esp_wifi_connect();
}

static void retry_in(int seconds)
{
    esp_timer_stop(s_retry);
    esp_timer_start_once(s_retry, seconds * 1000000ULL);
}

static void collect_networks(void)
{
    static wifi_ap_record_t records[24];
    uint16_t count = 24;
    if (esp_wifi_scan_get_ap_records(&count, records) != ESP_OK) return;  /* strongest first */
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_found_count = 0;
    for (int i = 0; i < count && s_found_count < UI_NETWORKS; i++) {
        const char *ssid = (const char *)records[i].ssid;
        bool known = !ssid[0];
        for (int j = 0; j < s_found_count; j++) known |= !strcmp(s_found[j].ssid, ssid);
        if (known) continue;
        snprintf(s_found[s_found_count].ssid, sizeof(s_found[0].ssid), "%s", ssid);
        s_found[s_found_count++].open = records[i].authmode == WIFI_AUTH_OPEN;
    }
    xSemaphoreGive(s_lock);
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        s_connected = true;
        s_wrong_password = false;
        ESP_LOGI(TAG, "WiFi connected");
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        retry(NULL);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_SCAN_DONE) {
        collect_networks();
        s_scanning = false;
        if (!s_connected) retry_in(1);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        int reason = ((wifi_event_sta_disconnected_t *)data)->reason;
        s_connected = false;
        if (reason == WIFI_REASON_AUTH_FAIL || reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT ||
            reason == WIFI_REASON_HANDSHAKE_TIMEOUT) s_wrong_password = true;
        ESP_LOGW(TAG, "WiFi not connected, reason %d", reason);
        retry_in(5);
    }
}

void net_start(void)
{
    s_lock = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    const esp_timer_create_args_t timer = { .callback = retry, .name = "wifi_retry" };
    ESP_ERROR_CHECK(esp_timer_create(&timer, &s_retry));
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL));
    /* The WiFi library keeps the chosen network across restarts. */
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_FLASH));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    wifi_config_t saved;
    if (esp_wifi_get_config(WIFI_IF_STA, &saved) == ESP_OK && saved.sta.ssid[0]) {
        memcpy(s_ssid, saved.sta.ssid, 32);
        s_has_network = true;
    }
    ESP_ERROR_CHECK(esp_wifi_start());
}

bool net_connected(void) { return s_connected; }

void net_connect(const char *ssid, const char *password)
{
    wifi_config_t config = { 0 };
    memcpy(config.sta.ssid, ssid, strnlen(ssid, sizeof(config.sta.ssid)));
    memcpy(config.sta.password, password, strnlen(password, sizeof(config.sta.password)));
    config.sta.threshold.authmode = password[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    config.sta.pmf_cfg.capable = true;
    config.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    esp_wifi_disconnect();
    s_connected = s_wrong_password = false;
    snprintf(s_ssid, sizeof(s_ssid), "%s", ssid);
    esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &config);
    if (err != ESP_OK) ESP_LOGE(TAG, "could not save the network: %s", esp_err_to_name(err));
    s_has_network = err == ESP_OK;
    retry_in(1);
}

void net_forget(void)
{
    wifi_config_t empty = { 0 };
    s_has_network = s_connected = s_wrong_password = false;
    s_ssid[0] = 0;
    esp_wifi_disconnect();
    esp_wifi_set_config(WIFI_IF_STA, &empty);
}

void net_scan(void) { s_want_scan = true; }

void net_poll(void)
{
    if (!s_want_scan || s_scanning) return;
    /* A scan is refused while connecting, so pause that and try again next second. */
    if (!s_connected) esp_wifi_disconnect();
    if (esp_wifi_scan_start(NULL, false) == ESP_OK) {
        s_scanning = true;
        s_want_scan = false;
    }
}

int net_networks(ui_network_t *out)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    int count = s_found_count;
    memcpy(out, s_found, sizeof(s_found));
    xSemaphoreGive(s_lock);
    return count;
}

bool net_scanning(void) { return s_scanning || s_want_scan; }
bool net_has_network(void) { return s_has_network; }

void net_status(char *out, size_t size)
{
    if (!s_has_network) snprintf(out, size, "WiFi: choose a network");
    else if (s_connected) snprintf(out, size, "WiFi: connected to %s", s_ssid);
    else if (s_wrong_password) snprintf(out, size, "WiFi: check the password for %s", s_ssid);
    else snprintf(out, size, "WiFi: connecting to %s", s_ssid);
}

typedef struct { char *data; size_t length, size; bool failed; } buffer_t;

static esp_err_t on_http(esp_http_client_event_t *e)
{
    buffer_t *b = e->user_data;
    if (e->event_id != HTTP_EVENT_ON_DATA || b->failed) return ESP_OK;
    size_t need = b->length + e->data_len + 1;
    if (need > b->size) {
        size_t size = b->size ? b->size : 4096;
        while (size < need) size *= 2;
        char *bigger = size > MAX_BODY ? NULL : heap_caps_realloc(b->data, size, MALLOC_CAP_SPIRAM);
        if (!bigger) { b->failed = true; return ESP_OK; }
        b->data = bigger;
        b->size = size;
    }
    memcpy(b->data + b->length, e->data, e->data_len);
    b->length += e->data_len;
    b->data[b->length] = 0;
    return ESP_OK;
}

int net_request(const char *url, const header_t *headers, const char *post, const char *post_type, char **body)
{
    *body = NULL;
    if (strncmp(url, "https://", 8)) return 0;
    buffer_t buffer = { 0 };
    esp_http_client_config_t config = {
        .url = url,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 15000,
        .event_handler = on_http,
        .user_data = &buffer,
        .disable_auto_redirect = true,
        .user_agent = "ai-usage-display/0.1",
        .buffer_size = 4096,
        .buffer_size_tx = 8192,  /* access tokens can be several KB */
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) return 0;
    esp_http_client_set_header(client, "Accept", "application/json");
    for (const header_t *h = headers; h && h->name; h++) esp_http_client_set_header(client, h->name, h->value);
    if (post) {
        esp_http_client_set_method(client, HTTP_METHOD_POST);
        esp_http_client_set_header(client, "Content-Type", post_type);
        esp_http_client_set_post_field(client, post, strlen(post));
    }
    esp_err_t err = esp_http_client_perform(client);
    int status = err == ESP_OK ? esp_http_client_get_status_code(client) : 0;
    if (err != ESP_OK) ESP_LOGW(TAG, "request failed: %s", esp_err_to_name(err));
    esp_http_client_cleanup(client);
    if (!status || buffer.failed) free(buffer.data);
    else *body = buffer.data;
    return status;
}
