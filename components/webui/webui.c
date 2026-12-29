#include "webui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_err.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "sdkconfig.h"

#include "chimera_tool.h"
#include "chimera_settings.h"
#include "mod_ble_scan.h"
#include "mod_scan.h"
#include "radio_core.h"

static const char *TAG = "webui";
static httpd_handle_t s_server = NULL;
static char s_ap_ssid[33];

/* 由 EMBED_FILES 生成的符号 */
extern const char _binary_www_index_html_start[];
extern const char _binary_www_index_html_end[];
extern const char _binary_www_style_css_start[];
extern const char _binary_www_style_css_end[];
extern const char _binary_www_app_js_start[];
extern const char _binary_www_app_js_end[];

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

/* ---------------- 静态页面 ---------------- */

static esp_err_t serve_embedded(httpd_req_t *req, const char *start, const char *end, const char *type)
{
    httpd_resp_set_type(req, type);
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, start, (ssize_t)(end - start));
}

static esp_err_t index_get(httpd_req_t *req)
{
    return serve_embedded(req, _binary_www_index_html_start, _binary_www_index_html_end,
                          "text/html; charset=utf-8");
}

static esp_err_t css_get(httpd_req_t *req)
{
    return serve_embedded(req, _binary_www_style_css_start, _binary_www_style_css_end,
                          "text/css; charset=utf-8");
}

static esp_err_t js_get(httpd_req_t *req)
{
    return serve_embedded(req, _binary_www_app_js_start, _binary_www_app_js_end,
                          "application/javascript; charset=utf-8");
}

/* ---------------- Wi-Fi 扫描 API ---------------- */

