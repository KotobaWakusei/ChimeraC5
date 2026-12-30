#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "chimera_tool.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

extern const chimera_tool_t chimera_tool_wifi_probeflood;

/*
 * 主动测试工具 wifi.probeflood（v0.7.0）：Probe Request 泛洪。
 * 每帧用随机源 MAC 发送携带随机/预设 SSID 的 Probe Request，刷满 AP 的探测记录。
 * mode: 0 = 随机 SSID，1 = 预设 SSID 列表
 * 仅限授权网络；CHIMERA_CAP_ACTIVE 授权闸门保护。
 */
typedef struct {
    bool     running;
    bool     done;
    uint32_t sent;
    uint32_t failed;
    uint8_t  channel;
    uint8_t  mode;
    uint16_t interval_ms;
    uint16_t secs;
} mod_probeflood_status_t;

void mod_probeflood_configure(uint8_t channel, uint8_t mode, uint16_t interval_ms, uint16_t secs);
esp_err_t mod_probeflood_stop(void);
void mod_probeflood_get_status(mod_probeflood_status_t *out);

#ifdef __cplusplus
}
#endif
