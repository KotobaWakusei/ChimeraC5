#include "mod_scan.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_err.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "chimera_radio.h"
#include "chimera_settings.h"
#include "radio_core.h"

#define SCAN_MAX_APS    64
#define SCAN_TASK_STACK 4096
#define SCAN_TASK_PRIO  5

static volatile bool s_running = false;
static volatile bool s_cancel = false;
static volatile bool s_done = false;
static TaskHandle_t s_task = NULL;

static mod_scan_result_t s_results[MOD_SCAN_MAX_RESULTS];
static int s_result_count = 0;

const char *mod_scan_auth_name(int mode)
{
    switch ((wifi_auth_mode_t)mode) {
    case WIFI_AUTH_OPEN: return "open";
    case WIFI_AUTH_WEP: return "wep";
    case WIFI_AUTH_WPA_PSK: return "wpa";
    case WIFI_AUTH_WPA2_PSK: return "wpa2";
    case WIFI_AUTH_WPA_WPA2_PSK: return "wpa/wpa2";
    case WIFI_AUTH_ENTERPRISE: return "wpa2-ent";
    case WIFI_AUTH_WPA3_PSK: return "wpa3";
    case WIFI_AUTH_WPA2_WPA3_PSK: return "wpa2/wpa3";
    case WIFI_AUTH_WAPI_PSK: return "wapi";
    case WIFI_AUTH_OWE: return "owe";
    case WIFI_AUTH_WPA3_ENT_192: return "wpa3-ent-192";
    case WIFI_AUTH_WPA3_EXT_PSK: return "wpa3";
    case WIFI_AUTH_WPA3_EXT_PSK_MIXED_MODE: return "wpa2/wpa3";
    case WIFI_AUTH_DPP: return "dpp";
    case WIFI_AUTH_WPA3_ENTERPRISE: return "wpa3-ent";
    case WIFI_AUTH_WPA2_WPA3_ENTERPRISE: return "wpa2/wpa3-ent";
    case WIFI_AUTH_WPA_ENTERPRISE: return "wpa-ent";
    default: return "unknown";
    }
}

bool mod_scan_auth_is_wpa3(int mode)
{
    switch ((wifi_auth_mode_t)mode) {
    case WIFI_AUTH_WPA3_PSK:
    case WIFI_AUTH_WPA2_WPA3_PSK:
    case WIFI_AUTH_WPA3_ENT_192:
    case WIFI_AUTH_WPA3_EXT_PSK:
    case WIFI_AUTH_WPA3_EXT_PSK_MIXED_MODE:
    case WIFI_AUTH_DPP:
    case WIFI_AUTH_WPA3_ENTERPRISE:
    case WIFI_AUTH_WPA2_WPA3_ENTERPRISE:
        return true;
    default:
        return false;
    }
}

bool mod_scan_auth_is_owe(int mode)
{
    return (wifi_auth_mode_t)mode == WIFI_AUTH_OWE;
}

bool mod_scan_is_running(void)
{
    return s_running;
}

bool mod_scan_is_done(void)
{
    return s_done;
}

int mod_scan_result_count(void)
{
    return s_result_count;
}

const mod_scan_result_t *mod_scan_results(void)
{
    return s_results;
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
    printf(",\"rssi\":%d,\"auth\":\"%s\",\"wpa3\":%s,\"owe\":%s}\n",
           (int)ap->rssi, mod_scan_auth_name((int)ap->authmode),
           mod_scan_auth_is_wpa3((int)ap->authmode) ? "true" : "false",
           mod_scan_auth_is_owe((int)ap->authmode) ? "true" : "false");

    /* 同时缓存一份供 WebUI / 后续模块读取（边扫边写，WebUI 只在同时读到部分结果） */
    if (s_result_count < MOD_SCAN_MAX_RESULTS) {
        mod_scan_result_t *r = &s_results[s_result_count++];
        r->band = (band == RADIO_BAND_5G) ? 1 : 0;
        r->channel = ap->primary;
        r->rssi = ap->rssi;
        r->authmode = (uint8_t)ap->authmode;
        memcpy(r->bssid, ap->bssid, 6);
        memcpy(r->ssid, ap->ssid, sizeof(r->ssid));
        r->ssid[sizeof(r->ssid) - 1] = '\0';
    }
}

static void scan_band(radio_band_t band, const chimera_settings_t *sc)
{
    const char *band_name = radio_core_band_name(band);

    esp_err_t err = radio_core_set_band(band);
    if (err != ESP_OK) {
        printf("EVT:wifi.scan.error:{\"band\":\"%s\",\"err\":\"%s\"}\n",
               band_name, esp_err_to_name(err));
        return;
    }

    wifi_scan_config_t cfg = {0};
    cfg.show_hidden = (sc->scan_show_hidden != 0);
    if (sc->scan_active) {
        cfg.scan_type = WIFI_SCAN_TYPE_ACTIVE;
        cfg.scan_time.active.min = sc->scan_min_ms;
        cfg.scan_time.active.max = sc->scan_max_ms;
    } else {
        cfg.scan_type = WIFI_SCAN_TYPE_PASSIVE;
        cfg.scan_time.passive = sc->scan_max_ms;
    }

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

    s_result_count = 0;
    s_done = false;

    /* 每次扫描读取一次持久化设置（主动/被动、驻留时间、隐藏 SSID） */
    chimera_settings_t sc;
    chimera_settings_load(&sc);

    scan_band(RADIO_BAND_2G, &sc);
    if (!s_cancel) {
        scan_band(RADIO_BAND_5G, &sc);
    }

    /* 扫描会切到 5G-only；结束后必须切回 2.4G，否则 SoftAP（WebUI）会掉线/无法工作 */
    (void)radio_core_set_band(RADIO_BAND_2G);

    s_done = true;
    printf("EVT:task.state:{\"tool\":\"wifi.scan\",\"state\":\"%s\"}\n",
           s_cancel ? "cancelled" : "done");
    chimera_radio_release("wifi.scan");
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

    if (!chimera_radio_claim("wifi.scan")) {
        return ESP_ERR_INVALID_STATE;
    }
    s_cancel = false;
    s_running = true;
    if (xTaskCreate(scan_task, "wifi_scan", SCAN_TASK_STACK, NULL, SCAN_TASK_PRIO, &s_task) != pdPASS) {
        s_running = false;
        chimera_radio_release("wifi.scan");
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
