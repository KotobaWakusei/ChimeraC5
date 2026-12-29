#pragma once

#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * 轻量系统监控（sysmon）：
 *  - 1 秒一次在低优先级任务里采样整机 CPU 占用率与内部 RAM 使用情况
 *  - 结果缓存在静态结构里，WebUI 的 /api/sysinfo 直接读取（不阻塞 HTTP 任务）
 *
 * CPU 占用率由 FreeRTOS 运行时间统计（CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS）
 * 的 idle 任务计数器推导：cpu% = 100 - Δidle / Δt。未开启该配置时恒为 0。
 */
typedef struct {
    uint8_t  cpu_pct;        /* 0-100：整机 CPU 占用率 */
    uint8_t  mem_used_pct;   /* 0-100：内部 RAM 已用比例 */
    uint16_t task_count;     /* 当前 FreeRTOS 任务数 */
    uint32_t mem_total;      /* 内部 RAM 总量（字节） */
    uint32_t mem_free;       /* 内部 RAM 当前空闲（字节） */
    uint32_t heap_free;      /* esp_get_free_heap_size() */
    uint32_t heap_min;       /* 启动以来历史最低空闲堆（字节） */
    uint32_t largest_block;  /* 内部 RAM 最大连续可分配块（字节） */
    uint32_t uptime_s;       /* 开机时长（秒） */
} sysmon_info_t;

/* 启动采样任务（幂等）。 */
esp_err_t sysmon_start(void);

/* 取最近一次采样快照；若采样任务未启动则现场计算一次内存数据（cpu=0）。 */
void sysmon_get(sysmon_info_t *out);

#ifdef __cplusplus
}
#endif