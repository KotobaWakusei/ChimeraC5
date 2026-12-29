#include "mod_monitor.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "chimera_mac.h"
#include "chimera_radio.h"
#include "chimera_settings.h"
#include "radio_core.h"

#define MON_TASK_STACK 3072
#define MON_TASK_PRIO  3

static const char *TAG = "mod_monitor";

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;

/* 通用统计（回调里原子累加，任务里读） */
static volatile uint32_t s_total, s_mgmt, s_ctrl, s_data;
static volatile uint32_t s_beacon, s_probe_req, s_deauth, s_disassoc;

/* 模式与运行状态 */
static volatile uint8_t s_mode = MOD_MON_NONE;
static volatile bool s_running = false;
static volatile bool s_done = false;
static volatile bool s_cancel = false;
static TaskHandle_t s_task = NULL;

/* EAPOL 状态 */
static uint8_t s_target_bssid[6];
static uint8_t s_target_ch = 1;
static volatile uint8_t s_last_mode = MOD_MON_NONE;
static uint8_t s_target_band = 0;
static uint16_t s_target_secs = 30;
static bool s_target_configured = false;
static volatile bool s_m1, s_m2, s_m3, s_m4;
static volatile uint32_t s_eapol_frames = 0;
static volatile uint32_t s_handshake_done = 0;

/* detect 表 */
static mod_detect_entry_t s_detect[MOD_DETECT_MAX];
static int s_detect_count = 0;
static volatile bool s_detect_new = false;

/* PCAP 环形缓冲（heap 上按需分配：仅 wifi.monitor 模式） */
static mod_monitor_pcap_frame_t *s_pcap = NULL;
static int s_pcap_head = 0;
static int s_pcap_count = 0;

static void pcap_record(const uint8_t *p, uint16_t len)
{
    if (s_pcap == NULL || p == NULL || len == 0) {
        return;
    }
    int64_t t = esp_timer_get_time();
    mod_monitor_pcap_frame_t *f = &s_pcap[s_pcap_head];
    f->ts_sec = (uint32_t)(t / 1000000LL);
    f->ts_usec = (uint32_t)(t % 1000000LL);
    f->orig_len = len;
    uint16_t cap = (len > MOD_MONITOR_PCAP_SNAPLEN) ? (uint16_t)MOD_MONITOR_PCAP_SNAPLEN : len;
    f->cap_len = cap;
    memcpy(f->data, p, cap);
    s_pcap_head = (s_pcap_head + 1) % MOD_MONITOR_PCAP_MAX;
    if (s_pcap_count < MOD_MONITOR_PCAP_MAX) {
        s_pcap_count++;
    }
}

/* ---------------- promiscuous 回调（Wi-Fi 任务上下文，只做轻量解析） ---------------- */

static void eapol_parse(const uint8_t *p, uint16_t len)
{
    if (len < 32) {
        return;
    }
    uint8_t fc0 = p[0];
    if ((fc0 & 0x0C) != 0x08) {
        return; /* 非 data 帧 */
    }
    uint8_t subtype = (uint8_t)((fc0 >> 4) & 0x0f);
    if (subtype != 0 && subtype != 8) {
        return; /* 只处理 data / QoS data */
    }
    if (memcmp(p + 16, s_target_bssid, 6) != 0 && memcmp(p + 4, s_target_bssid, 6) != 0) {
        return; /* BSSID 不匹配（addr3 或 addr1） */
    }
    size_t hdr = 24;
    if ((p[1] & 0x03) == 0x03) {
        hdr += 6; /* WDS addr4 */
    }
    if (subtype & 0x08) {
        hdr += 2; /* QoS control */
    }
    if (len < hdr + 8 + 4) {
        return;
    }
    const uint8_t *llc = p + hdr;
    if (!(llc[0] == 0xAA && llc[1] == 0xAA && llc[2] == 0x03 &&
          llc[3] == 0x00 && llc[4] == 0x00 && llc[5] == 0x00 &&
          llc[6] == 0x88 && llc[7] == 0x8E)) {
        return;
    }
    const uint8_t *eap = llc + 8;
    if (eap[1] != 3) {
        return; /* EAPOL type 3 = Key */
    }
    uint16_t ki = (uint16_t)((eap[5] << 8) | eap[6]);
    bool ack = (ki & 0x0080) != 0;
    bool mic = (ki & 0x0100) != 0;
    bool secure = (ki & 0x0200) != 0;
    bool install = (ki & 0x0040) != 0;

    if (ack && !mic) {
        s_m1 = true;
    } else if (!ack && mic && !secure) {
        s_m2 = true;
    } else if (ack && mic && install) {
        s_m3 = true;
    } else if (!ack && mic && secure) {
        s_m4 = true;
    }
    s_eapol_frames++;
    if (s_m1 && s_m2) {
        s_handshake_done++;
    }
}

