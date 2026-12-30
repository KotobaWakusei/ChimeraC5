#include "mod_beacon.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_err.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "chimera_radio.h"
#include "chimera_settings.h"
#include "radio_core.h"

#define BEACON_TASK_STACK 3072
#define BEACON_TASK_PRIO  5
#define BEACON_MAX_FRAME  160

static const char *TAG = "beacon";

static const char *const s_preset_ssids[] = {
    "Free WiFi", "Starbucks WiFi", "eduroam", "Starlink",
    "ChinaNet-5G", "CMCC-Free", "KFC FREE WIFI", "McDonalds",
    "Hotel_Guest", "Airport_WiFi", "iPhone", "AndroidAP",
    "TP-LINK_5G", "HUAWEI-2.4G", "Xiaomi_Router", "Office-Guest",
    "Home_Network", "Linksys", "NETGEAR", "Printer-01",
    "CCTV_CAM", "IoT_Device", "Test-AP", "Get Free WiFi",
};
#define PRESET_COUNT ((int)(sizeof(s_preset_ssids) / sizeof(s_preset_ssids[0])))

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static mod_beacon_status_t s_st;
static volatile bool s_cancel = false;
static volatile bool s_busy = false;
static TaskHandle_t s_task = NULL;
static uint8_t s_channel = 6;
static uint8_t s_mode = 0;
static uint16_t s_interval_ms = 50;
static uint16_t s_secs = 30;

void mod_beacon_get_status(mod_beacon_status_t *out)
{
    portENTER_CRITICAL(&s_lock);
    *out = s_st;
    portEXIT_CRITICAL(&s_lock);
}

void mod_beacon_configure(uint8_t channel, uint8_t mode, uint16_t interval_ms, uint16_t secs)
{
    if (channel < 1 || channel > 13) {
        channel = 6;
    }
    if (interval_ms < 10) {
        interval_ms = 10;
    }
    if (interval_ms > 1000) {
        interval_ms = 1000;
    }
    s_channel = channel;
    s_mode = mode ? 1 : 0;
    s_interval_ms = interval_ms;
    s_secs = secs;
    portENTER_CRITICAL(&s_lock);
    s_st.channel = channel;
    s_st.mode = s_mode;
    s_st.interval_ms = interval_ms;
    s_st.secs = secs;
    portEXIT_CRITICAL(&s_lock);
}

