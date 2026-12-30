#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 临时硬件探测：轮询 ESP32-C5 可用 GPIO 并打印电平变化（用于确认按键 GPIO）。
 * 秒数 0 表示 60 秒。 */
void chimera_buttons_probe_start(uint32_t secs);

#ifdef __cplusplus
}
#endif
