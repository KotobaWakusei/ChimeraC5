#pragma once

#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * 持久化设置（NVS namespace "chimera"），仿 Deauther 的 settings 页：
 * 保存后掉电不丢，重启生效。
 */
typedef struct {
    char     ap_ssid[33];   /* 空字符串 = 自动使用 "ChimeraC5-<MAC 后两字节>" */
    char     ap_pass[65];   /* 8-63 字符，WPA2 / WPA2+WPA3 / WPA3-PSK */
    uint8_t  ap_channel;    /* 1-13 */
    uint16_t ble_scan_sec;  /* BLE 被动扫描时长（秒），2-60 */
    char     ap_auth[16];   /* open / wpa2 / wpa2_wpa3 / wpa3 */
} chimera_settings_t;

void chimera_settings_defaults(chimera_settings_t *s);

/* 读取失败（首次启动/校验不过）时回填默认值并返回 ESP_OK */
esp_err_t chimera_settings_load(chimera_settings_t *s);

/* 调用方负责校验字段合法性 */
esp_err_t chimera_settings_save(const chimera_settings_t *s);

#ifdef __cplusplus
}
#endif
