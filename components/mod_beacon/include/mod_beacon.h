#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "chimera_tool.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

extern const chimera_tool_t chimera_tool_wifi_beacon;

/*
 * 主动测试工具 wifi.beacon：Beacon 泛洪（伪造大量 SSID 的 Beacon 帧）。
 * mode: 0 = 随机 SSID，1 = 预设 SSID 列表
 */
typedef struct {
    bool     running;
    bool     done;
    uint32_t sent;
    uint32_t failed;
    uint8_t  channel;
uint8_t  mode;
uint8_t  band;       /* 0 = 2.4g, 1 = 5g（由 channel 推断） */
uint16_t interval_ms;
    uint16_t secs;       /* 0 = 持续到手动 stop */
} mod_beacon_status_t;

void mod_beacon_configure(uint8_t channel, uint8_t mode, uint16_t interval_ms, uint16_t secs);
esp_err_t mod_beacon_stop(void);
void mod_beacon_get_status(mod_beacon_status_t *out);

#ifdef __cplusplus
}
#endif
