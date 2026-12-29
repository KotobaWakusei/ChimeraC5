#include "mod_scan.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_err.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "radio_core.h"

#define SCAN_MAX_APS    64
#define SCAN_TASK_STACK 4096
#define SCAN_TASK_PRIO  5

static volatile bool s_running = false;
static volatile bool s_cancel = false;
static TaskHandle_t s_task = NULL;

static const char *authmode_str(wifi_auth_mode_t mode)
{
    switch (mode) {
    case WIFI_AUTH_OPEN: return "open";
    case WIFI_AUTH_WEP: return "wep";
    case WIFI_AUTH_WPA_PSK: return "wpa";
    case WIFI_AUTH_WPA2_PSK: return "wpa2";
    case WIFI_AUTH_WPA_WPA2_PSK: return "wpa/wpa2";
    case WIFI_AUTH_WPA2_ENTERPRISE: return "wpa2-ent";
    case WIFI_AUTH_WPA3_PSK: return "wpa3";
    case WIFI_AUTH_WPA2_WPA3_PSK: return "wpa2/wpa3";
    case WIFI_AUTH_WAPI_PSK: return "wapi";
    case WIFI_AUTH_OWE: return "owe";
    default: return "unknown";
    }
}

/* 按 JSON 字符串规则输出 SSID：转义引号/反斜杠，控制字符转 \u00xx */
static void print_json_str(const uint8_t *ssid)
{
    putchar('"');
    for (size_t i = 0; i < 32 && ssid[i] != '\0'; i++) {
        uint8_t c = ssid[i];
        if (c == '"' || c == '\\') {
            putchar('\\');
            putchar(c);
        } else if (c < 0x20 || c == 0x7f) {
            printf("\\u%04x", c);
        } else {
            putchar(c);
        }
    }
    putchar('"');
}

static void emit_ap(const wifi_ap_record_t *ap, radio_band_t band)
{
    char bssid[18];
    snprintf(bssid, sizeof(bssid), "%02x:%02x:%02x:%02x:%02x:%02x",
             ap->bssid[0], ap->bssid[1], ap->bssid[2],
             ap->bssid[3], ap->bssid[4], ap->bssid[5]);

    printf("EVT:wifi.scan.ap:{\"band\":\"%s\",\"ch\":%u,\"bssid\":\"%s\",\"ssid\":",
           radio_core_band_name(band), (unsigned)ap->primary, bssid);
    print_json_str(ap->ssid);
    printf(",\"rssi\":%d,\"auth\":\"%s\"}\n", (int)ap->rssi, authmode_str(ap->authmode));
}

static void scan_band(radio_band_t band)
{
    const char *band_name = radio_core_band_name(band);

    esp_err_t err = radio_core_set_band(band);
    if (err != ESP_OK) {
        printf("EVT:wifi.scan.error:{\"band\":\"%s\",\"err\":\"%s\"}\n",
               band_name, esp_err_to_name(err));
        return;
    }

    wifi_scan_config_t cfg = {0};
    cfg.show_hidden = true;
    cfg.scan_type = WIFI_SCAN_TYPE_ACTIVE;
    cfg.scan_time.active.min = 40;
    cfg.scan_time.active.max = 120;

    /* 阻塞式扫描：返回时结果已就绪；stop 时 esp_wifi_scan_stop() 会让它提前返回 */
    err = esp_wifi_scan_start(&cfg, true);
    if (err != ESP_OK) {
        printf("EVT:wifi.scan.error:{\"band\":\"%s\",\"err\":\"%s\"}\n",
               band_name, esp_err_to_name(err));
        return;
    }

    uint16_t num = 0;
    if (esp_wifi_scan_get_ap_num(&num) != ESP_OK) {
        esp_wifi_clear_ap_list();
        return;
    }
    if (num > SCAN_MAX_APS) {
        num = SCAN_MAX_APS;
    }

    wifi_ap_record_t *records = calloc(num > 0 ? num : 1, sizeof(wifi_ap_record_t));
    if (records == NULL) {
        esp_wifi_clear_ap_list();
        printf("EVT:wifi.scan.error:{\"band\":\"%s\",\"err\":\"NO_MEM\"}\n", band_name);
        return;
    }

    uint16_t got = num;
    err = esp_wifi_scan_get_ap_records(&got, records); /* 调用后会释放驱动侧 AP 列表内存 */
    if (err == ESP_OK) {
        printf("EVT:wifi.scan.band:{\"band\":\"%s\",\"count\":%u}\n",
               band_name, (unsigned)got);
        for (uint16_t i = 0; i < got; i++) {
            emit_ap(&records[i], band);
        }
    }
    free(records);
}

static void scan_task(void *arg)
{
    (void)arg;

    scan_band(RADIO_BAND_2G);
    if (!s_cancel) {
        scan_band(RADIO_BAND_5G);
    }

    printf("EVT:task.state:{\"tool\":\"wifi.scan\",\"state\":\"%s\"}\n",
           s_cancel ? "cancelled" : "done");
    s_running = false;
    s_cancel = false;
    s_task = NULL;
    vTaskDelete(NULL);
}

static esp_err_t scan_init(void)
{
    return radio_core_init();
}

static esp_err_t scan_run(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    if (!radio_core_is_ready()) {
        esp_err_t err = radio_core_init();
        if (err != ESP_OK) {
            return err;
        }
    }
    if (s_running) {
        return ESP_ERR_INVALID_STATE;
    }

    s_cancel = false;
    s_running = true;
    if (xTaskCreate(scan_task, "wifi_scan", SCAN_TASK_STACK, NULL, SCAN_TASK_PRIO, &s_task) != pdPASS) {
        s_running = false;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

static esp_err_t scan_stop(void)
{
    if (!s_running) {
        return ESP_OK;
    }
    s_cancel = true;
    (void)esp_wifi_scan_stop();
    return ESP_OK;
}

static esp_err_t scan_status(char *out, size_t out_len)
{
    const char *state = "idle";
    if (s_running) {
        state = s_cancel ? "stopping" : "running";
    }
    snprintf(out, out_len, "%s", state);
    return ESP_OK;
}

const chimera_tool_t chimera_tool_wifi_scan = {
    .name = "wifi.scan",
    .summary = "双频 AP 扫描（2.4GHz + 5GHz）",
    .category = CHIMERA_CAT_WIFI,
    .caps = CHIMERA_CAP_WIFI_2G | CHIMERA_CAP_WIFI_5G,
    .init = scan_init,
    .run = scan_run,
    .stop = scan_stop,
    .status = scan_status,
    .deinit = NULL,
};