#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * 板载 LED 状态指示（GPIO27）：
 *   - ESP32-C5-DevKitC-1：WS2812 可寻址 RGB 灯（RMT 驱动）
 *   - Seeed XIAO ESP32-C5：单色 LED，低电平点亮（GPIO 驱动）
 * 类型在 Kconfig 中选择（CHIMERA_LED_TYPE）；默认 WS2812。
 */

typedef enum {
    CHIMERA_LED_AUTO = 0, /* 自动状态指示（默认）：空闲呼吸、扫描/监听/主动任务各有灯效 */
    CHIMERA_LED_OFF,      /* 强制熄灭 */
    CHIMERA_LED_STATIC,   /* 手动固定颜色（chimera_led_set_rgb） */
} chimera_led_mode_t;

/* 初始化 LED 外设并启动灯效任务（失败不致命，返回错误码供日志记录） */
esp_err_t chimera_led_init(void);

void chimera_led_set_mode(chimera_led_mode_t mode);
chimera_led_mode_t chimera_led_get_mode(void);

/* 设置固定颜色（0-255），同时切到 CHIMERA_LED_STATIC 模式；单色灯按是否非零开关 */
void chimera_led_set_rgb(uint8_t r, uint8_t g, uint8_t b);
void chimera_led_get_rgb(uint8_t *r, uint8_t *g, uint8_t *b);

/* 运行时亮度 0-100（对应 NVS 设置 led_bright，默认 35；保存后立即生效） */
void chimera_led_set_brightness(uint8_t pct);
uint8_t chimera_led_get_brightness(void);

/* "ws2812" / "gpio" / "none" */
const char *chimera_led_type(void);

#ifdef __cplusplus
}
#endif
