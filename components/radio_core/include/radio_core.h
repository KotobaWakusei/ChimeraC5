#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    RADIO_BAND_2G = 0,
    RADIO_BAND_5G = 1,
} radio_band_t;

typedef enum {
    RADIO_AP_AUTH_OPEN = 0,
    RADIO_AP_AUTH_WPA2_PSK,
    RADIO_AP_AUTH_WPA2_WPA3_PSK,  /* WPA2/WPA3 过渡模式，兼容性最好 */
    RADIO_AP_AUTH_WPA3_PSK,       /* WPA3-Personal (SAE)，强制 PMF */
} radio_ap_auth_t;

const char *radio_core_ap_auth_name(radio_ap_auth_t auth);
bool radio_core_ap_auth_from_name(const char *name, radio_ap_auth_t *out);

/*
 * 双频射频核心（M1）：
 *  - 初始化 esp_netif / esp_event / esp_wifi（STA 模式，配置存 RAM）
 *  - 用 esp_wifi_set_band_mode() 在 2.4G-only / 5G-only 之间切换
 *    （ESP-IDF 5.5：band mode = AUTO 时 esp_wifi_scan_get_ap_records() 不可用，
 *      所以扫描按 band 分两轮进行）
 *  - 记录当前 band / channel，供调度器与工具读取
 */
esp_err_t radio_core_init(void);
bool radio_core_is_ready(void);

/*
 * 启动 SoftAP（与 STA 共存，WIFI_MODE_APSTA），用于 WebUI 等本地访问。
 *  - channel 必须为 2.4G 信道（1-14）；若当前在 5G 波段会先切回 2.4G
 *  - auth 选择加密方式：
 *      RADIO_AP_AUTH_OPEN          开放网络（无密码）
 *      RADIO_AP_AUTH_WPA2_PSK      WPA2-PSK
 *      RADIO_AP_AUTH_WPA2_WPA3_PSK WPA2/WPA3-Personal 过渡模式（PMF 可选）
 *      RADIO_AP_AUTH_WPA3_PSK      WPA3-Personal / SAE（强制 PMF + H2E）
 *    WPA2/WPA3 系列要求 password 长度 8-63；密码不合规时回退到 OPEN
 *  - max_conn 为最大接入客户端数（1-4，越界按 2 处理）
 *  - hidden 为 true 时不广播 SSID（隐藏热点）
 */
esp_err_t radio_core_start_ap(const char *ssid, const char *password, uint8_t channel,
                              radio_ap_auth_t auth, uint8_t max_conn, bool hidden);

esp_err_t radio_core_set_band(radio_band_t band);
esp_err_t radio_core_set_channel(uint8_t channel);

/*
 * 最大性能调优（radio_core_init 结束后调用）：
 *  - 关闭 Wi-Fi 省电（WIFI_PS_NONE），保证接收实时性/吞吐最大
 *  - 发射功率设为芯片允许最大档（esp_wifi_set_max_tx_power 84 = 20 dBm）
 */
void radio_core_tune_max_perf(void);
int radio_core_get_tx_power_dbm(void);

/*
 * 按 NVS 当前设置恢复默认 SoftAP（SSID/密码/加密/信道/隐藏，并切回 2.4G）。
 * v0.7.0：若 AP 配置未被其他工具改动且只是 band/信道被切走，走快速路径
 * （只切 band/信道，不重设 AP 配置，客户端重连更快）。
 */
esp_err_t radio_core_restore_default_ap(void);
uint8_t radio_core_get_ap_channel(void);

radio_band_t radio_core_get_band(void);
uint8_t radio_core_get_channel(void);

bool radio_core_channel_valid(radio_band_t band, uint8_t channel);
const char *radio_core_band_name(radio_band_t band);

#ifdef __cplusplus
}
#endif
