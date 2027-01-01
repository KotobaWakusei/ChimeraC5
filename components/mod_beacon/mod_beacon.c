#include "mod_beacon.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_err.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "chimera_radio.h"
#include "chimera_settings.h"
#include "radio_core.h"
#include "sysmon.h"

#define BEACON_TASK_STACK 3072
#define BEACON_TASK_PRIO  5
#define BEACON_MAX_FRAME  220   /* v0.16.7：加 HT Capabilities/Operation 后最长约 163B（SSID 32 + RSN） */

static const char *TAG = "beacon";

static const char *const s_preset_ssids[] = {
    "Free WiFi", "Starbucks WiFi", "eduroam", "Starlink",
    "ChinaNet-5G", "CMCC-Free", "KFC FREE WIFI", "McDonalds",
    "Hotel_Guest", "Airport_WiFi", "iPhone", "AndroidAP",
    "TP-LINK_5G", "HUAWEI-2.4G", "Xiaomi_Router", "Office-Guest",
    "Home_Network", "Linksys", "NETGEAR", "Printer-01",
    "CCTV_CAM", "IoT_Device", "Test-AP", "Get Free WiFi",
};
#define PRESET_COUNT ((int)(sizeof(s_preset_ssids) / sizeof(s_preset_ssids[0])))

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static mod_beacon_status_t s_st;
static volatile bool s_cancel = false;
static volatile bool s_busy = false;
static TaskHandle_t s_task = NULL;
static uint8_t s_channel = 6;
static uint8_t s_band = 0; /* 0 = 2.4g, 1 = 5g */
static uint8_t s_mode = 0;
static uint16_t s_interval_ms = 50;
static uint16_t s_secs = 30;

void mod_beacon_get_status(mod_beacon_status_t *out)
{
    portENTER_CRITICAL(&s_lock);
    *out = s_st;
    portEXIT_CRITICAL(&s_lock);
}

void mod_beacon_configure(uint8_t channel, uint8_t mode, uint16_t interval_ms, uint16_t secs)
{
    /* v0.16.3：支持 5GHz。信道 <= 14 视为 2.4G，>= 32 视为 5G（与 radio_core 一致）。 */
    uint8_t band = (channel >= 32) ? 1 : 0;
    if (!radio_core_channel_valid((radio_band_t)band, channel)) {
        channel = 6;
        band = 0;
    }
    if (interval_ms < 10) {
        interval_ms = 10;
    }
    if (interval_ms > 1000) {
        interval_ms = 1000;
    }
    s_channel = channel;
    s_band = band;
    s_mode = mode ? 1 : 0;
    s_interval_ms = interval_ms;
    s_secs = secs;
    portENTER_CRITICAL(&s_lock);
    s_st.channel = channel;
    s_st.band = band;
    s_st.mode = s_mode;
    s_st.interval_ms = interval_ms;
    s_st.secs = secs;
    portEXIT_CRITICAL(&s_lock);
}

/*
 * v0.10.0：Beacon 池。
 * 旧实现每条 Beacon 都重新随机 BSSID/SSID，同一个伪 AP 只出现一次，扫描端/手机
 * 很容易把它当成噪声丢掉；而且每个 BSSID 只发 1 帧，形不成“持续存在的 AP 列表”。
 * 现在维护 24 个槽位：每个伪 AP 用固定 BSSID 连续发 BEACON_SLOT_TTL 帧后再换新身份，
 * 轮转一轮是 24 帧，因此任意时刻都有 24 个可重复观测的伪 AP，同时仍持续制造新 AP。
 */
#define BEACON_POOL_SIZE 24
#define BEACON_SLOT_TTL  16

typedef struct {
    uint8_t  bssid[6];
    char     ssid[33];
    uint8_t  ssid_len;
    uint16_t seq;
    uint8_t  sent;      /* 当前身份已发送的 Beacon 数 */
    bool     used;      /* false = 下一次轮到该槽位时重新生成身份 */
} beacon_slot_t;

static beacon_slot_t s_pool[BEACON_POOL_SIZE];

/*
 * v0.16.1：厂商风格随机 SSID。
 * 纯随机字母串（老实现）在扫描列表里一眼就是伪 AP；这里按真实路由器/热点的命名
 * 习惯生成（ChinaNet-xxxx、CMCC-xxxx、TP-LINK_xxxx、HUAWEI-xxxx、Xiaomi_xxxx 等），
 * 让伪造的 24 个伪 AP 看起来像一片真实邻居网络。仍带随机后缀，不会与真实 AP 重名。
 */