static void detect_record(const uint8_t *src, uint8_t channel, int8_t rssi,
                          uint8_t ftype, uint8_t reason)
{
    portENTER_CRITICAL(&s_lock);
    for (int i = 0; i < s_detect_count; i++) {
        if (memcmp(s_detect[i].bssid, src, 6) == 0) {
            s_detect[i].count++;
            s_detect[i].rssi = rssi;
            s_detect[i].channel = channel;
            s_detect[i].last_type = ftype;
            s_detect[i].last_reason = reason;
            portEXIT_CRITICAL(&s_lock);
            return;
        }
    }
    if (s_detect_count < MOD_DETECT_MAX) {
        mod_detect_entry_t *e = &s_detect[s_detect_count];
        memcpy(e->bssid, src, 6);
        e->channel = channel;
        e->rssi = rssi;
        e->count = 1;
        e->last_type = ftype;
        e->last_reason = reason;
        s_detect_count++;
        s_detect_new = true;
    }
    portEXIT_CRITICAL(&s_lock);
}

static void promisc_cb(void *buf, wifi_promiscuous_pkt_type_t type)
{
    const wifi_promiscuous_pkt_t *pkt = (const wifi_promiscuous_pkt_t *)buf;
    const uint8_t *p = pkt->payload;
    uint16_t len = pkt->rx_ctrl.sig_len;
    if (len < 24) {
        return;
    }
    s_total++;
    if (s_mode == MOD_MON_MONITOR) {
        portENTER_CRITICAL(&s_lock);
        pcap_record(p, len);
        portEXIT_CRITICAL(&s_lock);
    }

    if (type == WIFI_PKT_MGMT) {
        s_mgmt++;
        uint8_t subtype = (uint8_t)((p[0] >> 4) & 0x0f);
        if (subtype == 0x8) {
            s_beacon++;
        } else if (subtype == 0x4) {
            s_probe_req++;
        } else if (subtype == 0xC || subtype == 0xA) {
            uint8_t reason = (len >= 26) ? p[24] : 0;
            if (subtype == 0xC) {
                s_deauth++;
            } else {
                s_disassoc++;
            }
            if (s_mode == MOD_MON_DETECT) {
                detect_record(p + 10, pkt->rx_ctrl.channel, pkt->rx_ctrl.rssi,
                              (subtype == 0xC) ? 0 : 1, reason);
            }
        }
    } else if (type == WIFI_PKT_CTRL) {
        s_ctrl++;
    } else if (type == WIFI_PKT_DATA) {
        s_data++;
        if (s_mode == MOD_MON_EAPOL) {
            eapol_parse(p, len);
        }
    }
}

/* ---------------- 管理任务 ---------------- */

