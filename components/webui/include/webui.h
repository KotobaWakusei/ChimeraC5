#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * 启动 WebUI（最小版）：
 *  - SoftAP SSID: ChimeraC5-XXXX（XXXX 取自 STA MAC 后两字节），密码见 webui.c
 *  - HTTP :80，GET / 页面，GET /api/results 扫描结果 JSON，POST /api/scan 触发双频扫描
 *  - 手机/电脑连接热点后访问 http://192.168.4.1/
 */
esp_err_t webui_start(void);

#ifdef __cplusplus
}
#endif
