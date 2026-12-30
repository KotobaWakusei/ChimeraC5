#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "chimera_tool.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

extern const chimera_tool_t chimera_tool_ble_ibeacon;
extern const chimera_tool_t chimera_tool_ble_eddystone;
extern const chimera_tool_t chimera_tool_ble_connectflood;
extern const chimera_tool_t chimera_tool_ble_drop;
extern const chimera_tool_t chimera_tool_ble_jammer;

/*
 * 扩展 BLE 主动测试工具（仅限授权测试环境）：
 *  - ble.ibeacon      iBeacon 泛洪：随机 UUID / major / minor 的 iBeacon 广播
 *  - ble.eddystone    Eddystone-URL 泛洪：随机短链接信标广播
 *  - ble.connectflood 可连接广播风暴：模拟常见耳机/手环设备名，接受连接后立即断开
 *  - ble.drop         蓝牙连接打断：自动扫描可连接设备 → 主动连接 → 立即断开，循环往复
 *  - ble.jammer       BLE 广播阻塞：以最小间隔持续输出随机广播，占满 BLE 广播信道
 */
typedef enum {
    MOD_BLE_EXTRA_IBEACON = 0,
    MOD_BLE_EXTRA_EDDYSTONE = 1,
    MOD_BLE_EXTRA_CONNECT = 2,
    MOD_BLE_EXTRA_DROP = 3,
    MOD_BLE_EXTRA_JAMMER = 4,
    MOD_BLE_EXTRA_MODE_COUNT = 5,
} mod_ble_extra_mode_t;

typedef struct {
    bool     running;
    bool     done;
    uint32_t sent;      /* 成功发起的广播次数 */
    uint32_t errors;    /* 广播失败次数 */
    uint32_t events;    /* connectflood：被连接次数 */
    uint16_t secs;      /* 0 = 持续到手动 stop */
} mod_ble_extra_status_t;

void mod_ble_extra_configure(mod_ble_extra_mode_t mode, uint16_t secs);
esp_err_t mod_ble_extra_start(mod_ble_extra_mode_t mode);
esp_err_t mod_ble_extra_stop(void);
void mod_ble_extra_get_status(mod_ble_extra_mode_t mode, mod_ble_extra_status_t *out);

#ifdef __cplusplus
}
#endif
