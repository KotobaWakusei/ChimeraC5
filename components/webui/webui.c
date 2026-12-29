#include "webui.h"

#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_chip_info.h"
#include "esp_err.h"
#include "esp_http_server.h"
#include "esp_idf_version.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#include "chimera_settings.h"
#include "chimera_tool.h"
#include "chimera_version.h"
#include "mod_ble_scan.h"
#include "mod_scan.h"
#include "radio_core.h"
#include "sysmon.h"

static const char *TAG = "webui";
static httpd_handle_t s_server = NULL;
static char s_ap_ssid[33];
static char s_ap_auth_name[16];

/* 由 EMBED_FILES 生成的符号（IDF 5.5 不带 www_ 前缀） */
extern const char _binary_index_html_start[];
extern const char _binary_index_html_end[];
extern const char _binary_style_css_start[];
extern const char _binary_style_css_end[];
extern const char _binary_app_js_start[];
extern const char _binary_app_js_end[];

/* ---------------- 通用小工具 ---------------- */

/* 按 JSON 字符串规则转义（输出缓冲区需 >= 输入长度 * 6 + 1） */
static void json_escape(const char *in, char *out, size_t out_len)
{
    size_t o = 0;
    for (size_t i = 0; in[i] != '\0' && o + 7 < out_len; i++) {
        unsigned char c = (unsigned char)in[i];
        if (c == '"' || c == '\\') {
            out[o++] = '\\';
            out[o++] = (char)c;
        } else if (c < 0x20 || c == 0x7f) {
            o += (size_t)snprintf(out + o, out_len - o, "\\u%04x", c);
        } else {
            out[o++] = (char)c;
        }
    }
    out[o] = '\0';
}