static esp_err_t results_get(httpd_req_t *req)
{
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");

    char chunk[512];
    int n = snprintf(chunk, sizeof(chunk),
                     "{\"running\":%s,\"done\":%s,\"count\":%d,\"aps\":[",
                     mod_scan_is_running() ? "true" : "false",
                     mod_scan_is_done() ? "true" : "false",
                     mod_scan_result_count());
    if (n > 0 && n < (int)sizeof(chunk)) {
        httpd_resp_send_chunk(req, chunk, n);
    }

    int count = mod_scan_result_count();
    const mod_scan_result_t *rs = mod_scan_results();
    for (int i = 0; i < count; i++) {
        char ssid[33 * 6 + 1];
        json_escape(rs[i].ssid, ssid, sizeof(ssid));
        n = snprintf(chunk, sizeof(chunk),
                     "%s{\"band\":\"%s\",\"ch\":%u,"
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
        if (n > 0 && n < (int)sizeof(chunk)) {
            httpd_resp_send_chunk(req, chunk, n);
        }
    }

    httpd_resp_send_chunk(req, "]}", 2);
    httpd_resp_send_chunk(req, NULL, 0);
    return ESP_OK;
}

/* 触发一个非阻塞工具（等价的串口命令：run <tool>） */
static esp_err_t tool_start(httpd_req_t *req, const char *tool_name)
{
    char drain[64];
    while (httpd_req_recv(req, drain, sizeof(drain)) > 0) {
    }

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
    httpd_resp_set_status(req, "500 Internal Server Error");
    return httpd_resp_sendstr(req, "{\"ok\":false,\"err\":\"start failed\"}");
}

static esp_err_t scan_post(httpd_req_t *req)
{
    return tool_start(req, "wifi.scan");
}

/* ---------------- BLE 扫描 API ---------------- */

static esp_err_t ble_results_get(httpd_req_t *req)
{
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");

    char chunk[512];
    int n = snprintf(chunk, sizeof(chunk),
                     "{\"running\":%s,\"done\":%s,\"count\":%d,\"devs\":[",
                     mod_ble_is_running() ? "true" : "false",
                     mod_ble_is_done() ? "true" : "false",
                     mod_ble_result_count());
    if (n > 0 && n < (int)sizeof(chunk)) {
        httpd_resp_send_chunk(req, chunk, n);
    }

    int count = mod_ble_result_count();
    const mod_ble_result_t *rs = mod_ble_results();
    for (int i = 0; i < count; i++) {
        char name[32 * 6 + 1];
        json_escape(rs[i].name, name, sizeof(name));
        n = snprintf(chunk, sizeof(chunk),
                     "%s{\"addr\":\"%02x:%02x:%02x:%02x:%02x:%02x\","
                     "\"type\":%u,\"rssi\":%d,\"name\":\"%s\"}",
                     (i > 0) ? "," : "",
                     rs[i].addr[5], rs[i].addr[4], rs[i].addr[3],
                     rs[i].addr[2], rs[i].addr[1], rs[i].addr[0],
                     (unsigned)rs[i].addr_type, (int)rs[i].rssi, name);
        if (n > 0 && n < (int)sizeof(chunk)) {
            httpd_resp_send_chunk(req, chunk, n);
        }
    }

    httpd_resp_send_chunk(req, "]}", 2);
    httpd_resp_send_chunk(req, NULL, 0);
    return ESP_OK;
}

static esp_err_t ble_scan_post(httpd_req_t *req)
{
    return tool_start(req, "ble.scan");
}

/* ---------------- 设置 API（NVS 持久化） ---------------- */

static esp_err_t settings_get(httpd_req_t *req)
{
    chimera_settings_t cfg;
    chimera_settings_load(&cfg);

    char ssid_esc[33 * 6 + 1];
    char pass_esc[65 * 6 + 1];
    json_escape(cfg.ap_ssid, ssid_esc, sizeof(ssid_esc));
    json_escape(cfg.ap_pass, pass_esc, sizeof(pass_esc));

    char buf[768];
    int n = snprintf(buf, sizeof(buf),
                     "{\"ap_ssid\":\"%s\",\"ap_pass\":\"%s\",\"ap_channel\":%u,"
                     "\"ble_scan_sec\":%u,\"ap_auth\":\"%s\",\"active_ap_ssid\":\"%s\"}",
                     ssid_esc, pass_esc,
                     (unsigned)cfg.ap_channel, (unsigned)cfg.ble_scan_sec,
                     cfg.ap_auth,
                     s_ap_ssid);
    if (n < 0 || n >= (int)sizeof(buf)) {
        return httpd_resp_send_500(req);
    }
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, buf, n);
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

    char val[96];
    if (form_get(body, "ap_ssid", val, sizeof(val))) {
        if (strlen(val) > 31 || !valid_ascii(val, true)) {
            httpd_resp_set_status(req, "400 Bad Request");
            return httpd_resp_sendstr(req, "{\"ok\":false,\"err\":\"ap_ssid: <=31 个 ASCII 可见字符（不能含引号/反斜杠）\"}");
        }
        copy_str(cfg.ap_ssid, sizeof(cfg.ap_ssid), val);
    }
    if (form_get(body, "ap_pass", val, sizeof(val))) {
        size_t l = strlen(val);
        if (l < 8 || l > 63 || !valid_ascii(val, false)) {
            httpd_resp_set_status(req, "400 Bad Request");
            return httpd_resp_sendstr(req, "{\"ok\":false,\"err\":\"ap_pass: 需 8-63 个 ASCII 可见字符\"}");
        }
        copy_str(cfg.ap_pass, sizeof(cfg.ap_pass), val);
    }
    if (form_get(body, "ap_channel", val, sizeof(val))) {
        long ch = strtol(val, NULL, 10);
        if (ch < 1 || ch > 13) {
            httpd_resp_set_status(req, "400 Bad Request");
            return httpd_resp_sendstr(req, "{\"ok\":false,\"err\":\"ap_channel: 1-13\"}");
        }
        cfg.ap_channel = (uint8_t)ch;
    }
    if (form_get(body, "ble_scan_sec", val, sizeof(val))) {
        long sec = strtol(val, NULL, 10);
        if (sec < 2 || sec > 60) {
            httpd_resp_set_status(req, "400 Bad Request");
            return httpd_resp_sendstr(req, "{\"ok\":false,\"err\":\"ble_scan_sec: 2-60\"}");
        }
        cfg.ble_scan_sec = (uint16_t)sec;
    }
    if (form_get(body, "ap_auth", val, sizeof(val))) {
        radio_ap_auth_t auth;
        if (!radio_core_ap_auth_from_name(val, &auth)) {
            httpd_resp_set_status(req, "400 Bad Request");
            return httpd_resp_sendstr(req,
                "{\"ok\":false,\"err\":\"ap_auth: open / wpa2 / wpa2_wpa3 / wpa3\"}");
        }
        copy_str(cfg.ap_auth, sizeof(cfg.ap_auth), radio_core_ap_auth_name(auth));
    }

    esp_err_t err = chimera_settings_save(&cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "save settings failed: %s", esp_err_to_name(err));
        httpd_resp_set_status(req, "500 Internal Server Error");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"err\":\"nvs save failed\"}");
    }
    return httpd_resp_sendstr(req, "{\"ok\":true,\"reboot_required\":true}");
}

