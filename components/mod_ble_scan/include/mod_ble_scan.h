#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "chimera_tool.h"

#ifdef __cplusplus
extern "C" {
#endif

extern const chimera_tool_t chimera_tool_ble_scan;

/* 最近一次 BLE 被动扫描的结果缓存（供 WebUI 等读取） */
#define MOD_BLE_MAX_RESULTS 64

typedef struct {
    uint8_t addr[6];   /* NimBLE 内部字节序（addr[5] 是显示时的第一个字节） */
    uint8_t addr_type;
    int8_t  rssi;
    bool    has_name;
    char    name[32];
} mod_ble_result_t;

/* 初始化 NimBLE host（幂等；ble.scan / ble.spam 共用） */
esp_err_t mod_ble_ensure_init(void);

bool mod_ble_is_running(void);
bool mod_ble_is_done(void);
int mod_ble_result_count(void);
const mod_ble_result_t *mod_ble_results(void);

#ifdef __cplusplus
}
#endif