static void copy_str(char *dst, size_t dst_size, const char *src)
{
    size_t n = strnlen(src, dst_size - 1);
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static bool valid_ascii(const char *s, bool allow_empty)
{
    if (s[0] == '\0') {
        return allow_empty;
    }
    for (const char *p = s; *p != '\0'; p++) {
        unsigned char c = (unsigned char)*p;
        if (c < 0x20 || c > 0x7e || c == '"' || c == '\\') {
            return false;
        }
    }
    return true;
}

static int hexval(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* 从 application/x-www-form-urlencoded 的 body 中取 key 对应的值（URL 解码） */
static bool form_get(const char *body, const char *key, char *out, size_t out_len)
{
    size_t klen = strlen(key);
    const char *p = body;

    while (p != NULL && *p != '\0') {
        const char *end = strchr(p, '&');
        size_t seg_len = (end != NULL) ? (size_t)(end - p) : strlen(p);
        if (seg_len > klen && strncmp(p, key, klen) == 0 && p[klen] == '=') {
            const char *v = p + klen + 1;
            size_t vlen = seg_len - klen - 1;
            size_t o = 0;
            for (size_t i = 0; i < vlen && o + 1 < out_len; i++) {
                char c = v[i];
                if (c == '+') {
                    out[o++] = ' ';
                } else if (c == '%' && i + 2 < vlen) {
                    int hi = hexval(v[i + 1]);
                    int lo = hexval(v[i + 2]);
                    if (hi >= 0 && lo >= 0) {
                        out[o++] = (char)((hi << 4) | lo);
                        i += 2;
                    } else {
                        out[o++] = c;
                    }
                } else {
                    out[o++] = c;
                }
            }
            out[o] = '\0';
            return true;
        }
        p = (end != NULL) ? end + 1 : NULL;
    }
    return false;
}

/* 把整个请求体读进 buf（含结尾 NUL）；失败或超长返回负值 */
static int read_body(httpd_req_t *req, char *buf, size_t buf_size)
{
    if (req->content_len >= buf_size) {
        return -1;
    }
    size_t total = 0;
    while (total < req->content_len) {
        int r = httpd_req_recv(req, buf + total, req->content_len - total);
        if (r == HTTPD_SOCK_ERR_TIMEOUT) {
            continue;
        }
        if (r <= 0) {
            return -2;
        }
        total += (size_t)r;
    }
    buf[total] = '\0';
    return (int)total;
}

static void drain_body(httpd_req_t *req)
{
    char drain[64];
    size_t left = req->content_len;
    while (left > 0) {
        int r = httpd_req_recv(req, drain, left < sizeof(drain) ? left : sizeof(drain));
        if (r <= 0) {
            break;
        }
        left -= (size_t)r;
    }
}

/* ---------------- 分块 JSON 写出器（聚合成大块再发，减少 chunk 调用） ---------------- */

typedef struct {
    httpd_req_t *req;
    char buf[768];
    size_t len;
} cw_t;

static void cw_flush(cw_t *w)
{
    if (w->len > 0) {
        httpd_resp_send_chunk(w->req, w->buf, w->len);
        w->len = 0;
    }
}

static void cw_append(cw_t *w, const char *s, size_t n)
{
    if (n >= sizeof(w->buf)) {
        cw_flush(w);
        httpd_resp_send_chunk(w->req, s, n);
        return;
    }
    if (w->len + n > sizeof(w->buf) - 1) {
        cw_flush(w);
    }
    memcpy(w->buf + w->len, s, n);
    w->len += n;
}

static void cw_printf(cw_t *w, const char *fmt, ...)
{
    char tmp[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (n <= 0) {
        return;
    }
    if ((size_t)n >= sizeof(tmp)) {
        n = (int)(sizeof(tmp) - 1);
    }
    cw_append(w, tmp, (size_t)n);
}

static void cw_begin(cw_t *w, httpd_req_t *req, const char *type)
{
    w->req = req;
    w->len = 0;
    httpd_resp_set_type(req, type);
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
}

static void cw_end_json(cw_t *w)
{
    cw_printf(w, "}");
    cw_flush(w);
    httpd_resp_send_chunk(w->req, NULL, 0);
}

/* ---------------- 静态页面 ---------------- */

static esp_err_t serve_embedded(httpd_req_t *req, const char *start, const char *end,
                                const char *type, const char *cache_ctl)
{
    httpd_resp_set_type(req, type);
    httpd_resp_set_hdr(req, "Cache-Control", cache_ctl);
    return httpd_resp_send(req, start, (ssize_t)(end - start));
}

static esp_err_t index_get(httpd_req_t *req)
{
    /* HTML 每次取最新（里面有 ?v= 版本号），CSS/JS 走长缓存 */
    return serve_embedded(req, _binary_index_html_start, _binary_index_html_end,
                          "text/html; charset=utf-8", "no-cache");
}

static esp_err_t css_get(httpd_req_t *req)
{
    return serve_embedded(req, _binary_style_css_start, _binary_style_css_end,
                          "text/css; charset=utf-8", "public, max-age=3600");
}

static esp_err_t js_get(httpd_req_t *req)
{
    return serve_embedded(req, _binary_app_js_start, _binary_app_js_end,
                          "application/javascript; charset=utf-8", "public, max-age=3600");
}

static esp_err_t favicon_get(httpd_req_t *req)
{
    httpd_resp_set_status(req, "204 No Content");
    return httpd_resp_send(req, NULL, 0);
}

/* ---------------- 系统状态 API（顶部状态栏：CPU / 内存） ---------------- */

static esp_err_t sysinfo_get(httpd_req_t *req)
{
    sysmon_info_t m;
    sysmon_get(&m);
    char buf[320];
    int n = snprintf(buf, sizeof(buf),
                     "{\"cpu\":%u,\"mem_used\":%u,\"mem_total\":%lu,\"mem_free\":%lu,"
                     "\"heap_free\":%lu,\"heap_min\":%lu,\"largest\":%lu,"
                     "\"uptime\":%lu,\"tasks\":%u}",
                     (unsigned)m.cpu_pct, (unsigned)m.mem_used_pct,
                     (unsigned long)m.mem_total, (unsigned long)m.mem_free,
                     (unsigned long)m.heap_free, (unsigned long)m.heap_min,
                     (unsigned long)m.largest_block, (unsigned long)m.uptime_s,
                     (unsigned)m.task_count);
    if (n <= 0 || n >= (int)sizeof(buf)) {
        return httpd_resp_send_500(req);
    }
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, buf, n);
}

/* ---------------- Wi-Fi 扫描 API ---------------- */

static esp_err_t results_get(httpd_req_t *req)
{
    cw_t w;
    cw_begin(&w, req, "application/json");

    int count = mod_scan_result_count();
    cw_printf(&w, "{\"running\":%s,\"done\":%s,\"count\":%d,\"aps\":[",
              mod_scan_is_running() ? "true" : "false",
              mod_scan_is_done() ? "true" : "false", count);

    const mod_scan_result_t *rs = mod_scan_results();
    for (int i = 0; i < count; i++) {
        char ssid[33 * 6 + 1];
        json_escape(rs[i].ssid, ssid, sizeof(ssid));
        cw_printf(&w, "%s{\"band\":\"%s\",\"ch\":%u,"
                      "\"bssid\":\"%02x:%02x:%02x:%02x:%02x:%02x\","
                      "\"ssid\":\"%s\",\"rssi\":%d,\"auth\":\"%s\","
                      "\"wpa3\":%s,\"owe\":%s}",
                  (i > 0) ? "," : "",
                  rs[i].band ? "5g" : "2.4g",
                  (unsigned)rs[i].channel,
                  rs[i].bssid[0], rs[i].bssid[1], rs[i].bssid[2],
                  rs[i].bssid[3], rs[i].bssid[4], rs[i].bssid[5],
                  ssid, (int)rs[i].rssi, mod_scan_auth_name(rs[i].authmode),
                  mod_scan_auth_is_wpa3(rs[i].authmode) ? "true" : "false",
                  mod_scan_auth_is_owe(rs[i].authmode) ? "true" : "false");
    }

    cw_end_json(&w);
    return ESP_OK;
}

/* 触发一个非阻塞工具（等价的串口命令：run <tool>） */
static esp_err_t tool_start(httpd_req_t *req, const char *tool_name)
{
    drain_body(req);

    const chimera_tool_t *tool = chimera_tool_find(tool_name);
    esp_err_t err = (tool != NULL && tool->run != NULL) ? tool->run(0, NULL) : ESP_ERR_NOT_FOUND;

    httpd_resp_set_type(req, "application/json");
    if (err == ESP_OK) {
        return httpd_resp_sendstr(req, "{\"ok\":true}");
    }
    if (err == ESP_ERR_INVALID_STATE) {
        httpd_resp_set_status(req, "409 Conflict");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"err\":\"already running\"}");
    }
    if (err == ESP_ERR_NOT_FOUND) {
        httpd_resp_set_status(req, "404 Not Found");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"err\":\"no such tool\"}");
    }
    httpd_resp_set_status(req, "500 Internal Server Error");
    return httpd_resp_sendstr(req, "{\"ok\":false,\"err\":\"start failed\"}");
}