static void monitor_task(void *arg)
{
    (void)arg;

    uint8_t band = (s_mode == MOD_MON_EAPOL) ? s_target_band : 0;
    uint8_t ch = (s_mode == MOD_MON_EAPOL) ? s_target_ch : (uint8_t)(uintptr_t)arg;
    uint16_t secs = (s_mode == MOD_MON_EAPOL) ? s_target_secs : 0;

    esp_err_t err = radio_core_set_band((radio_band_t)band);
    if (err == ESP_OK) {
        err = radio_core_set_channel(ch);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "set band/channel failed: %s", esp_err_to_name(err));
        s_running = false;
        s_done = true;
        chimera_radio_release("monitor");
        s_task = NULL;
        vTaskDelete(NULL);
        return;
    }

    wifi_promiscuous_filter_t filter = {0};
    if (s_mode == MOD_MON_EAPOL) {
        filter.filter_mask = WIFI_PROMIS_FILTER_MASK_DATA;
    } else if (s_mode == MOD_MON_DETECT) {
        filter.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT;
    } else {
        filter.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT | WIFI_PROMIS_FILTER_MASK_CTRL |
                             WIFI_PROMIS_FILTER_MASK_DATA;
    }
    (void)esp_wifi_set_promiscuous_filter(&filter);
    (void)esp_wifi_set_promiscuous_rx_cb(promisc_cb);
    err = esp_wifi_set_promiscuous(true);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "set_promiscuous failed: %s", esp_err_to_name(err));
        s_running = false;
        s_done = true;
        (void)radio_core_restore_default_ap();
        chimera_radio_release("monitor");
        s_task = NULL;
        vTaskDelete(NULL);
        return;
    }

    int64_t end_us = secs ? (esp_timer_get_time() + (int64_t)secs * 1000000LL) : 0;
    int64_t next_stat_us = esp_timer_get_time() + 2000000LL;
    while (!s_cancel && (end_us == 0 || esp_timer_get_time() < end_us)) {
        vTaskDelay(pdMS_TO_TICKS(100));
        if (s_mode == MOD_MON_DETECT && s_detect_new) {
            s_detect_new = false;
            portENTER_CRITICAL(&s_lock);
            char bssid[18] = "??";
            uint32_t cnt = 0;
            int8_t rssi = 0;
            uint8_t mtype = 0, reason = 0;
            if (s_detect_count > 0) {
                int last = s_detect_count - 1;
                chimera_mac_fmt(s_detect[last].bssid, bssid);
                cnt = s_detect[last].count;
                rssi = s_detect[last].rssi;
                mtype = s_detect[last].last_type;
                reason = s_detect[last].last_reason;
            }
            portEXIT_CRITICAL(&s_lock);
            printf("EVT:detect.deauth:{\"src\":\"%s\",\"type\":\"%s\",\"reason\":%u,\"rssi\":%d,\"count\":%lu}\n",
                   bssid, mtype == 0 ? "deauth" : "disassoc", (unsigned)reason, (int)rssi,
                   (unsigned long)cnt);
        }
        int64_t now = esp_timer_get_time();
        if (now >= next_stat_us) {
            next_stat_us = now + 2000000LL;
            if (s_mode == MOD_MON_EAPOL) {
                printf("EVT:eapol.stat:{\"frames\":%lu,\"m1\":%d,\"m2\":%d,\"m3\":%d,\"m4\":%d}\n",
                       (unsigned long)s_eapol_frames, s_m1, s_m2, s_m3, s_m4);
            } else if (s_mode == MOD_MON_MONITOR) {
                printf("EVT:monitor.stat:{\"total\":%lu,\"mgmt\":%lu,\"ctrl\":%lu,\"data\":%lu,"
                       "\"beacon\":%lu,\"probe\":%lu,\"deauth\":%lu,\"disassoc\":%lu,\"eapol\":%lu}\n",
                       (unsigned long)s_total, (unsigned long)s_mgmt, (unsigned long)s_ctrl,
                       (unsigned long)s_data, (unsigned long)s_beacon, (unsigned long)s_probe_req,
                       (unsigned long)s_deauth, (unsigned long)s_disassoc, (unsigned long)s_eapol_frames);
            }
        }
    }

    (void)esp_wifi_set_promiscuous(false);
    (void)radio_core_restore_default_ap();

    s_running = false;
    s_done = true;
    printf("EVT:task.state:{\"tool\":\"%s\",\"state\":\"%s\"}\n",
           s_mode == MOD_MON_EAPOL ? "wifi.eapol" : (s_mode == MOD_MON_DETECT ? "detect.deauth" : "wifi.monitor"),
           s_cancel ? "cancelled" : "done");
    s_last_mode = s_mode;
    s_mode = MOD_MON_NONE;
    chimera_radio_release("monitor");
    s_cancel = false;
    s_task = NULL;
    vTaskDelete(NULL);
}

