#include "chimera_cmd.h"
#include "chimera_tool.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sdkconfig.h"
#include "esp_err.h"
#include "esp_chip_info.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "chimera_led.h"
#include "chimera_radio.h"
#include "chimera_settings.h"
#include "chimera_version.h"
#include "sysmon.h"

#define CHIMERA_CMD_MAX_TOKENS 8

static bool has_flag(int argc, char **argv, const char *flag)
{
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], flag) == 0) {
            return true;
        }
    }
    return false;
}

static int cmd_help(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    printf("commands:\n");
    printf("  help                     显示本帮助\n");
    printf("  tools                    列出已注册工具\n");
    printf("  run <tool> [args...]     运行工具（主动类需追加 --authorized）\n");
    printf("  stop <tool>              停止工具\n");
    printf("  status <tool>            查看工具状态\n");
    printf("  info                     打印设备信息（单行 JSON，供上位机探测/解析）\n");
    printf("  get [key]                读取设置（key=value，末行 get: ok）\n");
    printf("  set <key> <value>        修改设置并保存到 NVS（热点项重启后生效）\n");
    printf("  led [auto|off|on|r g b]  板载 LED：自动状态灯 / 灭 / 常亮 / 固定颜色(0-255)\n");
    printf("  temp                     读取芯片温度（°C）与热保护状态\n");
    printf("  reset                    恢复默认设置并保存\n");
    printf("  reboot                   重启设备\n");
    printf("  keys: ap_ssid ap_pass ap_auth ap_channel ap_max_conn ap_hidden\n");
    printf("        scan_active scan_show_hidden scan_min_ms scan_max_ms\n");
    printf("        ble_scan_sec ui_lang ui_refresh_ms\n");
        printf("        deauth_burst deauth_interval_ms deauth_reason deauth_rot\n");
        printf("        beacon_interval_ms beacon_rsn ble_spam_ms led_bright boot_scan thr_c stp_c\n");
    return 0;
}

static int cmd_info(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    esp_chip_info_t ci;
    esp_chip_info(&ci);
    printf("INFO:{\"name\":\"ChimeraC5\",\"ver\":\"%s\",\"chip\":\"esp32c5\",\"rev\":%u,"
           "\"cores\":%u,\"heap\":%lu,\"min_heap\":%lu,\"up\":%lu}\n",
           CHIMERA_VERSION_FULL, (unsigned)ci.revision, (unsigned)ci.cores,
           (unsigned long)esp_get_free_heap_size(),
           (unsigned long)esp_get_minimum_free_heap_size(),
           (unsigned long)(esp_timer_get_time() / 1000000LL));
    return 0;
}

static int cmd_tools(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    int n = chimera_tool_count();
    if (n == 0) {
        printf("(no tools registered)\n");
        return 0;
    }
    static const char *const cat_names[] = {
        "Wi-Fi", "BLE", "RF", "DETECT", "WARDRIVE", "SYSTEM",
    };
    for (int cat = 0; cat <= (int)CHIMERA_CAT_SYSTEM; cat++) {
        bool header = false;
        for (int i = 0; i < n; i++) {
            const chimera_tool_t *t = chimera_tool_get(i);
            if ((int)t->category != cat) {
                continue;
            }
            if (!header) {
                printf("[%s]\n", cat_names[cat]);
                header = true;
            }
            printf("  %-16s caps=0x%02lx%s  %s\n", t->name, (unsigned long)t->caps,
                   (t->caps & CHIMERA_CAP_ACTIVE) ? " ACTIVE" : "",
                   t->summary != NULL ? t->summary : "");
        }
    }
    return 0;
}

static int cmd_run(int argc, char **argv)
{
    if (argc < 2) {
        printf("usage: run <tool> [args...]\n");
        return -1;
    }
    const chimera_tool_t *t = chimera_tool_find(argv[1]);
    if (t == NULL) {
        printf("err: tool not found: %s\n", argv[1]);
        return -1;
    }

    /* 合规闸门：主动测试类工具必须显式确认已获授权 */
    if ((t->caps & CHIMERA_CAP_ACTIVE) != 0 && !has_flag(argc, argv, "--authorized")) {
        printf("refused: '%s' 属于主动测试类工具，仅可用于你拥有或已获书面授权的网络。\n", t->name);
        printf("确认已获授权后，在命令末尾加上 --authorized 重新执行。\n");
        return -1;
    }

    if (t->init != NULL) {
        esp_err_t e = t->init();
        if (e != ESP_OK) {
            printf("err: %s init failed: %s\n", t->name, esp_err_to_name(e));
            return -1;
        }
    }
    esp_err_t e = (t->run != NULL) ? t->run(argc - 2, &argv[2]) : ESP_ERR_NOT_SUPPORTED;
    printf("run %s: %s\n", t->name, esp_err_to_name(e));
    return 0;
}