static esp_err_t tool_stop(httpd_req_t *req, const char *tool_name)
{
    drain_body(req);

    const chimera_tool_t *tool = chimera_tool_find(tool_name);
    esp_err_t err = (tool != NULL && tool->stop != NULL) ? tool->stop() : ESP_ERR_NOT_FOUND;

    httpd_resp_set_type(req, "application/json");
    if (err == ESP_OK) {
        return httpd_resp_sendstr(req, "{\"ok\":true}");
    }
    httpd_resp_set_status(req, "500 Internal Server Error");
    return httpd_resp_sendstr(req, "{\"ok\":false,\"err\":\"stop failed\"}");
}

static esp_err_t scan_post(httpd_req_t *req)
{
    return tool_start(req, "wifi.scan");
}

static esp_err_t scan_stop_post(httpd_req_t *req)
{
    return tool_stop(req, "wifi.scan");
}

/* ---------------- BLE 扫描 API ---------------- */

static esp_err_t ble_results_get(httpd_req_t *req)
{
    cw_t w;
    cw_begin(&w, req, "application/json");

    int count = mod_ble_result_count();
    cw_printf(&w, "{\"running\":%s,\"done\":%s,\"count\":%d,\"devs\":[",
              mod_ble_is_running() ? "true" : "false",
              mod_ble_is_done() ? "true" : "false", count);

    const mod_ble_result_t *rs = mod_ble_results();
    for (int i = 0; i < count; i++) {
        char name[33 * 6 + 1];
        json_escape(rs[i].name, name, sizeof(name));
        cw_printf(&w, "%s{\"addr\":\"%02x:%02x:%02x:%02x:%02x:%02x\","
                      "\"type\":%u,\"rssi\":%d,\"name\":\"%s\"}",
                  (i > 0) ? "," : "",
                  rs[i].addr[5], rs[i].addr[4], rs[i].addr[3],
                  rs[i].addr[2], rs[i].addr[1], rs[i].addr[0],
                  (unsigned)rs[i].addr_type, (int)rs[i].rssi, name);
    }

    cw_end_json(&w);
    return ESP_OK;
}

