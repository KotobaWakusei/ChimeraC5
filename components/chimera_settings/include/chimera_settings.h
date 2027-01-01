#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * 持久化设置（NVS namespace "chimera"），仿 Deauther 的 settings 页：
 * 保存后掉电不丢，重启生效（UI 语言 / 刷新间隔保存后立即生效）。
 * 所有字段在 load 时都会做范围校验，不合法的字段回退默认值。
 */
typedef struct {
    /* --- SoftAP 热点 --- */
    char     ap_ssid[33];      /* 空字符串 = 自动使用 "ChimeraC5-<MAC 后两字节>" */
    char     ap_pass[65];      /* 8-63 字符，WPA2 / WPA2+WPA3 / WPA3-PSK */
    char     ap_auth[16];      /* open / wpa2 / wpa2_wpa3 / wpa3 */
    uint8_t  ap_channel;       /* 1-13 */
    uint8_t  ap_max_conn;      /* 1-4，默认 2 */
    uint8_t  ap_hidden;        /* 0/1，隐藏 SSID */

    /* --- Wi-Fi 扫描 --- */
    uint8_t  scan_active;      /* 1=主动扫描（发 Probe Request），0=被动监听 */
    uint8_t  scan_show_hidden; /* 0/1，扫描时是否报告隐藏 SSID */
    uint16_t scan_min_ms;      /* 每信道最短驻留（ms），20-500 */
    uint16_t scan_max_ms;      /* 每信道最长驻留（ms），40-1000，且 >= scan_min_ms */

    /* --- BLE 扫描 --- */
    uint16_t ble_scan_sec;     /* BLE 被动扫描时长（秒），2-60 */

    /* --- 主动测试参数（v0.7.0 新增，仅授权网络） --- */
    uint8_t  deauth_burst;        /* 每轮 Deauth 帧数，1-32，默认 4 */
    uint16_t deauth_interval_ms;  /* 每轮间隔，10-2000 ms，默认 20 */
    uint8_t  deauth_reason;       /* Deauth reason code，1-127，默认 7 */
    uint8_t  deauth_rot;          /* 1=每帧轮换 reason(1/3/6/7/8)，0=固定用 deauth_reason，默认 0 */
    uint8_t  beacon_rsn;          /* Beacon 伪 AP 是否伪装 WPA2-PSK(带 RSN IE)，1=是(默认)，0=开放 */
    uint16_t beacon_interval_ms;  /* Beacon 泛洪默认间隔，10-1000 ms，默认 50 */
    uint16_t ble_spam_ms;         /* BLE 刷屏/广播间隔，10-1000 ms，默认 100 */
    uint8_t  led_bright;          /* 板载 LED 亮度，0-100%，默认 35（保存后立即生效） */
    uint8_t  boot_scan;           /* 1=开机自动扫描 Wi-Fi+BLE（默认），0=关闭 */
    uint8_t  thermal_throttle;    /* 热降速阈值 °C，20-100，默认 80（重启后生效） */
    uint8_t  thermal_stop;        /* 过热中止阈值 °C，21-110，默认 90，须 > thermal_throttle */

    /* --- WebUI 界面 --- */
    char     ui_lang[8];       /* zh / en / ja，默认 zh */
    uint16_t ui_refresh_ms;    /* 页面轮询刷新间隔（ms），500-5000 */
} chimera_settings_t;

void chimera_settings_defaults(chimera_settings_t *s);

/* 读取失败（首次启动/校验不过）时回填默认值并返回 ESP_OK */
esp_err_t chimera_settings_load(chimera_settings_t *s);

/* 调用方负责校验字段合法性 */
esp_err_t chimera_settings_save(const chimera_settings_t *s);

#ifdef __cplusplus
}
#endif