static int cmd_stop(int argc, char **argv)
{
    if (argc < 2) {
        printf("usage: stop <tool>\n");
        return -1;
    }
    const chimera_tool_t *t = chimera_tool_find(argv[1]);
    if (t == NULL) {
        printf("err: tool not found: %s\n", argv[1]);
        return -1;
    }
    esp_err_t e = (t->stop != NULL) ? t->stop() : ESP_ERR_NOT_SUPPORTED;
    printf("stop %s: %s\n", t->name, esp_err_to_name(e));
    return 0;
}

static int cmd_status(int argc, char **argv)
{
    if (argc < 2) {
        printf("usage: status <tool>\n");
        return -1;
    }
    const chimera_tool_t *t = chimera_tool_find(argv[1]);
    if (t == NULL) {
        printf("err: tool not found: %s\n", argv[1]);
        return -1;
    }
    char buf[128] = {0};
    if (t->status != NULL) {
        (void)t->status(buf, sizeof(buf));
    }
    printf("%s: %s\n", t->name, buf);
    return 0;
}


/* ---------------- 设置读写（串口 / 桌面上位机用） ---------------- */

static bool s_valid_ascii(const char *s, bool allow_empty)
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

static bool s_parse_long(const char *s, long min, long max, long *out)
{
    if (s == NULL || s[0] == '\0') {
        return false;
    }
    char *end = NULL;
    long v = strtol(s, &end, 10);
    if (end == s || *end != '\0' || v < min || v > max) {
        return false;
    }
    *out = v;
    return true;
}

static void s_print_kv(const char *k, const char *v)
{
    printf("%s=%s\n", k, v);
}

