#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "chimera_tool.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

extern const chimera_tool_t chimera_tool_ble_spam;

/*
 * 主动测试工具 ble.spam：BLE 广播刷屏（模拟主流厂商广播，触发附近设备扫描弹窗）。
 * mode: 0 = 混合轮换，1 = Apple，2 = Android/Google，3 = Samsung，4 = Windows，
 *       5 = AirTag/FindMy 风格，6 = 随机设备名广播
 * 仅限授权测试环境；不同手机系统对广播的展示/弹窗行为不同。
 */
typedef struct {
    bool     running;
    bool     done;
    uint32_t sent;
    uint32_t errors;
    uint8_t  mode;
    uint16_t secs;   /* 0 = 持续到手动 stop */
} mod_ble_spam_status_t;

void mod_ble_spam_configure(uint8_t mode, uint16_t secs);
esp_err_t mod_ble_spam_stop(void);
void mod_ble_spam_get_status(mod_ble_spam_status_t *out);

#ifdef __cplusplus
}
#endif