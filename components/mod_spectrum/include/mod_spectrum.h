#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "chimera_tool.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

extern const chimera_tool_t chimera_tool_wifi_spectrum;

#define MOD_SPECTRUM_BINS 13

typedef struct {
    bool     running;
    bool     done;
    uint16_t bins[MOD_SPECTRUM_BINS]; /* 2.4GHz 信道 1-13 的活动强度（平滑后的帧计数） */
    uint32_t total;
} mod_spectrum_status_t;

/* 2.4GHz 频谱/信道活动分析（被动接收，不发送帧） */
void mod_spectrum_configure(uint16_t secs);
void mod_spectrum_get_status(mod_spectrum_status_t *out);

#ifdef __cplusplus
}
#endif