/* ---------------- 对外接口 ---------------- */

void mod_eapol_configure(const uint8_t bssid[6], uint8_t channel, uint8_t band, uint16_t secs)
{
    memcpy(s_target_bssid, bssid, 6);
    s_target_ch = channel;
    s_target_band = band ? 1 : 0;
    s_target_secs = secs;
    s_target_configured = true;
}

void mod_monitor_configure_channel(uint8_t ch)
{
    s_target_ch = (ch >= 1 && ch <= 13) ? ch : 0;
}

esp_err_t mod_monitor_start(mod_monitor_mode_t mode)
{
    if (mode != MOD_MON_EAPOL && mode != MOD_MON_DETECT && mode != MOD_MON_MONITOR) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_running || s_mode != MOD_MON_NONE) {
        return ESP_ERR_INVALID_STATE;
    }
    if (mode == MOD_MON_EAPOL && !s_target_configured) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!radio_core_is_ready()) {
        esp_err_t e = radio_core_init();
        if (e != ESP_OK) {
            return e;
        }
    }
    if (!chimera_radio_claim("monitor")) {
        return ESP_ERR_INVALID_STATE;
    }

    s_total = s_mgmt = s_ctrl = s_data = 0;
    s_beacon = s_probe_req = s_deauth = s_disassoc = 0;
    s_m1 = s_m2 = s_m3 = s_m4 = false;
    s_eapol_frames = 0;
    s_handshake_done = 0;
    s_detect_count = 0;
    s_detect_new = false;
    if (mode == MOD_MON_MONITOR) {
        if (s_pcap == NULL) {
            s_pcap = (mod_monitor_pcap_frame_t *)malloc(sizeof(mod_monitor_pcap_frame_t) * MOD_MONITOR_PCAP_MAX);
            if (s_pcap == NULL) {
                ESP_LOGW(TAG, "pcap buffer alloc failed (%u bytes), capture disabled",
                         (unsigned)(sizeof(mod_monitor_pcap_frame_t) * MOD_MONITOR_PCAP_MAX));
            }
        }
        portENTER_CRITICAL(&s_lock);
        s_pcap_head = 0;
        s_pcap_count = 0;
        portEXIT_CRITICAL(&s_lock);
    }
    s_cancel = false;
    s_done = false;
    s_mode = (uint8_t)mode;

    uintptr_t ch_arg = 0;
    if (mode != MOD_MON_EAPOL) {
        uint8_t ch = s_target_ch;
        if (ch < 1 || ch > 13) {
            ch = 1;
        }
        ch_arg = ch;
    }

    s_running = true;
    if (xTaskCreate(monitor_task, "monitor", MON_TASK_STACK, (void *)ch_arg, MON_TASK_PRIO, &s_task) != pdPASS) {
        s_running = false;
        s_mode = MOD_MON_NONE;
        chimera_radio_release("monitor");
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

esp_err_t mod_monitor_stop(void)
{
    if (!s_running) {
        return ESP_OK;
    }
    s_cancel = true;
    return ESP_OK;
}

void mod_monitor_get_stats(mod_monitor_stats_t *out)
{
    if (out == NULL) {
        return;
    }
    memset(out, 0, sizeof(*out));
    out->running = s_running;
    out->done = s_done;
    out->mode = s_running ? s_mode : s_last_mode;
    out->secs = s_target_secs;
    out->total = s_total;
    out->mgmt = s_mgmt;
    out->ctrl = s_ctrl;
    out->data = s_data;
    out->beacon = s_beacon;
    out->probe_req = s_probe_req;
    out->deauth = s_deauth;
    out->disassoc = s_disassoc;
    out->eapol_frames = s_eapol_frames;
    if (out->mode == MOD_MON_EAPOL) {
        out->channel = s_target_ch;
        out->band = s_target_band;
    } else {
        out->channel = s_target_ch;
        out->band = 0;
    }
}

void mod_eapol_get_status(mod_eapol_info_t *out)
{
    if (out == NULL) {
        return;
    }
    memset(out, 0, sizeof(*out));
    out->running = s_running && s_mode == MOD_MON_EAPOL;
    out->done = s_done && (s_mode == MOD_MON_EAPOL || (!s_running && s_last_mode == MOD_MON_EAPOL));
    out->m1 = s_m1;
    out->m2 = s_m2;
    out->m3 = s_m3;
    out->m4 = s_m4;
    out->complete = (s_m1 && s_m2) || s_handshake_done > 0;
    out->frames = s_eapol_frames;
    memcpy(out->bssid, s_target_bssid, 6);
    out->channel = s_target_ch;
    out->band = s_target_band;
    out->secs = s_target_secs;
}

int mod_monitor_pcap_count(void)
{
    portENTER_CRITICAL(&s_lock);
    int n = s_pcap_count;
    portEXIT_CRITICAL(&s_lock);
    return n;
}

bool mod_monitor_pcap_copy(int idx, mod_monitor_pcap_frame_t *out)
{
    if (out == NULL) {
        return false;
    }
    bool ok = false;
    portENTER_CRITICAL(&s_lock);
    if (s_pcap != NULL && idx >= 0 && idx < s_pcap_count) {
        int slot = (s_pcap_head - s_pcap_count + idx + MOD_MONITOR_PCAP_MAX * 2) % MOD_MONITOR_PCAP_MAX;
        memcpy(out, &s_pcap[slot], sizeof(*out));
        ok = true;
    }
    portEXIT_CRITICAL(&s_lock);
    return ok;
}

int mod_detect_get_entries(mod_detect_entry_t *out, int max)
{
    if (out == NULL || max <= 0) {
        return 0;
    }
    portENTER_CRITICAL(&s_lock);
    int n = s_detect_count < max ? s_detect_count : max;
    memcpy(out, s_detect, (size_t)n * sizeof(*out));
    portEXIT_CRITICAL(&s_lock);
    return n;
}

/* ---------------- 三个工具的适配 ---------------- */

static esp_err_t eapol_run(int argc, char **argv)
{
    /* CLI: run wifi.eapol <bssid> <ch> <2.4g|5g> [secs] */
    if (argc >= 3) {
        uint8_t bssid[6];
        if (!chimera_mac_parse(argv[0], bssid)) {
            printf("usage: run wifi.eapol <bssid> <ch> <2.4g|5g> [secs]\n");
            return ESP_ERR_INVALID_ARG;
        }
        long ch = strtol(argv[1], NULL, 10);
        uint8_t band = (strcmp(argv[2], "5g") == 0 || strcmp(argv[2], "5") == 0) ? 1 : 0;
        if (strcmp(argv[2], "2.4g") != 0 && strcmp(argv[2], "2g") != 0 &&
            strcmp(argv[2], "2.4") != 0 && band != 1) {
            printf("err: band must be 2.4g or 5g\n");
            return ESP_ERR_INVALID_ARG;
        }
        if (!radio_core_channel_valid((radio_band_t)band, (uint8_t)ch)) {
            printf("err: invalid channel\n");
            return ESP_ERR_INVALID_ARG;
        }
        uint16_t secs = 30;
        if (argc >= 4 && argv[3][0] >= '0' && argv[3][0] <= '9') {
            long s = strtol(argv[3], NULL, 10);
            if (s < 0 || s > 3600) {
                return ESP_ERR_INVALID_ARG;
            }
            secs = (uint16_t)s;
        }
        mod_eapol_configure(bssid, (uint8_t)ch, band, secs);
    } else if (!s_target_configured) {
        printf("usage: run wifi.eapol <bssid> <ch> <2.4g|5g> [secs]\n");
        return ESP_ERR_INVALID_ARG;
    }
    return mod_monitor_start(MOD_MON_EAPOL);
}

static esp_err_t detect_run(int argc, char **argv)
{
    /* CLI: run detect.deauth [ch]  （不带 ch 用当前 AP 信道） */
    uint8_t ch = 0;
    if (argc >= 1) {
        long v = strtol(argv[0], NULL, 10);
        if (v >= 1 && v <= 13) {
            ch = (uint8_t)v;
        }
    } else if (s_target_ch >= 1 && s_target_ch <= 13) {
        ch = s_target_ch;
    }
    if (ch == 0) {
        chimera_settings_t cfg;
        chimera_settings_load(&cfg);
        ch = cfg.ap_channel;
    }
    s_target_ch = ch;
    s_target_band = 0;
    s_target_secs = 0;
    return mod_monitor_start(MOD_MON_DETECT);
}

static esp_err_t monitor_run(int argc, char **argv)
{
    uint8_t ch = 0;
    if (argc >= 1) {
        long v = strtol(argv[0], NULL, 10);
        if (v >= 1 && v <= 13) {
            ch = (uint8_t)v;
        }
    } else if (s_target_ch >= 1 && s_target_ch <= 13) {
        ch = s_target_ch;
    }
    if (ch == 0) {
        chimera_settings_t cfg;
        chimera_settings_load(&cfg);
        ch = cfg.ap_channel;
    }
    s_target_ch = ch;
    s_target_band = 0;
    s_target_secs = 0;
    return mod_monitor_start(MOD_MON_MONITOR);
}

static esp_err_t mon_status(char *out, size_t out_len)
{
    const char *state = "idle";
    if (s_running) {
        state = s_cancel ? "stopping" : "running";
    } else if (s_done) {
        state = "done";
    }
    snprintf(out, out_len, "%s", state);
    return ESP_OK;
}

const chimera_tool_t chimera_tool_wifi_eapol = {
    .name = "wifi.eapol",
    .summary = "EAPOL 四次握手监听（M1-M4 识别，仅收不发）",
    .category = CHIMERA_CAT_DETECT,
    .caps = CHIMERA_CAP_WIFI_2G | CHIMERA_CAP_WIFI_5G,
    .init = NULL,
    .run = eapol_run,
    .stop = mod_monitor_stop,
    .status = mon_status,
    .deinit = NULL,
};

const chimera_tool_t chimera_tool_detect_deauth = {
    .name = "detect.deauth",
    .summary = "Deauth/Disassoc 检测（统计发送源与次数）",
    .category = CHIMERA_CAT_DETECT,
    .caps = CHIMERA_CAP_WIFI_2G,
    .init = NULL,
    .run = detect_run,
    .stop = mod_monitor_stop,
    .status = mon_status,
    .deinit = NULL,
};

const chimera_tool_t chimera_tool_wifi_monitor = {
    .name = "wifi.monitor",
    .summary = "全信道/单信道帧类型监听统计（管理/控制/数据/Beacon/Probe/Deauth）",
    .category = CHIMERA_CAT_DETECT,
    .caps = CHIMERA_CAP_WIFI_2G,
    .init = NULL,
    .run = monitor_run,
    .stop = mod_monitor_stop,
    .status = mon_status,
    .deinit = NULL,
};