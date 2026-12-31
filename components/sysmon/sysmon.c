#include "sysmon.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "driver/temperature_sensor.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "chimera_settings.h"

#define SYSMON_PERIOD_MS 1000
#define SYSMON_TASK_STACK 3072
#define SYSMON_TASK_PRIO  1

static const char *TAG = "sysmon";

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static sysmon_info_t s_info;
static TaskHandle_t s_task = NULL;
static temperature_sensor_handle_t s_tsens = NULL;
static bool s_tsens_ready = false;
static bool s_tsens_tried = false;
/* 热保护阈值（°C）：启动时从 NVS 读取（set thr_c / stp_c 后重启生效），默认 80/90 */
static uint8_t s_thr_c = 80;
static uint8_t s_stp_c = 90;

/* 芯片内置温度传感器：装一次、常开，sysmon 每秒读一次（读不到返回 INT16_MIN 表示 N/A）。
 * 量程 20~100°C：ESP-IDF v5.5.4 的 ESP32-C5 传感器换算表只支持 5 档范围
 * （50~125 / 20~100 / -10~80 / -30~50 / -40~20），配置需完整落在某一档内；
 * v0.13.0 初次用 20~110 被驱动以 ESP_ERR_INVALID_ARG 拒绝（实机确认），故改为 20~100。
 * 读数用于攻击时的热降频保护与 WebUI 顶栏温度显示。 */
static void temp_sensor_ensure(void)
{
    if (s_tsens_tried) {
        return;
    }
    s_tsens_tried = true;
    temperature_sensor_config_t cfg = TEMPERATURE_SENSOR_CONFIG_DEFAULT(20, 100);
    esp_err_t err = temperature_sensor_install(&cfg, &s_tsens);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "temperature sensor install failed: %s", esp_err_to_name(err));
        s_tsens = NULL;
        return;
    }
    err = temperature_sensor_enable(s_tsens);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "temperature sensor enable failed: %s", esp_err_to_name(err));
        (void)temperature_sensor_uninstall(s_tsens);
        s_tsens = NULL;
        return;
    }
    s_tsens_ready = true;
    ESP_LOGI(TAG, "temperature sensor ready (range 20~100C)");
}

static int16_t read_temp_c_x10(void)
{
    if (!s_tsens_ready || s_tsens == NULL) {
        return INT16_MIN;
    }
    float c = 0.0f;
    if (temperature_sensor_get_celsius(s_tsens, &c) != ESP_OK) {
        return INT16_MIN;
    }
    int v = (int)(c * 10.0f + (c >= 0.0f ? 0.5f : -0.5f));
    if (v < -400 || v > 1500) {
        return INT16_MIN;
    }
    return (int16_t)v;
}

static void fill_mem(sysmon_info_t *cur)
{
    cur->mem_total = heap_caps_get_total_size(MALLOC_CAP_INTERNAL);
    cur->mem_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    cur->largest_block = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
    cur->heap_free = esp_get_free_heap_size();
    cur->heap_min = esp_get_minimum_free_heap_size();
    cur->uptime_s = (uint32_t)(esp_timer_get_time() / 1000000LL);
    cur->task_count = (uint16_t)uxTaskGetNumberOfTasks();
    if (cur->mem_total > cur->mem_free) {
        cur->mem_used_pct = (uint8_t)(((uint64_t)(cur->mem_total - cur->mem_free) * 100u) / cur->mem_total);
    } else {
        cur->mem_used_pct = 0;
    }
    cur->temp_c_x10 = INT16_MIN;
}

static uint8_t calc_cpu_pct(void)
{
#if defined(configGENERATE_RUN_TIME_STATS) && configGENERATE_RUN_TIME_STATS
    static uint32_t prev_idle = 0;
    static int64_t prev_us = 0;
    static bool primed = false;

    uint32_t idle = (uint32_t)ulTaskGetIdleRunTimeCounter();
    int64_t now_us = esp_timer_get_time();

    if (!primed) {
        primed = true;
        prev_idle = idle;
        prev_us = now_us;
        return 0;
    }

    uint32_t d_idle = idle - prev_idle; /* 无符号减法自动处理 32 位回绕 */
    int64_t d_us = now_us - prev_us;
    prev_idle = idle;
    prev_us = now_us;

    if (d_us <= 0) {
        return 0;
    }
    uint32_t du = (uint32_t)d_us;
    if (d_idle >= du) {
        return 0;
    }
    int pct = 100 - (int)(((uint64_t)d_idle * 100u) / du);
    if (pct < 0) {
        pct = 0;
    }
    if (pct > 100) {
        pct = 100;
    }
    return (uint8_t)pct;
#else
    return 0;
#endif
}