static esp_err_t ble_scan_post(httpd_req_t *req)
{
    return tool_start(req, "ble.scan");
}

static esp_err_t ble_stop_post(httpd_req_t *req)
{
    return tool_stop(req, "ble.scan");
}

/* ---------------- 设置 API（NVS 持久化） ---------------- */

static esp_err_t settings_get(httpd_req_t *req)
{
    chimera_settings_t cfg;
    chimera_settings_load(&cfg);

    char ssid_esc[33 * 6 + 1];
    char pass_esc[65 * 6 + 1];
    char active_esc[33 * 6 + 1];
    json_escape(cfg.ap_ssid, ssid_esc, sizeof(ssid_esc));
    json_escape(cfg.ap_pass, pass_esc, sizeof(pass_esc));
    json_escape(s_ap_ssid, active_esc, sizeof(active_esc));

    char buf[1536];
    int n = snprintf(buf, sizeof(buf),
                     "{\"ap_ssid\":\"%s\",\"ap_pass\":\"%s\",\"ap_auth\":\"%s\","
                     "\"ap_channel\":%u,\"ap_max_conn\":%u,\"ap_hidden\":%u,"
                     "\"scan_active\":%u,\"scan_show_hidden\":%u,"
                     "\"scan_min_ms\":%u,\"scan_max_ms\":%u,"
                     "\"ble_scan_sec\":%u,\"ui_lang\":\"%s\",\"ui_refresh_ms\":%u,"
                     "\"active_ap_ssid\":\"%s\",\"active_ap_auth\":\"%s\"}",
                     ssid_esc, pass_esc, cfg.ap_auth,
                     (unsigned)cfg.ap_channel, (unsigned)cfg.ap_max_conn, (unsigned)cfg.ap_hidden,
                     (unsigned)cfg.scan_active, (unsigned)cfg.scan_show_hidden,
                     (unsigned)cfg.scan_min_ms, (unsigned)cfg.scan_max_ms,
                     (unsigned)cfg.ble_scan_sec, cfg.ui_lang, (unsigned)cfg.ui_refresh_ms,
                     active_esc, s_ap_auth_name);
    if (n <= 0 || n >= (int)sizeof(buf)) {
        return httpd_resp_send_500(req);
    }
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, buf, n);
}

typedef enum { F_U8, F_U16, F_BOOL } field_type_t;

