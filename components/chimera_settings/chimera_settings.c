#include "chimera_settings.h"

#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "nvs.h"

#define SETTINGS_NS       "chimera"
#define KEY_AP_SSID       "ap_ssid"
#define KEY_AP_PASS       "ap_pass"
#define KEY_AP_CHANNEL    "ap_ch"
#define KEY_AP_MAXCONN    "ap_maxconn"
#define KEY_AP_HIDDEN     "ap_hidden"
#define KEY_AP_AUTH       "ap_auth"
#define KEY_SC_ACTIVE     "sc_active"
#define KEY_SC_MIN        "sc_min"
#define KEY_SC_MAX        "sc_max"
#define KEY_SC_HIDDEN     "sc_hidden"
#define KEY_BLE_SCAN_SEC  "ble_sec"
#define KEY_UI_LANG       "ui_lang"
#define KEY_UI_REFRESH    "ui_refresh"
#define KEY_DEAUTH_BURST  "d_burst"
#define KEY_DEAUTH_INT    "d_int"
#define KEY_DEAUTH_REASON "d_reason"
#define KEY_DEAUTH_ROT    "d_rot"
#define KEY_BEACON_RSN    "b_rsn"
#define KEY_BEACON_INT    "b_int"
#define KEY_BLE_SPAM_MS   "s_ms"
#define KEY_LED_BRIGHT    "led_bright"
#define KEY_BOOT_SCAN     "boot_scan"
#define KEY_THERM_THR     "thr_c"
#define KEY_THERM_STOP    "stp_c"

static const char *TAG = "settings";

static void copy_str(char *dst, size_t dst_size, const char *src)
{
    size_t n = strnlen(src, dst_size - 1);
    memcpy(dst, src, n);
    dst[n] = '\0';
}

void chimera_settings_defaults(chimera_settings_t *s)
{
    memset(s, 0, sizeof(*s));
    s->ap_ssid[0] = '\0';
    snprintf(s->ap_pass, sizeof(s->ap_pass), "chimera1234");
    snprintf(s->ap_auth, sizeof(s->ap_auth), "wpa2_wpa3");
    s->ap_channel = 6;
    s->ap_max_conn = 2;
    s->ap_hidden = 0;
    s->scan_active = 1;
    s->scan_show_hidden = 1;
    s->scan_min_ms = 40;
    s->scan_max_ms = 120;
    s->ble_scan_sec = 8;
    snprintf(s->ui_lang, sizeof(s->ui_lang), "zh");
    s->ui_refresh_ms = 1000;
    s->deauth_burst = 4;
    s->deauth_interval_ms = 20;
    s->deauth_reason = 7;
    s->deauth_rot = 0;
    s->beacon_rsn = 1;
    s->beacon_interval_ms = 50;
    s->ble_spam_ms = 100;
    s->led_bright = 35;
    s->boot_scan = 1;
    s->thermal_throttle = 80;
    s->thermal_stop = 90;
}

static bool lang_valid(const char *lang)
{
    return strcmp(lang, "zh") == 0 || strcmp(lang, "en") == 0 || strcmp(lang, "ja") == 0;
}