static void make_vendor_ssid(char *out, uint8_t *out_len)
{
    static const char cs36[] = "abcdefghijklmnopqrstuvwxyz0123456789";
    static const char cs_hex[] = "0123456789ABCDEF";
    struct {
        const char *prefix;
        uint8_t     suffix_len;
        bool        upper_hex;
    } const tmpl[] = {
        { "ChinaNet-",   4, true  }, { "ChinaNet-",  4, false },
        { "CMCC-",       4, true  }, { "CMCC-",      4, false },
        { "TP-LINK_",    6, true  }, { "TP-LINK_",   4, true  },
        { "HUAWEI-",     4, false }, { "HUAWEI-",    4, true  },
        { "Xiaomi_",     4, false }, { "Xiaomi_",    4, true  },
        { "Redmi_",      4, true  }, { "HONOR_",     4, true  },
        { "ZTE-",        4, true  }, { "MERCURY_",   4, true  },
        { "Ruijie-",     4, false }, { "Tenda_",     4, true  },
        { "FAST_",       4, true  }, { "DIRECT-",    4, false },
        { "H3C-",        4, false }, { "asus-",      4, true  },
        { "AndroidAP_",  4, false }, { "iPhone",     3, true  },
        { "HiWiFi_",     4, false }, { "Switch_",    4, true  },
    };
    const int n_tmpl = (int)(sizeof(tmpl) / sizeof(tmpl[0]));
    /* 80% 走厂商模板，20% 保留纯随机串（避免模式过于整齐反而可疑） */
    if ((esp_random() % 10u) < 8u) {
        int t = (int)(esp_random() % (uint32_t)n_tmpl);
        size_t plen = strlen(tmpl[t].prefix);
        if (plen > 24) {
            plen = 24;
        }
        memcpy(out, tmpl[t].prefix, plen);
        const char *alpha = tmpl[t].upper_hex ? cs_hex : cs36;
        size_t alen = strlen(alpha);
        uint8_t slen = tmpl[t].suffix_len;
        for (uint8_t i = 0; i < slen; i++) {
            out[plen + i] = alpha[esp_random() % alen];
        }
        *out_len = (uint8_t)(plen + slen);
        return;
    }
    static const char cs[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_";
    int n = 4 + (int)(esp_random() % 17u); /* 4..20 */
    for (int i = 0; i < n; i++) {
        out[i] = cs[esp_random() % (sizeof(cs) - 1)];
    }
    *out_len = (uint8_t)n;
}

static void slot_seed_random(beacon_slot_t *slot)
{
    make_vendor_ssid(slot->ssid, &slot->ssid_len);
    esp_fill_random(slot->bssid, 6);
    slot->bssid[0] = (uint8_t)((slot->bssid[0] & 0xfe) | 0x02); /* 本地管理、单播 */
    slot->seq = 0;
    slot->sent = 0;
    slot->used = true;
}

static void slot_seed_preset(beacon_slot_t *slot, int preset_idx)
{
    const char *name = s_preset_ssids[preset_idx % PRESET_COUNT];
    size_t n = strlen(name);
    if (n > sizeof(slot->ssid)) {
        n = sizeof(slot->ssid);
    }
    memcpy(slot->ssid, name, n);
    slot->ssid_len = (uint8_t)n;
    /* 每个预设 SSID 固定一个本地管理 MAC（02:xx:...），与旧实现一致 */
    uint32_t h = (uint32_t)(preset_idx % PRESET_COUNT + 1) * 2654435761u;
    slot->bssid[0] = 0x02;
    memcpy(&slot->bssid[1], &h, 4);
    slot->bssid[5] = (uint8_t)(h >> 8);
    slot->seq = 0;
    slot->sent = 0;
    slot->used = true;
}

/* 按绝对截止时间休眠（1000Hz tick，向上取整到 1ms） */
static void delay_until_us(int64_t deadline_us)
{
    int64_t remain = deadline_us - esp_timer_get_time();
    if (remain <= 0) {
        return;
    }
    uint32_t ms = (uint32_t)((remain + 999) / 1000);
    vTaskDelay(pdMS_TO_TICKS(ms));
}

static void stats_flush(uint32_t *ok, uint32_t *fail)
{
    portENTER_CRITICAL(&s_lock);
    s_st.sent += *ok;
    s_st.failed += *fail;
    *ok = 0;
    *fail = 0;
    portEXIT_CRITICAL(&s_lock);
}

static void stats_print(void)
{
    uint32_t sent_total, failed_total;
    portENTER_CRITICAL(&s_lock);
    sent_total = s_st.sent;
    failed_total = s_st.failed;
    portEXIT_CRITICAL(&s_lock);
    printf("EVT:beacon.stat:{\"sent\":%lu,\"failed\":%lu}\n",
           (unsigned long)sent_total, (unsigned long)failed_total);
}

static size_t build_beacon(uint8_t *f, const uint8_t *bssid, const char *ssid, uint8_t ssid_len,
                           uint8_t channel, uint16_t seq, bool wpa2)
{
    size_t p = 0;
    /* 缓冲固定为 BEACON_MAX_FRAME；v0.16.7 加入 HT IE 后最长约 163B，旧写法只清 116B，
     * 虽然每个字节后面都显式赋值，但把清空范围与缓冲对齐更稳妥（duration 等零值字段依赖它）。 */
    memset(f, 0, BEACON_MAX_FRAME);
    f[0] = 0x80; /* beacon */
    f[1] = 0x00;
    memset(&f[4], 0xff, 6);       /* DA broadcast */
    memcpy(&f[10], bssid, 6);     /* SA */
    memcpy(&f[16], bssid, 6);     /* BSSID */
    f[22] = (uint8_t)(seq << 4);  /* seq ctrl low (en_sys_seq 会覆盖) */
    f[23] = (uint8_t)(seq >> 4);
    p = 24;
    /* timestamp: 0 */
    memset(&f[p], 0, 8);
    p += 8;
    f[p++] = 0x64; /* beacon interval 100 TU */
    f[p++] = 0x00;
    /* capability: ESS + Privacy(bit4)。带 RSN IE 时必须置 Privacy，否则扫描端
     * 既看不到加密标记也不会把它当作 WPA2 网络（v0.16.2）。 */
    f[p++] = (uint8_t)(0x01 | (wpa2 ? 0x10 : 0x00));
    f[p++] = 0x04;
    /* SSID IE */
    f[p++] = 0x00;
    f[p++] = ssid_len;
    if (ssid_len > 0) {
        memcpy(&f[p], ssid, ssid_len);
        p += ssid_len;
    }
    /* Supported rates */
    f[p++] = 0x01;
    f[p++] = 0x08;
    f[p++] = 0x82; f[p++] = 0x84; f[p++] = 0x8b; f[p++] = 0x96;
    f[p++] = 0x0c; f[p++] = 0x12; f[p++] = 0x18; f[p++] = 0x24;
    /* DS parameter */
    f[p++] = 0x03;
    f[p++] = 0x01;
    f[p++] = channel;
    /* TIM */
    f[p++] = 0x05;
    f[p++] = 0x04;
    f[p++] = 0x00; f[p++] = 0x01; f[p++] = 0x00; f[p++] = 0x00;
    /*
     * v0.16.2：可选 RSN IE（WPA2-PSK + CCMP），让伪 AP 在扫描列表里显示为加密网络。
     * 真实环境里开放 AP 占比很低，纯开放伪 AP 一眼可疑，且现代手机会对开放网络告警。
     * 结构：ID 0x30 | len 0x14 | ver 1 | group CCMP | pairwise cnt 1 + CCMP |
     *       AKM cnt 1 + PSK | RSN caps 0      —— 共 22 字节。
     */
    if (wpa2) {
        f[p++] = 0x30; /* RSN element */
        f[p++] = 20;
        f[p++] = 0x01; f[p++] = 0x00;             /* version 1 */
        f[p++] = 0x00; f[p++] = 0x0f; f[p++] = 0xac; f[p++] = 0x04; /* group: CCMP */
        f[p++] = 0x01; f[p++] = 0x00;             /* pairwise count 1 */
        f[p++] = 0x00; f[p++] = 0x0f; f[p++] = 0xac; f[p++] = 0x04; /* CCMP */
        f[p++] = 0x01; f[p++] = 0x00;             /* AKM count 1 */
        f[p++] = 0x00; f[p++] = 0x0f; f[p++] = 0xac; f[p++] = 0x02; /* PSK */
        f[p++] = 0x00; f[p++] = 0x00;             /* RSN capabilities */
    }
    /*
     * v0.16.7：HT Capabilities(45, 26B) + HT Operation(61, 22B)，让伪 AP 在扫描端
     * 显示为 802.11n 能力（现代路由器几乎都带 HT IE；只发 legacy rates 的 AP 会显得老旧）。
     * HT Cap 用真实 AP 的常见组合：20/40MHz、SGI20/40、A-MPDU、MCS0-7（1 空间流）。
     * HT Operation 的 primary channel 跟随实际发射信道。
     */
    f[p++] = 0x2d; /* HT Capabilities */
    f[p++] = 26;
    f[p++] = 0x6c; f[p++] = 0x09;                         /* HT cap info */
    f[p++] = 0x1b;                                        /* A-MPDU params */
    for (int i = 0; i < 16; i++) {                        /* supported MCS set */
        f[p++] = (i < 2) ? 0xff : 0x00;
    }
    f[p++] = 0x00; f[p++] = 0x00;                         /* HT extended caps */
    f[p++] = 0x00; f[p++] = 0x00; f[p++] = 0x00; f[p++] = 0x00; /* TX beamforming */
    f[p++] = 0x00;                                        /* ASEL */
    f[p++] = 0x3d; /* HT Operation */
    f[p++] = 22;
    f[p++] = channel;                                     /* primary channel */
    for (int i = 0; i < 5; i++) {                         /* HT operation info */
        f[p++] = 0x00;
    }
    for (int i = 0; i < 16; i++) {                        /* basic MCS set */
        f[p++] = 0x00;
    }
    return p;
}

static void beacon_task(void *arg)
{
    (void)arg;

    bool ch_ok = false;
    /* v0.16.3：按目标信道切 band（2.4G / 5G），5G Beacon 是 C5 双频的独有能力 */
    /* v0.16.5：分别记录 band 与 channel 的错误码——上一版把 set_channel 的返回值
     * 丢掉了，导致 5G ch149 失败时错误事件里打印 err:"ESP_OK"，误导排查。 */
    esp_err_t err = ESP_OK; /* TX 结果复用（循环内赋值） */
    esp_err_t err_band = radio_core_set_band((radio_band_t)s_band);
    esp_err_t err_ch = (err_band == ESP_OK) ? radio_core_set_channel(s_channel) : err_band;
    uint8_t channel = s_channel;
    /*
     * v0.16.6：目标信道被地区规则拒绝时自动回退到同频段的常用信道。
     * 实机在 5G ch149/ch157 上得到 ESP_ERR_INVALID_ARG（UNII-3 不可用），旧版本整段失败、
     * 用户只看到 error。现在先试同频段的 1/6/11（2.4G）或 36/40/44/48（5G），
     * 成功就继续用该信道发 Beacon，并打印 EVT:beacon.fallback 提示实际信道。
     */
    if (err_band == ESP_OK && err_ch != ESP_OK) {
        static const uint8_t fb_2g[] = {1, 6, 11, 3, 9};
        static const uint8_t fb_5g[] = {36, 40, 44, 48};
        const uint8_t *fb = (s_band == 0) ? fb_2g : fb_5g;
        const int nfb = (s_band == 0) ? (int)(sizeof(fb_2g)) : (int)(sizeof(fb_5g));
        for (int i = 0; i < nfb; i++) {
            if (fb[i] == s_channel) {
                continue;
            }
            if (radio_core_set_channel(fb[i]) == ESP_OK) {
                channel = fb[i];
                err_ch = ESP_OK;
                printf("EVT:beacon.fallback:{\"want\":%u,\"use\":%u}\n",
                       (unsigned)s_channel, (unsigned)channel);
                break;
            }
        }
    }
    if (err_band == ESP_OK && err_ch == ESP_OK) {
        ch_ok = true;
    } else {
        esp_err_t setup_err = (err_band != ESP_OK) ? err_band : err_ch;
        ESP_LOGE(TAG, "set band/channel %u (band %u) failed", (unsigned)s_channel, (unsigned)s_band);
        /*
         * v0.16.4：切换 band/信道失败时不能静默返回 0 帧。实机发现 5G ch149 在本板
         * 被驱动/地区规则拒绝，旧实现会立刻“done”且 sent=0，用户以为成功。
         * 现在打印明确错误事件，且任务状态记为 error（WebUI/桌面都能显示）。
         */
        printf("EVT:beacon.error:{\"ch\":%u,\"band\":%u,\"err\":\"%s\",\"err_band\":\"%s\"}\n",
               (unsigned)s_channel, (unsigned)s_band, esp_err_to_name(setup_err), esp_err_to_name(err_band));
    }

    uint8_t frame[BEACON_MAX_FRAME];
    uint8_t mode = s_mode;
    chimera_settings_t sc;
    chimera_settings_load(&sc);
    const bool wpa2 = (sc.beacon_rsn != 0); /* 默认伪装 WPA2-PSK（带 RSN IE + Privacy 位） */
    const int64_t interval_us = (int64_t)s_interval_ms * 1000LL;
    uint32_t ok = 0, fail = 0;
    int preset_next = 0;
    int slot_idx = 0;
    int consecutive_fail = 0;
    bool any_ok = false;
    esp_err_t fatal_err = ESP_OK;
    bool thermal_stop = false;

    for (int i = 0; i < BEACON_POOL_SIZE; i++) {
        s_pool[i].used = false;
        s_pool[i].sent = 0;
        s_pool[i].seq = 0;
    }

    int64_t start_us = esp_timer_get_time();
    int64_t end_us = s_secs ? (start_us + (int64_t)s_secs * 1000000LL) : 0;
    int64_t next_stat_us = start_us + 1000000LL;
    int64_t next_tx_us = start_us;

    while (!s_cancel && ch_ok && (end_us == 0 || esp_timer_get_time() < end_us)) {
        sysmon_thermal_action_t th = sysmon_thermal_guard(NULL);
        if (th == SYSMON_THERMAL_STOP) {
            thermal_stop = true;
            break;
        }
        beacon_slot_t *slot = &s_pool[slot_idx];
        if (!slot->used) {
            if (mode == 1) {
                slot_seed_preset(slot, preset_next);
                preset_next++;
            } else {
                slot_seed_random(slot);
            }
        }

        size_t len = build_beacon(frame, slot->bssid, slot->ssid, slot->ssid_len, channel, slot->seq++, wpa2);
        err = esp_wifi_80211_tx(WIFI_IF_AP, frame, (int)len, true);
        if (err == ESP_OK) {
            ok++;
            any_ok = true;
            consecutive_fail = 0;
        } else {
            fail++;
            consecutive_fail++;
            /* 快速失败：从未成功且驱动拒帧时立即停止，避免刷日志 */
            if (!any_ok && (err == ESP_ERR_INVALID_ARG || consecutive_fail >= 2)) {
                fatal_err = err;
                /* 仍然更新槽位，然后退出循环 */
                slot->sent++;
                break;
            }
        }
        slot->sent++;
        if (slot->sent >= BEACON_SLOT_TTL) {
            /* 该身份已稳定出现 TTL 次；轮到下一圈再换新 SSID/BSSID（预设模式固定同一个） */
            slot->used = false;
        }
        slot_idx++;
        if (slot_idx >= BEACON_POOL_SIZE) {
            slot_idx = 0;
        }

        int64_t now = esp_timer_get_time();
        if (now >= next_stat_us) {
            stats_flush(&ok, &fail);
            stats_print();
            next_stat_us = now + 1000000LL;
        }
        int64_t step_us = interval_us * ((th == SYSMON_THERMAL_THROTTLE) ? 4 : 1);
        next_tx_us += step_us;
        if (next_tx_us <= now) {
            next_tx_us = now + step_us;
        }
        if (end_us != 0 && next_tx_us >= end_us) {
            break;
        }
        delay_until_us(next_tx_us);
    }

    stats_flush(&ok, &fail);
    if (fatal_err != ESP_OK) {
        ESP_LOGE(TAG, "raw Beacon TX rejected by driver (%s) - aborting", esp_err_to_name(fatal_err));
        printf("EVT:beacon.unsupported:{\"err\":\"%s\"}\n", esp_err_to_name(fatal_err));
    }
    stats_print();
    if (thermal_stop) {
        printf("EVT:beacon.thermal:{\"state\":\"stopped\"}\n");
    }
    const bool setup_failed = !ch_ok;
    bool cancelled = s_cancel || thermal_stop;
    (void)radio_core_restore_default_ap();

    portENTER_CRITICAL(&s_lock);
    s_st.running = false;
    s_st.done = true;
    s_cancel = false;
    portEXIT_CRITICAL(&s_lock);
    printf("EVT:task.state:{\"tool\":\"wifi.beacon\",\"state\":\"%s\"}\n",
           setup_failed ? "error" : (cancelled ? "cancelled" : "done"));
    chimera_radio_release("wifi.beacon");
    portENTER_CRITICAL(&s_lock);
    s_busy = false;
    s_task = NULL;
    portEXIT_CRITICAL(&s_lock);
    vTaskDelete(NULL);
}

static esp_err_t beacon_run(int argc, char **argv)
{
    /* CLI：run wifi.beacon [ch] [secs] [interval_ms] [mode 0|1] [--authorized] */
    if (argc >= 1) {
        long ch = strtol(argv[0], NULL, 10);
        /* v0.16.3：允许 1-14（2.4G）或 32-177（5G） */
        if (ch < 1 || ch > 177 ||
            !radio_core_channel_valid((radio_band_t)(ch >= 32 ? 1 : 0), (uint8_t)ch)) {
            printf("usage: run wifi.beacon [ch 1-14|32-177] [secs] [interval_ms] [mode 0|1] [--authorized]\n");
            return ESP_ERR_INVALID_ARG;
        }
        chimera_settings_t sc;
        chimera_settings_load(&sc);
        long secs = 30;
        long itv = (sc.beacon_interval_ms >= 10 && sc.beacon_interval_ms <= 1000) ? sc.beacon_interval_ms : 50;
        int consumed = 1;
        if (argc >= 2 && argv[1][0] >= '0' && argv[1][0] <= '9') {
            secs = strtol(argv[1], NULL, 10);
            consumed++;
        }
        if (argc >= 3 && argv[2][0] >= '0' && argv[2][0] <= '9') {
            itv = strtol(argv[2], NULL, 10);
            consumed++;
        }
        long mode = s_mode;
        if (argc >= 4 && argv[3][0] >= '0' && argv[3][0] <= '9') {
            mode = strtol(argv[3], NULL, 10);
            consumed++;
        }
        (void)consumed;
        if (secs < 0 || secs > 3600 || itv < 10 || itv > 1000 || (mode != 0 && mode != 1)) {
            printf("usage: run wifi.beacon [ch 1-14|32-177] [secs] [interval_ms] [mode 0|1] [--authorized]\n");
            return ESP_ERR_INVALID_ARG;
        }
        mod_beacon_configure((uint8_t)ch, (uint8_t)mode, (uint16_t)itv, (uint16_t)secs);
    }

    if (s_busy) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!radio_core_is_ready()) {
        esp_err_t e = radio_core_init();
        if (e != ESP_OK) {
            return e;
        }
    }
    if (!chimera_radio_claim("wifi.beacon")) {
        return ESP_ERR_INVALID_STATE;
    }

    portENTER_CRITICAL(&s_lock);
    if (s_busy) {
        portEXIT_CRITICAL(&s_lock);
        return ESP_ERR_INVALID_STATE;
    }
    s_busy = true;
    s_cancel = false;
    s_st.running = true;
    s_st.done = false;
    s_st.sent = 0;
    s_st.failed = 0;
    portEXIT_CRITICAL(&s_lock);

    if (xTaskCreate(beacon_task, "beacon", BEACON_TASK_STACK, NULL, BEACON_TASK_PRIO, &s_task) != pdPASS) {
        portENTER_CRITICAL(&s_lock);
        s_busy = false;
        s_st.running = false;
        portEXIT_CRITICAL(&s_lock);
        chimera_radio_release("wifi.beacon");
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

esp_err_t mod_beacon_stop(void)
{
    if (!s_busy) {
        return ESP_OK;
    }
    s_cancel = true;
    return ESP_OK;
}

static esp_err_t beacon_status(char *out, size_t out_len)
{
    const char *state = s_busy ? (s_cancel ? "stopping" : "running") : (s_st.done ? "done" : "idle");
    snprintf(out, out_len, "%s", state);
    return ESP_OK;
}

const chimera_tool_t chimera_tool_wifi_beacon = {
    .name = "wifi.beacon",
    .summary = "Beacon 泛洪（随机/预设 SSID 伪造，仅授权网络）",
    .category = CHIMERA_CAT_WIFI,
    .caps = CHIMERA_CAP_WIFI_2G | CHIMERA_CAP_ACTIVE,
    .init = NULL,
    .run = beacon_run,
    .stop = mod_beacon_stop,
    .status = beacon_status,
    .deinit = NULL,
};