/* 查找并校验整数字段；字段不存在返回 NULL，合法则写入 dst，非法返回 key */
static const char *apply_num(const char *body, const char *key, long min, long max,
                             field_type_t type, void *dst)
{
    char val[32];
    if (!form_get(body, key, val, sizeof(val))) {
        return NULL;
    }
    char *end = NULL;
    long v = strtol(val, &end, 10);
    if (val[0] == '\0' || end == val || *end != '\0' || v < min || v > max) {
        return key;
    }
    if (type == F_U8) {
        *(uint8_t *)dst = (uint8_t)v;
    } else if (type == F_U16) {
        *(uint16_t *)dst = (uint16_t)v;
    } else {
        *(uint8_t *)dst = (v != 0) ? 1 : 0;
    }
    return NULL;
}

static esp_err_t settings_post(httpd_req_t *req)
{
    char body[512];
    int r = read_body(req, body, sizeof(body));
    httpd_resp_set_type(req, "application/json");

    if (r == -1) {
        httpd_resp_set_status(req, "413 Payload Too Large");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"err\":\"body too large\"}");
    }
    if (r < 0) {
        httpd_resp_set_status(req, "400 Bad Request");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"err\":\"recv failed\"}");
    }

    chimera_settings_t cfg;
    chimera_settings_load(&cfg);

    const char *bad = NULL;
    char val[96];

    if (form_get(body, "ap_ssid", val, sizeof(val))) {
        if (strlen(val) > 31 || !valid_ascii(val, true)) {
            bad = "ap_ssid";
        } else {
            copy_str(cfg.ap_ssid, sizeof(cfg.ap_ssid), val);
        }
    }
    if (bad == NULL && form_get(body, "ap_pass", val, sizeof(val))) {
        size_t l = strlen(val);
        if (l < 8 || l > 63 || !valid_ascii(val, false)) {
            bad = "ap_pass";
        } else {
            copy_str(cfg.ap_pass, sizeof(cfg.ap_pass), val);
        }
    }
    if (bad == NULL && form_get(body, "ap_auth", val, sizeof(val))) {
        radio_ap_auth_t auth;
        if (!radio_core_ap_auth_from_name(val, &auth)) {
            bad = "ap_auth";
        } else {
            copy_str(cfg.ap_auth, sizeof(cfg.ap_auth), radio_core_ap_auth_name(auth));
        }
    }
    if (bad == NULL && form_get(body, "ui_lang", val, sizeof(val))) {
        if (strcmp(val, "zh") != 0 && strcmp(val, "en") != 0 && strcmp(val, "ja") != 0) {
            bad = "ui_lang";
        } else {
            copy_str(cfg.ui_lang, sizeof(cfg.ui_lang), val);
        }
    }

    if (bad == NULL) bad = apply_num(body, "ap_channel", 1, 13, F_U8, &cfg.ap_channel);
    if (bad == NULL) bad = apply_num(body, "ap_max_conn", 1, 4, F_U8, &cfg.ap_max_conn);
    if (bad == NULL) bad = apply_num(body, "ap_hidden", 0, 1, F_BOOL, &cfg.ap_hidden);
    if (bad == NULL) bad = apply_num(body, "scan_active", 0, 1, F_BOOL, &cfg.scan_active);
    if (bad == NULL) bad = apply_num(body, "scan_show_hidden", 0, 1, F_BOOL, &cfg.scan_show_hidden);
    if (bad == NULL) bad = apply_num(body, "scan_min_ms", 20, 500, F_U16, &cfg.scan_min_ms);
    if (bad == NULL) bad = apply_num(body, "scan_max_ms", 40, 1000, F_U16, &cfg.scan_max_ms);
    if (bad == NULL) bad = apply_num(body, "ble_scan_sec", 2, 60, F_U16, &cfg.ble_scan_sec);
    if (bad == NULL) bad = apply_num(body, "ui_refresh_ms", 500, 5000, F_U16, &cfg.ui_refresh_ms);

    if (bad == NULL && cfg.scan_max_ms < cfg.scan_min_ms) {
        bad = "scan_max_ms<scan_min_ms";
    }
    if (bad != NULL) {
        char resp[128];
        snprintf(resp, sizeof(resp), "{\"ok\":false,\"err\":\"invalid: %s\"}", bad);
        httpd_resp_set_status(req, "400 Bad Request");
        return httpd_resp_sendstr(req, resp);
    }

    esp_err_t err = chimera_settings_save(&cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "save settings failed: %s", esp_err_to_name(err));
        httpd_resp_set_status(req, "500 Internal Server Error");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"err\":\"nvs save failed\"}");
    }
    return httpd_resp_sendstr(req, "{\"ok\":true,\"reboot_required\":true}");
}