static void sanitize(chimera_settings_t *s)
{
    s->ap_ssid[sizeof(s->ap_ssid) - 1] = '\0';
    s->ap_pass[sizeof(s->ap_pass) - 1] = '\0';
    s->ap_auth[sizeof(s->ap_auth) - 1] = '\0';
    s->ui_lang[sizeof(s->ui_lang) - 1] = '\0';

    if (strlen(s->ap_pass) < 8 || strlen(s->ap_pass) > 63) {
        snprintf(s->ap_pass, sizeof(s->ap_pass), "chimera1234");
    }
    if (s->ap_channel < 1 || s->ap_channel > 13) {
        s->ap_channel = 6;
    }
    if (s->ap_max_conn < 1 || s->ap_max_conn > 4) {
        s->ap_max_conn = 2;
    }
    if (s->ap_hidden > 1) {
        s->ap_hidden = 0;
    }
    if (strcmp(s->ap_auth, "open") != 0 &&
        strcmp(s->ap_auth, "wpa2") != 0 &&
        strcmp(s->ap_auth, "wpa2_wpa3") != 0 &&
        strcmp(s->ap_auth, "wpa3") != 0) {
        snprintf(s->ap_auth, sizeof(s->ap_auth), "wpa2_wpa3");
    }
    if (s->scan_active > 1) {
        s->scan_active = 1;
    }
    if (s->scan_show_hidden > 1) {
        s->scan_show_hidden = 1;
    }
    if (s->scan_min_ms < 20 || s->scan_min_ms > 500) {
        s->scan_min_ms = 40;
    }
    if (s->scan_max_ms < 40 || s->scan_max_ms > 1000) {
        s->scan_max_ms = 120;
    }
    if (s->scan_max_ms < s->scan_min_ms) {
        s->scan_max_ms = s->scan_min_ms;
    }
    if (s->ble_scan_sec < 2 || s->ble_scan_sec > 60) {
        s->ble_scan_sec = 8;
    }
    if (!lang_valid(s->ui_lang)) {
        snprintf(s->ui_lang, sizeof(s->ui_lang), "zh");
    }
    if (s->ui_refresh_ms < 500 || s->ui_refresh_ms > 5000) {
        s->ui_refresh_ms = 1000;
    }
    if (s->deauth_burst < 1 || s->deauth_burst > 32) {
        s->deauth_burst = 4;
    }
    if (s->deauth_interval_ms < 10 || s->deauth_interval_ms > 2000) {
        s->deauth_interval_ms = 20;
    }
    if (s->deauth_reason < 1 || s->deauth_reason > 127) {
        s->deauth_reason = 7;
    }
    if (s->deauth_rot > 1) {
        s->deauth_rot = 0;
    }
    if (s->beacon_rsn > 1) {
        s->beacon_rsn = 1;
    }
    if (s->beacon_interval_ms < 10 || s->beacon_interval_ms > 1000) {
        s->beacon_interval_ms = 50;
    }
    if (s->ble_spam_ms < 10 || s->ble_spam_ms > 1000) {
        s->ble_spam_ms = 100;
    }
    if (s->led_bright > 100) {
        s->led_bright = 35;
    }
    if (s->boot_scan > 1) {
        s->boot_scan = 1;
    }
    if (s->thermal_throttle < 20 || s->thermal_throttle > 100) {
        s->thermal_throttle = 80;
    }
    if (s->thermal_stop < 21 || s->thermal_stop > 110 || s->thermal_stop <= s->thermal_throttle) {
        s->thermal_throttle = 80;
        s->thermal_stop = 90;
    }
}

static void get_str(nvs_handle_t h, const char *key, char *dst, size_t dst_size, char *buf, size_t buf_size)
{
    size_t len = buf_size;
    if (nvs_get_str(h, key, buf, &len) == ESP_OK) {
        copy_str(dst, dst_size, buf);
    }
}

esp_err_t chimera_settings_load(chimera_settings_t *s)
{
    chimera_settings_defaults(s);

    nvs_handle_t h;
    esp_err_t err = nvs_open(SETTINGS_NS, NVS_READONLY, &h);
    if (err != ESP_OK) {
        return ESP_OK; /* 首次启动还没有命名空间 */
    }

    char buf[96];
    get_str(h, KEY_AP_SSID, s->ap_ssid, sizeof(s->ap_ssid), buf, sizeof(buf));
    get_str(h, KEY_AP_PASS, s->ap_pass, sizeof(s->ap_pass), buf, sizeof(buf));
    get_str(h, KEY_AP_AUTH, s->ap_auth, sizeof(s->ap_auth), buf, sizeof(buf));
    get_str(h, KEY_UI_LANG, s->ui_lang, sizeof(s->ui_lang), buf, sizeof(buf));

    (void)nvs_get_u8(h, KEY_AP_CHANNEL, &s->ap_channel);
    (void)nvs_get_u8(h, KEY_AP_MAXCONN, &s->ap_max_conn);
    (void)nvs_get_u8(h, KEY_AP_HIDDEN, &s->ap_hidden);
    (void)nvs_get_u8(h, KEY_SC_ACTIVE, &s->scan_active);
    (void)nvs_get_u8(h, KEY_SC_HIDDEN, &s->scan_show_hidden);
    (void)nvs_get_u16(h, KEY_SC_MIN, &s->scan_min_ms);
    (void)nvs_get_u16(h, KEY_SC_MAX, &s->scan_max_ms);
    (void)nvs_get_u16(h, KEY_BLE_SCAN_SEC, &s->ble_scan_sec);
    (void)nvs_get_u16(h, KEY_UI_REFRESH, &s->ui_refresh_ms);
    (void)nvs_get_u8(h, KEY_DEAUTH_BURST, &s->deauth_burst);
    (void)nvs_get_u16(h, KEY_DEAUTH_INT, &s->deauth_interval_ms);
    (void)nvs_get_u8(h, KEY_DEAUTH_REASON, &s->deauth_reason);
    (void)nvs_get_u8(h, KEY_DEAUTH_ROT, &s->deauth_rot);
    (void)nvs_get_u8(h, KEY_BEACON_RSN, &s->beacon_rsn);
    (void)nvs_get_u16(h, KEY_BEACON_INT, &s->beacon_interval_ms);
    (void)nvs_get_u16(h, KEY_BLE_SPAM_MS, &s->ble_spam_ms);
    (void)nvs_get_u8(h, KEY_LED_BRIGHT, &s->led_bright);
    (void)nvs_get_u8(h, KEY_BOOT_SCAN, &s->boot_scan);
    (void)nvs_get_u8(h, KEY_THERM_THR, &s->thermal_throttle);
    (void)nvs_get_u8(h, KEY_THERM_STOP, &s->thermal_stop);

    nvs_close(h);
    sanitize(s);
    ESP_LOGI(TAG, "loaded: ch=%u maxconn=%u hidden=%u auth=%s scan(act=%u hid=%u %u-%ums) ble=%us lang=%s ref=%ums",
             (unsigned)s->ap_channel, (unsigned)s->ap_max_conn, (unsigned)s->ap_hidden, s->ap_auth,
             (unsigned)s->scan_active, (unsigned)s->scan_show_hidden,
             (unsigned)s->scan_min_ms, (unsigned)s->scan_max_ms,
             (unsigned)s->ble_scan_sec, s->ui_lang, (unsigned)s->ui_refresh_ms);
    return ESP_OK;
}

