#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * 全局射频占用锁：同一时间只允许一个占用射频的任务（扫描 / 主动测试 / 监听）。
 * 单核 ESP32-C5，用 portMUX 临界区保护，claim 成功返回 true。
 */
bool chimera_radio_claim(const char *owner);
void chimera_radio_release(const char *owner);
const char *chimera_radio_owner(void);

#ifdef __cplusplus
}
#endif