static esp_err_t settings_reset_post(httpd_req_t *req)
{
    drain_body(req);
    chimera_settings_t cfg;
    chimera_settings_defaults(&cfg);

    httpd_resp_set_type(req, "application/json");
    esp_err_t err = chimera_settings_save(&cfg);
    if (err != ESP_OK) {
        httpd_resp_set_status(req, "500 Internal Server Error");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"err\":\"nvs save failed\"}");
    }
    return httpd_resp_sendstr(req, "{\"ok\":true,\"reboot_required\":true}");
}

/* ---------------- 设备信息 / 重启 ---------------- */

static esp_err_t info_get(httpd_req_t *req)
{
    uint8_t sta_mac[6] = {0};
    uint8_t ap_mac[6] = {0};
    esp_wifi_get_mac(WIFI_IF_STA, sta_mac);
    esp_wifi_get_mac(WIFI_IF_AP, ap_mac);
    esp_chip_info_t chip;
    esp_chip_info(&chip);
    sysmon_info_t m;
    sysmon_get(&m);
    char active_esc[33 * 6 + 1];
    json_escape(s_ap_ssid, active_esc, sizeof(active_esc));

    cw_t w;
    cw_begin(&w, req, "application/json");

    cw_printf(&w, "{\"name\":\"ChimeraC5\",\"version\":\"%s\",\"target\":\"%s\",\"idf\":\"%s\",",
              CHIMERA_VERSION_FULL, CONFIG_IDF_TARGET, esp_get_idf_version());
    cw_printf(&w, "\"chip_rev\":%u,\"cores\":%u,\"mac\":\"%02x:%02x:%02x:%02x:%02x:%02x\","
                  "\"ap_mac\":\"%02x:%02x:%02x:%02x:%02x:%02x\","
                  "\"ap_ssid\":\"%s\",\"ap_auth\":\"%s\",",
              (unsigned)chip.revision, (unsigned)chip.cores,
              sta_mac[0], sta_mac[1], sta_mac[2], sta_mac[3], sta_mac[4], sta_mac[5],
              ap_mac[0], ap_mac[1], ap_mac[2], ap_mac[3], ap_mac[4], ap_mac[5],
              active_esc, s_ap_auth_name);
    cw_printf(&w, "\"free_heap\":%lu,\"min_heap\":%lu,\"largest\":%lu,"
                  "\"tasks\":%u,\"uptime\":%lu,\"tools\":[",
              (unsigned long)m.heap_free, (unsigned long)m.heap_min,
              (unsigned long)m.largest_block, (unsigned)m.task_count,
              (unsigned long)m.uptime_s);

    int count = chimera_tool_count();
    bool first = true;
    for (int i = 0; i < count; i++) {
        const chimera_tool_t *t = chimera_tool_get(i);
        if (t == NULL) {
            continue;
        }
        char summary[256];
        json_escape(t->summary, summary, sizeof(summary));
        cw_printf(&w, "%s{\"name\":\"%s\",\"summary\":\"%s\",\"category\":%d,\"caps\":%u}",
                  first ? "" : ",", t->name, summary,
                  (int)t->category, (unsigned)t->caps);
        first = false;
    }

    cw_printf(&w, "]}");
    cw_flush(&w);
    httpd_resp_send_chunk(w.req, NULL, 0);
    return ESP_OK;
}

static esp_err_t reboot_post(httpd_req_t *req)
{
    drain_body(req);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_sendstr(req, "{\"ok\":true}");
    /* 给 HTTP 响应留出发送时间，然后重启 */
    vTaskDelay(pdMS_TO_TICKS(300));
    esp_restart();
    return ESP_OK;
}

