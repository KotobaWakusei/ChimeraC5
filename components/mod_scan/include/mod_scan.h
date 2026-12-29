#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "chimera_tool.h"

#ifdef __cplusplus
extern "C" {
#endif

extern const chimera_tool_t chimera_tool_wifi_scan;

/* 最近一次扫描结果缓存（供 WebUI 等读取） */
#define MOD_SCAN_MAX_RESULTS 128

typedef struct {
    uint8_t band;      /* 0 = 2.4g, 1 = 5g */
    uint8_t channel;
    int8_t rssi;
    uint8_t authmode;  /* wifi_auth_mode_t */
    uint8_t bssid[6];
    char ssid[33];
} mod_scan_result_t;

bool mod_scan_is_running(void);
bool mod_scan_is_done(void);   /* 最近一次扫描是否已完成（取消也算结束） */
int mod_scan_result_count(void);
const mod_scan_result_t *mod_scan_results(void);
const char *mod_scan_auth_name(int authmode);
bool mod_scan_auth_is_wpa3(int authmode); /* SAE / WPA3-Enterprise / DPP 等 WPA3 系列 */
bool mod_scan_auth_is_owe(int authmode);  /* OWE（Enhanced Open，非 SAE） */

#ifdef __cplusplus
}
#endif