static void make_random_ssid(char *ssid, uint8_t *len, int idx)
{
    static const char cs[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_";
    uint32_t r = esp_random();
    int n = 4 + (int)(r % 17u); /* 4..20 */
    if (n > 32) {
        n = 32;
    }
    for (int i = 0; i < n; i++) {
        ssid[i] = cs[esp_random() % (sizeof(cs) - 1)];
    }
    *len = (uint8_t)n;
    (void)idx;
}

static size_t build_beacon(uint8_t *f, const uint8_t *bssid, const char *ssid, uint8_t ssid_len,
                           uint8_t channel, uint16_t seq)
{
    size_t p = 0;
    memset(f, 0, 24 + 12 + 64 + 16);
    f[0] = 0x80; /* beacon */
    f[1] = 0x00;
    memset(&f[4], 0xff, 6);       /* DA broadcast */
    memcpy(&f[10], bssid, 6);     /* SA */
    memcpy(&f[16], bssid, 6);     /* BSSID */
    f[22] = (uint8_t)(seq << 4);  /* seq ctrl low (en_sys_seq 会覆盖) */
    f[23] = (uint8_t)(seq >> 4);
    p = 24;
    /* timestamp: 0 */
    memset(&f[p], 0, 8);
    p += 8;
    f[p++] = 0x64; /* beacon interval 100 TU */
    f[p++] = 0x00;
    f[p++] = 0x01; /* capability: ESS */
    f[p++] = 0x04;
    /* SSID IE */
    f[p++] = 0x00;
    f[p++] = ssid_len;
    if (ssid_len > 0) {
        memcpy(&f[p], ssid, ssid_len);
        p += ssid_len;
    }
    /* Supported rates */
    f[p++] = 0x01;
    f[p++] = 0x08;
    f[p++] = 0x82; f[p++] = 0x84; f[p++] = 0x8b; f[p++] = 0x96;
    f[p++] = 0x0c; f[p++] = 0x12; f[p++] = 0x18; f[p++] = 0x24;
    /* DS parameter */
    f[p++] = 0x03;
    f[p++] = 0x01;
    f[p++] = channel;
    /* TIM */
    f[p++] = 0x05;
    f[p++] = 0x04;
    f[p++] = 0x00; f[p++] = 0x01; f[p++] = 0x00; f[p++] = 0x00;
    return p;
}

static void beacon_task(void *arg)
{
    (void)arg;

    bool ch_ok = false;
    esp_err_t err = radio_core_set_band(RADIO_BAND_2G);
    if (err == ESP_OK && radio_core_set_channel(s_channel) == ESP_OK) {
        ch_ok = true;
    } else {
        ESP_LOGE(TAG, "set channel %u failed", (unsigned)s_channel);
    }

    uint8_t frame[BEACON_MAX_FRAME];
    uint8_t bssid[6];
    char ssid[33];
    uint8_t ssid_len = 0;
    int preset_idx = 0;
    uint16_t seq = 0;

    int64_t end_us = s_secs ? (esp_timer_get_time() + (int64_t)s_secs * 1000000LL) : 0;

    while (!s_cancel && ch_ok && (end_us == 0 || esp_timer_get_time() < end_us)) {
        if (s_mode == 1) {
            const char *name = s_preset_ssids[preset_idx % PRESET_COUNT];
            preset_idx++;
            ssid_len = (uint8_t)strlen(name);
            memcpy(ssid, name, ssid_len);
            /* 每个预设 SSID 固定一个本地管理 MAC（02:xx:...） */
            uint32_t h = (uint32_t)preset_idx * 2654435761u;
            bssid[0] = 0x02;
            memcpy(&bssid[1], &h, 4);
            bssid[5] = (uint8_t)(h >> 8);
        } else {
            make_random_ssid(ssid, &ssid_len, preset_idx++);
            esp_fill_random(bssid, 6);
            bssid[0] = (uint8_t)((bssid[0] & 0xfe) | 0x02);
        }

        size_t len = build_beacon(frame, bssid, ssid, ssid_len, s_channel, seq++);
        err = esp_wifi_80211_tx(WIFI_IF_AP, frame, (int)len, true);
        if (err == ESP_OK) {
            s_st.sent++;
        } else {
            s_st.failed++;
        }
        vTaskDelay(pdMS_TO_TICKS(s_interval_ms));
    }

    (void)radio_core_restore_default_ap();

    s_st.running = false;
    s_st.done = true;
    printf("EVT:task.state:{\"tool\":\"wifi.beacon\",\"state\":\"%s\"}\n",
           s_cancel ? "cancelled" : "done");
    chimera_radio_release("wifi.beacon");
    s_busy = false;
    s_cancel = false;
    s_task = NULL;
    vTaskDelete(NULL);
}

static esp_err_t beacon_run(int argc, char **argv)
{
    /* CLI：run wifi.beacon [ch] [secs] [interval_ms] [mode 0|1] [--authorized] */
    if (argc >= 1) {
        long ch = strtol(argv[0], NULL, 10);
        if (ch < 1 || ch > 13) {
            printf("usage: run wifi.beacon [ch 1-13] [secs] [interval_ms] [mode 0|1] [--authorized]\n");
            return ESP_ERR_INVALID_ARG;
        }
        chimera_settings_t sc;
        chimera_settings_load(&sc);
        long secs = 30;
        long itv = (sc.beacon_interval_ms >= 10 && sc.beacon_interval_ms <= 1000) ? sc.beacon_interval_ms : 50;
        int consumed = 1;
        if (argc >= 2 && argv[1][0] >= '0' && argv[1][0] <= '9') {
            secs = strtol(argv[1], NULL, 10);
            consumed++;
        }
        if (argc >= 3 && argv[2][0] >= '0' && argv[2][0] <= '9') {
            itv = strtol(argv[2], NULL, 10);
            consumed++;
        }
        long mode = s_mode;
        if (argc >= 4 && argv[3][0] >= '0' && argv[3][0] <= '9') {
            mode = strtol(argv[3], NULL, 10);
            consumed++;
        }
        (void)consumed;
        if (secs < 0 || secs > 3600 || itv < 10 || itv > 1000 || (mode != 0 && mode != 1)) {
            printf("usage: run wifi.beacon [ch 1-13] [secs] [interval_ms] [mode 0|1] [--authorized]\n");
            return ESP_ERR_INVALID_ARG;
        }
        mod_beacon_configure((uint8_t)ch, (uint8_t)mode, (uint16_t)itv, (uint16_t)secs);
    }

    if (s_busy) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!radio_core_is_ready()) {
        esp_err_t e = radio_core_init();
        if (e != ESP_OK) {
            return e;
        }
    }
    if (!chimera_radio_claim("wifi.beacon")) {
        return ESP_ERR_INVALID_STATE;
    }

    s_busy = true;
    s_cancel = false;
    portENTER_CRITICAL(&s_lock);
    s_st.running = true;
    s_st.done = false;
    s_st.sent = 0;
    s_st.failed = 0;
    portEXIT_CRITICAL(&s_lock);

    if (xTaskCreate(beacon_task, "beacon", BEACON_TASK_STACK, NULL, BEACON_TASK_PRIO, &s_task) != pdPASS) {
        s_busy = false;
        s_st.running = false;
        chimera_radio_release("wifi.beacon");
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

esp_err_t mod_beacon_stop(void)
{
    if (!s_busy) {
        return ESP_OK;
    }
    s_cancel = true;
    return ESP_OK;
}

static esp_err_t beacon_status(char *out, size_t out_len)
{
    const char *state = s_busy ? (s_cancel ? "stopping" : "running") : (s_st.done ? "done" : "idle");
    snprintf(out, out_len, "%s", state);
    return ESP_OK;
}

const chimera_tool_t chimera_tool_wifi_beacon = {
    .name = "wifi.beacon",
    .summary = "Beacon 泛洪（随机/预设 SSID 伪造，仅授权网络）",
    .category = CHIMERA_CAT_WIFI,
    .caps = CHIMERA_CAP_WIFI_2G | CHIMERA_CAP_ACTIVE,
    .init = NULL,
    .run = beacon_run,
    .stop = mod_beacon_stop,
    .status = beacon_status,
    .deinit = NULL,
};