#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "chimera_tool.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

extern const chimera_tool_t chimera_tool_wifi_deauth;

/*
 * 主动测试工具 wifi.deauth：向目标 AP 广播/定向发送 802.11 Deauth 管理帧。
 * 仅限你拥有或已获书面授权的网络！由 CHIMERA_CAP_ACTIVE 授权闸门保护。
 */
typedef struct {
    bool     running;
    bool     done;
    uint32_t sent;
    uint32_t failed;
    int8_t   last_err;      /* 最近一次 esp_wifi_80211_tx 返回码（ESP_OK=0） */
    uint8_t  bssid[6];
    uint8_t  client[6];     /* 全 FF = 广播 */
    bool     has_client;
    uint8_t  channel;
    uint8_t  band;          /* 0 = 2.4g, 1 = 5g */
    uint16_t secs;          /* 0 = 持续到手动 stop */
} mod_deauth_status_t;

/* WebUI / 调度器配置目标（run(0,NULL) 时使用） */
void mod_deauth_configure(const uint8_t bssid[6], uint8_t channel, uint8_t band,
                          const uint8_t *client, uint16_t secs);
esp_err_t mod_deauth_stop(void);
void mod_deauth_get_status(mod_deauth_status_t *out);

#ifdef __cplusplus
}
#endif