static int cmd_get(int argc, char **argv)
{
    chimera_settings_t c;
    chimera_settings_load(&c);
    const char *key = (argc >= 2) ? argv[1] : NULL;

    if (key == NULL || strcmp(key, "ap_ssid") == 0) s_print_kv("ap_ssid", c.ap_ssid);
    if (key == NULL || strcmp(key, "ap_pass") == 0) s_print_kv("ap_pass", c.ap_pass);
    if (key == NULL || strcmp(key, "ap_auth") == 0) s_print_kv("ap_auth", c.ap_auth);
    if (key == NULL || strcmp(key, "ap_channel") == 0) printf("ap_channel=%u\n", (unsigned)c.ap_channel);
    if (key == NULL || strcmp(key, "ap_max_conn") == 0) printf("ap_max_conn=%u\n", (unsigned)c.ap_max_conn);
    if (key == NULL || strcmp(key, "ap_hidden") == 0) printf("ap_hidden=%u\n", (unsigned)c.ap_hidden);
    if (key == NULL || strcmp(key, "scan_active") == 0) printf("scan_active=%u\n", (unsigned)c.scan_active);
    if (key == NULL || strcmp(key, "scan_show_hidden") == 0) printf("scan_show_hidden=%u\n", (unsigned)c.scan_show_hidden);
    if (key == NULL || strcmp(key, "scan_min_ms") == 0) printf("scan_min_ms=%u\n", (unsigned)c.scan_min_ms);
    if (key == NULL || strcmp(key, "scan_max_ms") == 0) printf("scan_max_ms=%u\n", (unsigned)c.scan_max_ms);
    if (key == NULL || strcmp(key, "ble_scan_sec") == 0) printf("ble_scan_sec=%u\n", (unsigned)c.ble_scan_sec);
    if (key == NULL || strcmp(key, "ui_lang") == 0) s_print_kv("ui_lang", c.ui_lang);
    if (key == NULL || strcmp(key, "ui_refresh_ms") == 0) printf("ui_refresh_ms=%u\n", (unsigned)c.ui_refresh_ms);
    if (key == NULL || strcmp(key, "deauth_burst") == 0) printf("deauth_burst=%u\n", (unsigned)c.deauth_burst);
    if (key == NULL || strcmp(key, "deauth_interval_ms") == 0) printf("deauth_interval_ms=%u\n", (unsigned)c.deauth_interval_ms);
    if (key == NULL || strcmp(key, "deauth_reason") == 0) printf("deauth_reason=%u\n", (unsigned)c.deauth_reason);
    if (key == NULL || strcmp(key, "deauth_rot") == 0) printf("deauth_rot=%u\n", (unsigned)c.deauth_rot);
    if (key == NULL || strcmp(key, "beacon_interval_ms") == 0) printf("beacon_interval_ms=%u\n", (unsigned)c.beacon_interval_ms);
    if (key == NULL || strcmp(key, "beacon_rsn") == 0) printf("beacon_rsn=%u\n", (unsigned)c.beacon_rsn);
    if (key == NULL || strcmp(key, "ble_spam_ms") == 0) printf("ble_spam_ms=%u\n", (unsigned)c.ble_spam_ms);
    if (key == NULL || strcmp(key, "led_bright") == 0) printf("led_bright=%u\n", (unsigned)c.led_bright);
    if (key == NULL || strcmp(key, "boot_scan") == 0) printf("boot_scan=%u\n", (unsigned)c.boot_scan);
    if (key == NULL || strcmp(key, "thr_c") == 0) printf("thr_c=%u\n", (unsigned)c.thermal_throttle);
    if (key == NULL || strcmp(key, "stp_c") == 0) printf("stp_c=%u\n", (unsigned)c.thermal_stop);
    if (key != NULL &&
        strcmp(key, "ap_ssid") != 0 && strcmp(key, "ap_pass") != 0 && strcmp(key, "ap_auth") != 0 &&
        strcmp(key, "ap_channel") != 0 && strcmp(key, "ap_max_conn") != 0 && strcmp(key, "ap_hidden") != 0 &&
        strcmp(key, "scan_active") != 0 && strcmp(key, "scan_show_hidden") != 0 &&
        strcmp(key, "scan_min_ms") != 0 && strcmp(key, "scan_max_ms") != 0 &&
        strcmp(key, "ble_scan_sec") != 0 && strcmp(key, "ui_lang") != 0 && strcmp(key, "ui_refresh_ms") != 0 &&
        strcmp(key, "deauth_burst") != 0 && strcmp(key, "deauth_interval_ms") != 0 &&
        strcmp(key, "deauth_reason") != 0 && strcmp(key, "deauth_rot") != 0 && strcmp(key, "beacon_interval_ms") != 0 &&
        strcmp(key, "beacon_rsn") != 0 &&
        strcmp(key, "ble_spam_ms") != 0 && strcmp(key, "led_bright") != 0 && strcmp(key, "boot_scan") != 0 &&
        strcmp(key, "thr_c") != 0 && strcmp(key, "stp_c") != 0) {
        printf("refused: unknown key %s\n", key);
        return -1;
    }
    printf("get: ok\n");
    return 0;
}

