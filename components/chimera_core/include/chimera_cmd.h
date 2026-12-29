#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 初始化命令总线（打印就绪提示，M1 起还会在此注册串口前端） */
esp_err_t chimera_cmd_bus_init(void);

/* 执行一行命令文本；所有前端（CLI / WebUI / BLE / Link）最终都调用它 */
esp_err_t chimera_cmd_execute(const char *line);

#ifdef __cplusplus
}
#endif
