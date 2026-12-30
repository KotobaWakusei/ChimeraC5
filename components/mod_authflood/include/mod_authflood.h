#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "chimera_tool.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

extern const chimera_tool_t chimera_tool_wifi_authflood;

/*
 * 主动测试工具 wifi.authflood（v0.7.0）：Authentication 帧泛洪。
 * 用随机客户端 MAC 向目标 AP 连发 Open System 认证请求（0xB0），占用 AP 认证状态表。
 * 仅限授权网络；CHIMERA_CAP_ACTIVE 授权闸门保护。
 */
typedef struct {
    bool     running;
    bool     done;
    uint32_t sent;
    uint32_t failed;
    int8_t   last_err;
    uint8_t  bssid[6];
    uint8_t  channel;
    uint8_t  band;
    uint16_t secs;
} mod_authflood_status_t;

void mod_authflood_configure(const uint8_t bssid[6], uint8_t channel, uint8_t band, uint16_t secs);
/* 伪造客户端 MAC 池大小 1–64（默认 16）：实机发现每帧新随机 MAC 会让 C5 驱动很快进入
 * ESP_ERR_NO_MEM；复用一个小池子可显著减少驱动侧逐 SA 状态分配。CLI: pool=N */
void mod_authflood_set_pool_size(uint8_t n);
esp_err_t mod_authflood_stop(void);
void mod_authflood_get_status(mod_authflood_status_t *out);

#ifdef __cplusplus
}
#endif
