#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#include "chimera_tool.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

extern const chimera_tool_t chimera_tool_evilportal;

/*
 * 主动测试工具 evilportal（Evil Portal 钓鱼热点，仅授权测试）：
 *  - 临时把 SoftAP 改成开放热点 "Free_WiFi"
 *  - 内置 DNS 服务：任意域名都解析到 192.168.4.1（劫持 Captive Portal 检测）
 *  - 网页页面与提交流程由 webui 提供（mod_evilportal_page_html / submit）
 *  - stop 时恢复进入前的 AP 配置
 */
#define MOD_EVILPORTAL_MAX_CREDS 8

typedef struct {
    char user[33];
    char pass[33];
} mod_evilportal_cred_t;

typedef struct {
    bool     running;
    bool     done;
    uint32_t dns_queries;
    uint32_t http_hits;
    uint32_t cred_count;
} mod_evilportal_status_t;

esp_err_t mod_evilportal_start(void);
esp_err_t mod_evilportal_stop(void);
bool mod_evilportal_is_running(void);
void mod_evilportal_get_status(mod_evilportal_status_t *out);

/* 供 webui 的 /portal 处理器调用 */
const char *mod_evilportal_page_html(void);
const char *mod_evilportal_ok_html(void);
void mod_evilportal_note_http(void);
bool mod_evilportal_submit(const char *user, const char *pass);
int mod_evilportal_cred_count(void);
bool mod_evilportal_get_cred(int index, mod_evilportal_cred_t *out);

#ifdef __cplusplus
}
#endif