static int cmd_set(int argc, char **argv)
{
    if (argc < 3) {
        printf("usage: set <key> <value>\n");
        return -1;
    }
    const char *key = argv[1];
    const char *val = argv[2];
    chimera_settings_t c;
    chimera_settings_load(&c);

    long n = 0;
    if (strcmp(key, "ap_ssid") == 0) {
        if (strcmp(val, "-") == 0) {
            val = ""; /* '-' = 空字符串（自动 SSID），因为串口按空格分词写不出空参数 */
        }
        if (strlen(val) > 31 || !s_valid_ascii(val, true)) {
            printf("refused: invalid ap_ssid (ascii, <=31)\n");
            return -1;
        }
        snprintf(c.ap_ssid, sizeof(c.ap_ssid), "%s", val);
    } else if (strcmp(key, "ap_pass") == 0) {
        size_t l = strlen(val);
        if (l < 8 || l > 63 || !s_valid_ascii(val, false)) {
            printf("refused: invalid ap_pass (ascii, 8-63)\n");
            return -1;
        }
        snprintf(c.ap_pass, sizeof(c.ap_pass), "%s", val);
    } else if (strcmp(key, "ap_auth") == 0) {
        if (strcmp(val, "open") != 0 && strcmp(val, "wpa2") != 0 &&
            strcmp(val, "wpa2_wpa3") != 0 && strcmp(val, "wpa3") != 0) {
            printf("refused: invalid ap_auth (open|wpa2|wpa2_wpa3|wpa3)\n");
            return -1;
        }
        snprintf(c.ap_auth, sizeof(c.ap_auth), "%s", val);
    } else if (strcmp(key, "ui_lang") == 0) {
        if (strcmp(val, "zh") != 0 && strcmp(val, "en") != 0 && strcmp(val, "ja") != 0) {
            printf("refused: invalid ui_lang (zh|en|ja)\n");
            return -1;
        }
        snprintf(c.ui_lang, sizeof(c.ui_lang), "%s", val);
    } else if (strcmp(key, "ap_channel") == 0) {
        if (!s_parse_long(val, 1, 13, &n)) { printf("refused: invalid ap_channel (1-13)\n"); return -1; }
        c.ap_channel = (uint8_t)n;
    } else if (strcmp(key, "ap_max_conn") == 0) {
        if (!s_parse_long(val, 1, 4, &n)) { printf("refused: invalid ap_max_conn (1-4)\n"); return -1; }
        c.ap_max_conn = (uint8_t)n;
    } else if (strcmp(key, "ap_hidden") == 0) {
        if (!s_parse_long(val, 0, 1, &n)) { printf("refused: invalid ap_hidden (0|1)\n"); return -1; }
        c.ap_hidden = (uint8_t)n;
    } else if (strcmp(key, "scan_active") == 0) {
        if (!s_parse_long(val, 0, 1, &n)) { printf("refused: invalid scan_active (0|1)\n"); return -1; }
        c.scan_active = (uint8_t)n;
    } else if (strcmp(key, "scan_show_hidden") == 0) {
        if (!s_parse_long(val, 0, 1, &n)) { printf("refused: invalid scan_show_hidden (0|1)\n"); return -1; }
        c.scan_show_hidden = (uint8_t)n;
    } else if (strcmp(key, "scan_min_ms") == 0) {
        if (!s_parse_long(val, 20, 500, &n)) { printf("refused: invalid scan_min_ms (20-500)\n"); return -1; }
        c.scan_min_ms = (uint16_t)n;
    } else if (strcmp(key, "scan_max_ms") == 0) {
        if (!s_parse_long(val, 40, 1000, &n)) { printf("refused: invalid scan_max_ms (40-1000)\n"); return -1; }
        c.scan_max_ms = (uint16_t)n;
    } else if (strcmp(key, "ble_scan_sec") == 0) {
        if (!s_parse_long(val, 2, 60, &n)) { printf("refused: invalid ble_scan_sec (2-60)\n"); return -1; }
        c.ble_scan_sec = (uint16_t)n;
    } else if (strcmp(key, "ui_refresh_ms") == 0) {
        if (!s_parse_long(val, 500, 5000, &n)) { printf("refused: invalid ui_refresh_ms (500-5000)\n"); return -1; }
        c.ui_refresh_ms = (uint16_t)n;
    } else if (strcmp(key, "deauth_burst") == 0) {
        if (!s_parse_long(val, 1, 32, &n)) { printf("refused: invalid deauth_burst (1-32)\n"); return -1; }
        c.deauth_burst = (uint8_t)n;
    } else if (strcmp(key, "deauth_interval_ms") == 0) {
        if (!s_parse_long(val, 10, 2000, &n)) { printf("refused: invalid deauth_interval_ms (10-2000)\n"); return -1; }
        c.deauth_interval_ms = (uint16_t)n;
    } else if (strcmp(key, "deauth_reason") == 0) {
        if (!s_parse_long(val, 1, 127, &n)) { printf("refused: invalid deauth_reason (1-127)\n"); return -1; }
        c.deauth_reason = (uint8_t)n;
    } else if (strcmp(key, "deauth_rot") == 0) {
        if (!s_parse_long(val, 0, 1, &n)) { printf("refused: invalid deauth_rot (0|1)\n"); return -1; }
        c.deauth_rot = (uint8_t)n;
    } else if (strcmp(key, "beacon_interval_ms") == 0) {
        if (!s_parse_long(val, 10, 1000, &n)) { printf("refused: invalid beacon_interval_ms (10-1000)\n"); return -1; }
        c.beacon_interval_ms = (uint16_t)n;
    } else if (strcmp(key, "beacon_rsn") == 0) {
        if (!s_parse_long(val, 0, 1, &n)) { printf("refused: invalid beacon_rsn (0|1)\n"); return -1; }
        c.beacon_rsn = (uint8_t)n;
    } else if (strcmp(key, "ble_spam_ms") == 0) {
        if (!s_parse_long(val, 10, 1000, &n)) { printf("refused: invalid ble_spam_ms (10-1000)\n"); return -1; }
        c.ble_spam_ms = (uint16_t)n;
    } else if (strcmp(key, "led_bright") == 0) {
        if (!s_parse_long(val, 0, 100, &n)) { printf("refused: invalid led_bright (0-100)\n"); return -1; }
        c.led_bright = (uint8_t)n;
    } else if (strcmp(key, "boot_scan") == 0) {
        if (!s_parse_long(val, 0, 1, &n)) { printf("refused: invalid boot_scan (0|1)\n"); return -1; }
        c.boot_scan = (uint8_t)n;
    } else if (strcmp(key, "thr_c") == 0) {
        if (!s_parse_long(val, 20, 100, &n)) { printf("refused: invalid thr_c (20-100)\n"); return -1; }
        c.thermal_throttle = (uint8_t)n;
    } else if (strcmp(key, "stp_c") == 0) {
        if (!s_parse_long(val, 21, 110, &n)) { printf("refused: invalid stp_c (21-110)\n"); return -1; }
        c.thermal_stop = (uint8_t)n;
    } else {
        printf("refused: unknown key %s\n", key);
        return -1;
    }

    if (c.scan_max_ms < c.scan_min_ms) {
        printf("refused: scan_max_ms must be >= scan_min_ms\n");
        return -1;
    }
    if (c.thermal_stop <= c.thermal_throttle) {
        printf("refused: stp_c must be > thr_c\n");
        return -1;
    }
    esp_err_t e = chimera_settings_save(&c);
    if (e != ESP_OK) {
        printf("err: save failed: %s\n", esp_err_to_name(e));
        return -1;
    }
    if (strcmp(key, "led_bright") == 0) {
        chimera_led_set_brightness(c.led_bright); /* 立即生效 */
    }
    printf("set %s: ok\n", key);
    return 0;
}