/* ---------------- 设备信息 API ---------------- */

static esp_err_t info_get(httpd_req_t *req)
{
    uint8_t mac[6] = {0};
    esp_wifi_get_mac(WIFI_IF_STA, mac);

    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");

    char chunk[512];
    int n = snprintf(chunk, sizeof(chunk),
                     "{\"name\":\"ChimeraC5\",\"version\":\"0.1.0-skeleton\",\"target\":\"%s\","
                     "\"mac\":\"%02x:%02x:%02x:%02x:%02x:%02x\",\"free_heap\":%u,\"tools\":[",
                     CONFIG_IDF_TARGET,
                     mac[0], mac[1], mac[2], mac[3], mac[4], mac[5],
                     (unsigned)esp_get_free_heap_size());
    if (n > 0 && n < (int)sizeof(chunk)) {
        httpd_resp_send_chunk(req, chunk, n);
    }

    int count = chimera_tool_count();
    for (int i = 0; i < count; i++) {
        const chimera_tool_t *t = chimera_tool_get(i);
        if (t == NULL) {
            continue;
        }
        char summary[256];
        json_escape(t->summary, summary, sizeof(summary));
        n = snprintf(chunk, sizeof(chunk),
                     "%s{\"name\":\"%s\",\"summary\":\"%s\",\"category\":%d,\"caps\":%u}",
                     (i > 0) ? "," : "", t->name, summary,
                     (int)t->category, (unsigned)t->caps);
        if (n > 0 && n < (int)sizeof(chunk)) {
            httpd_resp_send_chunk(req, chunk, n);
        }
    }

    httpd_resp_send_chunk(req, "]}", 2);
    httpd_resp_send_chunk(req, NULL, 0);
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

    chimera_settings_t cfg;
    chimera_settings_load(&cfg);

    uint8_t mac[6] = {0};
    esp_wifi_get_mac(WIFI_IF_STA, mac);
    char auto_ssid[24];
    snprintf(auto_ssid, sizeof(auto_ssid), "ChimeraC5-%02X%02X", mac[4], mac[5]);

    const char *ssid = (cfg.ap_ssid[0] != '\0') ? cfg.ap_ssid : auto_ssid;
    snprintf(s_ap_ssid, sizeof(s_ap_ssid), "%s", ssid);

    radio_ap_auth_t ap_auth = RADIO_AP_AUTH_WPA2_WPA3_PSK;
    (void)radio_core_ap_auth_from_name(cfg.ap_auth, &ap_auth);

    err = radio_core_start_ap(ssid, cfg.ap_pass, cfg.ap_channel, ap_auth);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "start softap failed: %s", esp_err_to_name(err));
        return err;
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.max_uri_handlers = 12;
    config.stack_size = 8192;
    config.lru_purge_enable = true;

    err = httpd_start(&s_server, &config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "httpd_start failed: %s", esp_err_to_name(err));
        s_server = NULL;
        return err;
    }

    static const httpd_uri_t uris[] = {
        { .uri = "/",               .method = HTTP_GET,  .handler = index_get },
        { .uri = "/style.css",      .method = HTTP_GET,  .handler = css_get },
        { .uri = "/app.js",         .method = HTTP_GET,  .handler = js_get },
        { .uri = "/api/results",    .method = HTTP_GET,  .handler = results_get },
        { .uri = "/api/scan",       .method = HTTP_POST, .handler = scan_post },
        { .uri = "/api/ble/results",.method = HTTP_GET,  .handler = ble_results_get },
        { .uri = "/api/ble/scan",   .method = HTTP_POST, .handler = ble_scan_post },
        { .uri = "/api/settings",   .method = HTTP_GET,  .handler = settings_get },
        { .uri = "/api/settings",   .method = HTTP_POST, .handler = settings_post },
        { .uri = "/api/info",       .method = HTTP_GET,  .handler = info_get },
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) {
        httpd_register_uri_handler(s_server, &uris[i]);
    }

    ESP_LOGI(TAG, "WebUI ready: join Wi-Fi \"%s\" (auth %s, pass %s), open http://192.168.4.1/",
             s_ap_ssid, radio_core_ap_auth_name(ap_auth), cfg.ap_pass);
    printf("WebUI: 连接 Wi-Fi \"%s\"（加密 %s，密码 %s）后访问 http://192.168.4.1/\n",
           s_ap_ssid, radio_core_ap_auth_name(ap_auth), cfg.ap_pass);
    return ESP_OK;
}