/* ---------------- 启动 ---------------- */

esp_err_t webui_start(void)
{
    if (s_server != NULL) {
        return ESP_OK;
    }

    esp_err_t err = radio_core_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "radio_core_init failed: %s", esp_err_to_name(err));
        return err;
    }

    (void)sysmon_start();

    chimera_settings_t cfg;
    chimera_settings_load(&cfg);

    uint8_t mac[6] = {0};
    esp_wifi_get_mac(WIFI_IF_STA, mac);
    char auto_ssid[24];
    snprintf(auto_ssid, sizeof(auto_ssid), "ChimeraC5-%02X%02X", mac[4], mac[5]);

    const char *ssid = (cfg.ap_ssid[0] != '\0') ? cfg.ap_ssid : auto_ssid;
    copy_str(s_ap_ssid, sizeof(s_ap_ssid), ssid);

    radio_ap_auth_t ap_auth = RADIO_AP_AUTH_WPA2_WPA3_PSK;
    (void)radio_core_ap_auth_from_name(cfg.ap_auth, &ap_auth);
    copy_str(s_ap_auth_name, sizeof(s_ap_auth_name), radio_core_ap_auth_name(ap_auth));

    err = radio_core_start_ap(ssid, cfg.ap_pass, cfg.ap_channel, ap_auth,
                              cfg.ap_max_conn, cfg.ap_hidden != 0);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "start softap failed: %s", esp_err_to_name(err));
        return err;
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.max_uri_handlers = 20;
    config.stack_size = 10240;
    config.lru_purge_enable = true;

    err = httpd_start(&s_server, &config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "httpd_start failed: %s", esp_err_to_name(err));
        s_server = NULL;
        return err;
    }

    static const httpd_uri_t uris[] = {
        { .uri = "/",                   .method = HTTP_GET,  .handler = index_get },
        { .uri = "/style.css",          .method = HTTP_GET,  .handler = css_get },
        { .uri = "/app.js",             .method = HTTP_GET,  .handler = js_get },
        { .uri = "/favicon.ico",        .method = HTTP_GET,  .handler = favicon_get },
        { .uri = "/api/sysinfo",        .method = HTTP_GET,  .handler = sysinfo_get },
        { .uri = "/api/results",        .method = HTTP_GET,  .handler = results_get },
        { .uri = "/api/scan",           .method = HTTP_POST, .handler = scan_post },
        { .uri = "/api/scan/stop",      .method = HTTP_POST, .handler = scan_stop_post },
        { .uri = "/api/ble/results",    .method = HTTP_GET,  .handler = ble_results_get },
        { .uri = "/api/ble/scan",       .method = HTTP_POST, .handler = ble_scan_post },
        { .uri = "/api/ble/stop",       .method = HTTP_POST, .handler = ble_stop_post },
        { .uri = "/api/settings",       .method = HTTP_GET,  .handler = settings_get },
        { .uri = "/api/settings",       .method = HTTP_POST, .handler = settings_post },
        { .uri = "/api/settings/reset", .method = HTTP_POST, .handler = settings_reset_post },
        { .uri = "/api/info",           .method = HTTP_GET,  .handler = info_get },
        { .uri = "/api/reboot",         .method = HTTP_POST, .handler = reboot_post },
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) {
        httpd_register_uri_handler(s_server, &uris[i]);
    }

    ESP_LOGI(TAG, "WebUI ready: join Wi-Fi \"%s\" (auth %s, pass %s), open http://192.168.4.1/",
             s_ap_ssid, s_ap_auth_name, cfg.ap_pass);
    printf("WebUI: 连接 Wi-Fi \"%s\"（加密 %s，密码 %s）后访问 http://192.168.4.1/\n",
           s_ap_ssid, s_ap_auth_name, cfg.ap_pass);
    return ESP_OK;
}