static int cmd_led(int argc, char **argv)
{
    if (argc < 2) {
        chimera_led_mode_t mode = chimera_led_get_mode();
        uint8_t r = 0, g = 0, b = 0;
        chimera_led_get_rgb(&r, &g, &b);
        const char *owner = chimera_radio_owner();
        const char *ms = mode == CHIMERA_LED_AUTO ? "auto" : (mode == CHIMERA_LED_OFF ? "off" : "static");
        printf("led: mode=%s rgb=%u,%u,%u bright=%u%% owner=%s type=%s gpio=%d\n", ms, (unsigned)r,
               (unsigned)g, (unsigned)b, (unsigned)chimera_led_get_brightness(), owner ? owner : "-",
               chimera_led_type(), CONFIG_CHIMERA_LED_GPIO);
        return 0;
    }
    if (strcmp(argv[1], "auto") == 0) {
        chimera_led_set_mode(CHIMERA_LED_AUTO);
        printf("led: auto\n");
        return 0;
    }
    if (strcmp(argv[1], "off") == 0) {
        chimera_led_set_mode(CHIMERA_LED_OFF);
        printf("led: off\n");
        return 0;
    }
    if (strcmp(argv[1], "on") == 0) {
        chimera_led_set_rgb(255, 255, 255);
        printf("led: static 255,255,255\n");
        return 0;
    }
    if (argc == 4) {
        char *end = NULL;
        long v[3];
        bool bad = false;
        for (int i = 0; i < 3; i++) {
            v[i] = strtol(argv[i + 1], &end, 10);
            if (end == argv[i + 1] || *end != '\0' || v[i] < 0 || v[i] > 255) {
                bad = true;
            }
        }
        if (bad) {
            printf("led: r/g/b 必须是 0-255 整数\n");
            return -1;
        }
        chimera_led_set_rgb((uint8_t)v[0], (uint8_t)v[1], (uint8_t)v[2]);
        printf("led: static %ld,%ld,%ld\n", v[0], v[1], v[2]);
        return 0;
    }
    printf("usage: led [auto|off|on|r g b]\n");
    return -1;
}