static void sysmon_task(void *arg)
{
    (void)arg;
#if defined(configGENERATE_RUN_TIME_STATS) && configGENERATE_RUN_TIME_STATS
    (void)calc_cpu_pct(); /* 预热：建立第一次差分基准 */
#endif
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(SYSMON_PERIOD_MS));

        sysmon_info_t cur;
        memset(&cur, 0, sizeof(cur));
        temp_sensor_ensure();
        cur.cpu_pct = calc_cpu_pct();
        fill_mem(&cur);
        cur.temp_c_x10 = read_temp_c_x10();

        portENTER_CRITICAL(&s_lock);
        s_info = cur;
        portEXIT_CRITICAL(&s_lock);
    }
}

esp_err_t sysmon_start(void)
{
    if (s_task != NULL) {
        return ESP_OK;
    }

    sysmon_info_t cur;
    memset(&cur, 0, sizeof(cur));
    fill_mem(&cur);
    chimera_settings_t cfg;
    chimera_settings_load(&cfg);
    s_thr_c = cfg.thermal_throttle;
    s_stp_c = cfg.thermal_stop;
    portENTER_CRITICAL(&s_lock);
    s_info = cur;
    portEXIT_CRITICAL(&s_lock);

    if (xTaskCreate(sysmon_task, "sysmon", SYSMON_TASK_STACK, NULL, SYSMON_TASK_PRIO, &s_task) != pdPASS) {
        ESP_LOGE(TAG, "create sysmon task failed");
        s_task = NULL;
        return ESP_ERR_NO_MEM;
    }
    ESP_LOGI(TAG, "sysmon started (period %d ms)", SYSMON_PERIOD_MS);
    return ESP_OK;
}

void sysmon_get(sysmon_info_t *out)
{
    if (out == NULL) {
        return;
    }
    if (s_task == NULL) {
        memset(out, 0, sizeof(*out));
        fill_mem(out);
        return;
    }
    portENTER_CRITICAL(&s_lock);
    *out = s_info;
    portEXIT_CRITICAL(&s_lock);
}

sysmon_thermal_action_t sysmon_thermal_guard(int16_t *temp_c_x10)
{
    static int s_level = -1; /* -1 未初始化, 0 ok, 1 throttle, 2 stop */
    int16_t t;
    portENTER_CRITICAL(&s_lock);
    t = s_info.temp_c_x10;
    portEXIT_CRITICAL(&s_lock);
    if (temp_c_x10 != NULL) {
        *temp_c_x10 = t;
    }
    sysmon_thermal_action_t action = SYSMON_THERMAL_OK;
    if (t == INT16_MIN) {
        s_level = -1;
        return action;
    }
    int c = (int)t; /* 0.1°C 单位 */
    const int thr = (int)s_thr_c * 10;
    const int stp = (int)s_stp_c * 10;
    if (s_level == 2) {
        /* 已因过热中止：只有降温超过 stop-5°C 才解除，避免抖动 */
        if (c < stp - 50) {
            s_level = c >= thr ? 1 : 0;
        } else {
            s_level = 2;
        }
    } else if (c >= stp) {
        s_level = 2;
    } else if (c >= thr) {
        s_level = 1;
    } else if (c < thr - 50 || s_level < 0) {
        s_level = 0;
    } else if (s_level == 0 && c < thr) {
        s_level = 0;
    }
    if (s_level == 2) {
        action = SYSMON_THERMAL_STOP;
    } else if (s_level == 1) {
        action = SYSMON_THERMAL_THROTTLE;
    }
    static int s_printed = -1;
    if (s_level != s_printed) {
        s_printed = s_level;
        if (s_level == 0) {
            printf("EVT:thermal:{\"temp\":%d.%d,\"state\":\"ok\"}\n", c / 10, abs(c % 10));
        } else if (s_level == 1) {
            printf("EVT:thermal:{\"temp\":%d.%d,\"state\":\"throttle\"}\n", c / 10, abs(c % 10));
        } else {
            printf("EVT:thermal:{\"temp\":%d.%d,\"state\":\"stop\"}\n", c / 10, abs(c % 10));
        }
    }
    return action;
}
