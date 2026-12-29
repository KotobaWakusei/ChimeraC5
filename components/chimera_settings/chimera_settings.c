#include "chimera_settings.h"

#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "nvs.h"

#define SETTINGS_NS       "chimera"
#define KEY_AP_SSID       "ap_ssid"
#define KEY_AP_PASS       "ap_pass"
#define KEY_AP_CHANNEL    "ap_ch"
#define KEY_BLE_SCAN_SEC  "ble_sec"
#define KEY_AP_AUTH       "ap_auth"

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
    s->ap_channel = 6;
    s->ble_scan_sec = 8;
    snprintf(s->ap_auth, sizeof(s->ap_auth), "wpa2_wpa3");
}

static void sanitize(chimera_settings_t *s)
{
    s->ap_ssid[sizeof(s->ap_ssid) - 1] = '\0';
    s->ap_pass[sizeof(s->ap_pass) - 1] = '\0';
    s->ap_auth[sizeof(s->ap_auth) - 1] = '\0';
    if (strlen(s->ap_pass) < 8 || strlen(s->ap_pass) > 63) {
        snprintf(s->ap_pass, sizeof(s->ap_pass), "chimera1234");
    }
    if (s->ap_channel < 1 || s->ap_channel > 13) {
        s->ap_channel = 6;
    }
    if (s->ble_scan_sec < 2 || s->ble_scan_sec > 60) {
        s->ble_scan_sec = 8;
    }
    if (strcmp(s->ap_auth, "open") != 0 &&
        strcmp(s->ap_auth, "wpa2") != 0 &&
        strcmp(s->ap_auth, "wpa2_wpa3") != 0 &&
        strcmp(s->ap_auth, "wpa3") != 0) {
        snprintf(s->ap_auth, sizeof(s->ap_auth), "wpa2_wpa3");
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

    char buf[65];
    size_t len = sizeof(s->ap_ssid);
    if (nvs_get_str(h, KEY_AP_SSID, buf, &len) == ESP_OK) {
        copy_str(s->ap_ssid, sizeof(s->ap_ssid), buf);
    }
    len = sizeof(s->ap_pass);
    if (nvs_get_str(h, KEY_AP_PASS, buf, &len) == ESP_OK) {
        copy_str(s->ap_pass, sizeof(s->ap_pass), buf);
    }
    (void)nvs_get_u8(h, KEY_AP_CHANNEL, &s->ap_channel);
    (void)nvs_get_u16(h, KEY_BLE_SCAN_SEC, &s->ble_scan_sec);
    len = sizeof(s->ap_auth);
    if (nvs_get_str(h, KEY_AP_AUTH, buf, &len) == ESP_OK) {
        copy_str(s->ap_auth, sizeof(s->ap_auth), buf);
    }

    nvs_close(h);
    sanitize(s);
    ESP_LOGI(TAG, "loaded settings: ap_channel=%u ble_scan_sec=%u ap_auth=%s",
             (unsigned)s->ap_channel, (unsigned)s->ble_scan_sec, s->ap_auth);
    return ESP_OK;
}

esp_err_t chimera_settings_save(const chimera_settings_t *s)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(SETTINGS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) {
        return err;
    }

    err = nvs_set_str(h, KEY_AP_SSID, s->ap_ssid);
    if (err == ESP_OK) {
        err = nvs_set_str(h, KEY_AP_PASS, s->ap_pass);
    }
    if (err == ESP_OK) {
        err = nvs_set_u8(h, KEY_AP_CHANNEL, s->ap_channel);
    }
    if (err == ESP_OK) {
        err = nvs_set_u16(h, KEY_BLE_SCAN_SEC, s->ble_scan_sec);
    }
    if (err == ESP_OK) {
        err = nvs_set_str(h, KEY_AP_AUTH, s->ap_auth);
    }
    if (err == ESP_OK) {
        err = nvs_commit(h);
    }
    nvs_close(h);
    return err;
}