static int cmd_reset(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    chimera_settings_t c;
    chimera_settings_defaults(&c);
    esp_err_t e = chimera_settings_save(&c);
    if (e != ESP_OK) {
        printf("err: save failed: %s\n", esp_err_to_name(e));
        return -1;
    }
    printf("reset: ok (reboot required)\n");
    return 0;
}

static int cmd_reboot(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    printf("rebooting...\n");
    fflush(stdout);
    vTaskDelay(pdMS_TO_TICKS(150));
    esp_restart();
    return 0;
}

static const char *thermal_state_name(sysmon_thermal_action_t a)
{
    switch (a) {
    case SYSMON_THERMAL_THROTTLE: return "throttle";
    case SYSMON_THERMAL_STOP:     return "stop";
    default:                      return "ok";
    }
}

static int cmd_temp(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    int16_t t = INT16_MIN;
    sysmon_thermal_action_t a = sysmon_thermal_guard(&t);
    if (t == INT16_MIN) {
        printf("TEMP:{\"ok\":false,\"state\":\"%s\"}\n", thermal_state_name(a));
    } else {
        printf("TEMP:{\"ok\":true,\"temp_c\":%d.%d,\"state\":\"%s\"}\n",
               (int)t / 10, abs((int)t % 10), thermal_state_name(a));
    }
    return 0;
}

esp_err_t chimera_cmd_bus_init(void)
{
    printf("ChimeraC5 command bus ready. Type 'help'.\n");
    return ESP_OK;
}

esp_err_t chimera_cmd_execute(const char *line)
{
    if (line == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    char buf[192];
    strncpy(buf, line, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';

    char *argv[CHIMERA_CMD_MAX_TOKENS] = {0};
    int argc = 0;
    char *save = NULL;
    for (char *tok = strtok_r(buf, " \t\r\n", &save);
         tok != NULL && argc < CHIMERA_CMD_MAX_TOKENS;
         tok = strtok_r(NULL, " \t\r\n", &save)) {
        argv[argc++] = tok;
    }
    if (argc == 0) {
        return ESP_OK;
    }

    if (strcmp(argv[0], "help") == 0) {
        return cmd_help(argc, argv) == 0 ? ESP_OK : ESP_FAIL;
    }
    if (strcmp(argv[0], "tools") == 0) {
        return cmd_tools(argc, argv) == 0 ? ESP_OK : ESP_FAIL;
    }
    if (strcmp(argv[0], "run") == 0) {
        return cmd_run(argc, argv) == 0 ? ESP_OK : ESP_FAIL;
    }
    if (strcmp(argv[0], "stop") == 0) {
        return cmd_stop(argc, argv) == 0 ? ESP_OK : ESP_FAIL;
    }
    if (strcmp(argv[0], "status") == 0) {
        return cmd_status(argc, argv) == 0 ? ESP_OK : ESP_FAIL;
    }
    if (strcmp(argv[0], "info") == 0) {
        return cmd_info(argc, argv) == 0 ? ESP_OK : ESP_FAIL;
    }
    if (strcmp(argv[0], "get") == 0) {
        return cmd_get(argc, argv) == 0 ? ESP_OK : ESP_FAIL;
    }
    if (strcmp(argv[0], "set") == 0) {
        return cmd_set(argc, argv) == 0 ? ESP_OK : ESP_FAIL;
    }
    if (strcmp(argv[0], "led") == 0) {
        return cmd_led(argc, argv) == 0 ? ESP_OK : ESP_FAIL;
    }
    if (strcmp(argv[0], "temp") == 0) {
        return cmd_temp(argc, argv) == 0 ? ESP_OK : ESP_FAIL;
    }
    if (strcmp(argv[0], "reset") == 0) {
        return cmd_reset(argc, argv) == 0 ? ESP_OK : ESP_FAIL;
    }
    if (strcmp(argv[0], "reboot") == 0) {
        return cmd_reboot(argc, argv) == 0 ? ESP_OK : ESP_FAIL;
    }

    printf("unknown command: %s (try 'help')\n", argv[0]);
    return ESP_ERR_NOT_FOUND;
}
