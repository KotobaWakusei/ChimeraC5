#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#include "chimera_tool.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

extern const chimera_tool_t chimera_tool_wifi_eapol;
extern const chimera_tool_t chimera_tool_detect_deauth;
extern const chimera_tool_t chimera_tool_wifi_monitor;

/*
 * 被动监听三件套（共用一套 promiscuous 接收回调，同一时间只能开一个）：
 *   - wifi.eapol    : 监听目标 BSSID/信道的 EAPOL 四次握手（M1-M4 识别，只收不发）
 *   - detect.deauth : 监听 Deauth/Disassoc 帧，按发送源统计（检测附近去认证攻击）
 *   - wifi.monitor  : 全帧类型计数（管理/控制/数据/Beacon/Probe/Deauth）
 */

typedef enum {
    MOD_MON_NONE = 0,
    MOD_MON_EAPOL = 1,
    MOD_MON_DETECT = 2,
    MOD_MON_MONITOR = 3,
} mod_monitor_mode_t;

typedef struct {
    bool     running;
    bool     done;
    uint8_t  mode;        /* mod_monitor_mode_t */
    uint8_t  channel;
    uint8_t  band;        /* 0 = 2.4g, 1 = 5g */
    uint16_t secs;        /* 0 = 持续到手动 stop */
    uint32_t total;
    uint32_t mgmt;
    uint32_t ctrl;
    uint32_t data;
    uint32_t beacon;
    uint32_t probe_req;
    uint32_t deauth;
    uint32_t disassoc;
    uint32_t eapol_frames;
} mod_monitor_stats_t;

typedef struct {
    bool     running;
    bool     done;
    bool     m1, m2, m3, m4;
    bool     complete;    /* 至少收到 M1+M2 */
    uint32_t frames;      /* 匹配目标的 EAPOL-Key 帧数 */
    uint8_t  bssid[6];
    uint8_t  channel;
    uint8_t  band;
    uint16_t secs;
} mod_eapol_info_t;

#define MOD_DETECT_MAX 16
typedef struct {
    uint8_t  bssid[6];    /* 发送 Deauth/Disassoc 的源 MAC */
    uint8_t  channel;
    int8_t   rssi;
    uint32_t count;
    uint8_t  last_type;   /* 0 = deauth, 1 = disassoc */
    uint8_t  last_reason;
} mod_detect_entry_t;

/*
 * PCAP 抓包（仅 wifi.monitor 模式）：
 * 环形缓冲最近 MOD_MONITOR_PCAP_MAX 帧（每帧截断到 240 字节），停止监听后仍保留，
 * 下一次启动 wifi.monitor 时清空重来。WebUI 通过 GET /api/pcap 下载标准 pcap 文件
 * （链路类型 105 = IEEE 802.11），可直接用 Wireshark 打开。
 */
#define MOD_MONITOR_PCAP_MAX     64
#define MOD_MONITOR_PCAP_SNAPLEN 240

typedef struct {
    uint32_t ts_sec;
    uint32_t ts_usec;
    uint16_t cap_len;
    uint16_t orig_len;
    uint8_t  data[MOD_MONITOR_PCAP_SNAPLEN];
} mod_monitor_pcap_frame_t;

int mod_monitor_pcap_count(void);
bool mod_monitor_pcap_copy(int idx, mod_monitor_pcap_frame_t *out);

/* 配置 EAPOL 目标（WebUI / CLI 共用） */
void mod_eapol_configure(const uint8_t bssid[6], uint8_t channel, uint8_t band, uint16_t secs);

void mod_monitor_configure_channel(uint8_t ch);  /* 0 = 用当前 AP 信道 */
esp_err_t mod_monitor_start(mod_monitor_mode_t mode);
esp_err_t mod_monitor_stop(void);
void mod_monitor_get_stats(mod_monitor_stats_t *out);
void mod_eapol_get_status(mod_eapol_info_t *out);
int mod_detect_get_entries(mod_detect_entry_t *out, int max);

#ifdef __cplusplus
}
#endif