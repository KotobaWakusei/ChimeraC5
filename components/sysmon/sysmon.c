#include "sysmon.h"

#include <stdbool.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#define SYSMON_PERIOD_MS 1000
#define SYSMON_TASK_STACK 3072
#define SYSMON_TASK_PRIO  1

static const char *TAG = "sysmon";

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static sysmon_info_t s_info;
static TaskHandle_t s_task = NULL;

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
        cur.cpu_pct = calc_cpu_pct();
        fill_mem(&cur);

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