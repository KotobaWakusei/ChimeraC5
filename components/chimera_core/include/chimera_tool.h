#pragma once

#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 能力位：前端和调度器据此判断某个工具在当前板子上能否运行 */
#define CHIMERA_CAP_WIFI_2G (1u << 0)
#define CHIMERA_CAP_WIFI_5G (1u << 1)
#define CHIMERA_CAP_BLE     (1u << 2)
#define CHIMERA_CAP_802154  (1u << 3)
#define CHIMERA_CAP_ACTIVE  (1u << 4) /* 会主动发帧，执行前必须显式授权 */
#define CHIMERA_CAP_STORAGE (1u << 5)
#define CHIMERA_CAP_GPS     (1u << 6)

typedef enum {
    CHIMERA_CAT_WIFI = 0,
    CHIMERA_CAT_BLE,
    CHIMERA_CAT_RF,
    CHIMERA_CAT_DETECT,
    CHIMERA_CAT_WARDRIVE,
    CHIMERA_CAT_SYSTEM,
} chimera_cat_t;

/*
 * 所有功能模块（wifi.scan / wifi.deauth / wardrive / detect.deauth ...）
 * 都实现这个接口，并以 const chimera_tool_t 的形式链接进固件。
 * 是否编入固件由 Kconfig / board profile 决定（M1 起接入 sdkconfig）。
 */
typedef struct chimera_tool {
    const char *name;    /* 例如 "wifi.scan" */
    const char *summary; /* 一行中文说明 */
    chimera_cat_t category;
    uint32_t caps;

    esp_err_t (*init)(void);
    esp_err_t (*run)(int argc, char **argv); /* 启动一次任务（非阻塞） */
    esp_err_t (*stop)(void);
    esp_err_t (*status)(char *out, size_t out_len);
    void (*deinit)(void);
} chimera_tool_t;

esp_err_t chimera_tool_register(const chimera_tool_t *tool);
const chimera_tool_t *chimera_tool_find(const char *name);
int chimera_tool_count(void);
const chimera_tool_t *chimera_tool_get(int index);

#ifdef __cplusplus
}
#endif