esp_err_t chimera_settings_save(const chimera_settings_t *s)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(SETTINGS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) {
        return err;
    }

    if (err == ESP_OK) err = nvs_set_str(h, KEY_AP_SSID, s->ap_ssid);
    if (err == ESP_OK) err = nvs_set_str(h, KEY_AP_PASS, s->ap_pass);
    if (err == ESP_OK) err = nvs_set_str(h, KEY_AP_AUTH, s->ap_auth);
    if (err == ESP_OK) err = nvs_set_u8(h, KEY_AP_CHANNEL, s->ap_channel);
    if (err == ESP_OK) err = nvs_set_u8(h, KEY_AP_MAXCONN, s->ap_max_conn);
    if (err == ESP_OK) err = nvs_set_u8(h, KEY_AP_HIDDEN, s->ap_hidden);
    if (err == ESP_OK) err = nvs_set_u8(h, KEY_SC_ACTIVE, s->scan_active);
    if (err == ESP_OK) err = nvs_set_u8(h, KEY_SC_HIDDEN, s->scan_show_hidden);
    if (err == ESP_OK) err = nvs_set_u16(h, KEY_SC_MIN, s->scan_min_ms);
    if (err == ESP_OK) err = nvs_set_u16(h, KEY_SC_MAX, s->scan_max_ms);
    if (err == ESP_OK) err = nvs_set_u16(h, KEY_BLE_SCAN_SEC, s->ble_scan_sec);
    if (err == ESP_OK) err = nvs_set_str(h, KEY_UI_LANG, s->ui_lang);
    if (err == ESP_OK) err = nvs_set_u16(h, KEY_UI_REFRESH, s->ui_refresh_ms);
    if (err == ESP_OK) err = nvs_set_u8(h, KEY_DEAUTH_BURST, s->deauth_burst);
    if (err == ESP_OK) err = nvs_set_u16(h, KEY_DEAUTH_INT, s->deauth_interval_ms);
    if (err == ESP_OK) err = nvs_set_u8(h, KEY_DEAUTH_REASON, s->deauth_reason);
    if (err == ESP_OK) err = nvs_set_u8(h, KEY_DEAUTH_ROT, s->deauth_rot);
    if (err == ESP_OK) err = nvs_set_u8(h, KEY_BEACON_RSN, s->beacon_rsn);
    if (err == ESP_OK) err = nvs_set_u16(h, KEY_BEACON_INT, s->beacon_interval_ms);
    if (err == ESP_OK) err = nvs_set_u16(h, KEY_BLE_SPAM_MS, s->ble_spam_ms);
    if (err == ESP_OK) err = nvs_set_u8(h, KEY_LED_BRIGHT, s->led_bright);
    if (err == ESP_OK) err = nvs_set_u8(h, KEY_BOOT_SCAN, s->boot_scan);
    if (err == ESP_OK) err = nvs_set_u8(h, KEY_THERM_THR, s->thermal_throttle);
    if (err == ESP_OK) err = nvs_set_u8(h, KEY_THERM_STOP, s->thermal_stop);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}
