#include "radio_core.h"

#include <stdio.h>
#include <string.h>

#include "esp_err.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"

#include "chimera_settings.h"

static const char *TAG = "radio_core";

static bool s_ready = false;
static radio_band_t s_band = RADIO_BAND_2G;
static uint8_t s_channel = 1;
static esp_netif_t *s_ap_netif = NULL;
static int8_t s_tx_power_raw = 84;
static uint8_t s_ap_channel = 6;      /* SoftAP 当前应工作的信道（设置里的 ap_channel） */
static bool s_ap_configured = false;  /* 是否已经通过 radio_core_start_ap 配置过 AP */

bool radio_core_channel_valid(radio_band_t band, uint8_t channel)
{
    if (band == RADIO_BAND_2G) {
        return channel >= 1 && channel <= 14;
    }
    /* 5 GHz 常见信道范围（UNII-1/2/3）；具体可否使用由 esp_wifi 按地区/DFS 再校验 */
    return channel >= 32 && channel <= 177;
}

const char *radio_core_band_name(radio_band_t band)
{
    return (band == RADIO_BAND_5G) ? "5g" : "2.4g";
}

const char *radio_core_ap_auth_name(radio_ap_auth_t auth)
{
    switch (auth) {
    case RADIO_AP_AUTH_OPEN:           return "open";
    case RADIO_AP_AUTH_WPA2_PSK:       return "wpa2";
    case RADIO_AP_AUTH_WPA2_WPA3_PSK:  return "wpa2_wpa3";
    case RADIO_AP_AUTH_WPA3_PSK:       return "wpa3";
    default:                           return "wpa2";
    }
}

bool radio_core_ap_auth_from_name(const char *name, radio_ap_auth_t *out)
{
    if (name == NULL || out == NULL) {
        return false;
    }
    if (strcmp(name, "open") == 0) {
        *out = RADIO_AP_AUTH_OPEN;
    } else if (strcmp(name, "wpa2") == 0) {
        *out = RADIO_AP_AUTH_WPA2_PSK;
    } else if (strcmp(name, "wpa2_wpa3") == 0 || strcmp(name, "wpa2-wpa3") == 0 ||
               strcmp(name, "wpa2/wpa3") == 0 || strcmp(name, "transition") == 0) {
        *out = RADIO_AP_AUTH_WPA2_WPA3_PSK;
    } else if (strcmp(name, "wpa3") == 0 || strcmp(name, "sae") == 0) {
        *out = RADIO_AP_AUTH_WPA3_PSK;
    } else {
        return false;
    }
    return true;
}

esp_err_t radio_core_init(void)
{
    if (s_ready) {
        return ESP_OK;
    }

    esp_err_t err = esp_netif_init();
    if (err != ESP_OK) {
        return err;
    }

    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }

    if (esp_netif_create_default_wifi_sta() == NULL) {
        ESP_LOGE(TAG, "esp_netif_create_default_wifi_sta failed");
        return ESP_FAIL;
    }

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    err = esp_wifi_init(&cfg);
    if (err != ESP_OK) {
        return err;
    }

    err = esp_wifi_set_storage(WIFI_STORAGE_RAM);
    if (err != ESP_OK) {
        return err;
    }

    err = esp_wifi_set_mode(WIFI_MODE_STA);
    if (err != ESP_OK) {
        return err;
    }

    err = esp_wifi_start();
    if (err != ESP_OK) {
        return err;
    }

    /* ESP32-C5：默认先切到 2.4G-only；扫描时按 band 逐轮切换 */
    err = esp_wifi_set_band_mode(WIFI_BAND_MODE_2G_ONLY);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_wifi_set_band_mode failed: %s", esp_err_to_name(err));
        return err;
    }

    s_band = RADIO_BAND_2G;
    s_channel = 1;
    s_ready = true;
    radio_core_tune_max_perf();
    ESP_LOGI(TAG, "wifi ready (ESP32-C5 dual-band, band switched per operation)");
    return ESP_OK;
}

bool radio_core_is_ready(void)
{
    return s_ready;
}

esp_err_t radio_core_start_ap(const char *ssid, const char *password, uint8_t channel,
                              radio_ap_auth_t auth, uint8_t max_conn, bool hidden)
{
    if (!s_ready) {
        return ESP_ERR_INVALID_STATE;
    }
    if (ssid == NULL || password == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!radio_core_channel_valid(RADIO_BAND_2G, channel)) {
        return ESP_ERR_INVALID_ARG;
    }

    size_t pass_len = strlen(password);
    wifi_auth_mode_t ap_auth = WIFI_AUTH_OPEN;
    switch (auth) {
    case RADIO_AP_AUTH_OPEN:
        ap_auth = WIFI_AUTH_OPEN;
        break;
    case RADIO_AP_AUTH_WPA2_PSK:
        ap_auth = (pass_len >= 8 && pass_len <= 63) ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
        break;
    case RADIO_AP_AUTH_WPA2_WPA3_PSK:
        ap_auth = (pass_len >= 8 && pass_len <= 63) ? WIFI_AUTH_WPA2_WPA3_PSK : WIFI_AUTH_OPEN;
        break;
    case RADIO_AP_AUTH_WPA3_PSK:
        ap_auth = (pass_len >= 8 && pass_len <= 63) ? WIFI_AUTH_WPA3_PSK : WIFI_AUTH_OPEN;
        break;
    default:
        return ESP_ERR_INVALID_ARG;
    }

    if (s_ap_netif == NULL) {
        s_ap_netif = esp_netif_create_default_wifi_ap();
        if (s_ap_netif == NULL) {
            ESP_LOGE(TAG, "esp_netif_create_default_wifi_ap failed");
            return ESP_FAIL;
        }
    }

    wifi_config_t ap_cfg = {0};
    snprintf((char *)ap_cfg.ap.ssid, sizeof(ap_cfg.ap.ssid), "%s", ssid);
    ap_cfg.ap.ssid_len = (uint8_t)strlen((char *)ap_cfg.ap.ssid);
    snprintf((char *)ap_cfg.ap.password, sizeof(ap_cfg.ap.password), "%s", password);
    ap_cfg.ap.channel = channel;
    ap_cfg.ap.max_connection = (max_conn >= 1 && max_conn <= 4) ? max_conn : 2;
    ap_cfg.ap.ssid_hidden = hidden ? 1 : 0;
    ap_cfg.ap.authmode = ap_auth;
    /* WPA3-Personal 必须开启 PMF；WPA2/WPA3 过渡模式允许无 PMF 的旧客户端接入 */
    ap_cfg.ap.pmf_cfg.capable = (ap_auth != WIFI_AUTH_OPEN);
    ap_cfg.ap.pmf_cfg.required = (ap_auth == WIFI_AUTH_WPA3_PSK);
    /* SAE PWE 同时支持 H2E 与 Hunting-and-Pecking，兼容更多客户端 */
    if (ap_auth == WIFI_AUTH_WPA3_PSK || ap_auth == WIFI_AUTH_WPA2_WPA3_PSK) {
        ap_cfg.ap.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    }

    esp_err_t err = esp_wifi_set_mode(WIFI_MODE_APSTA);
    if (err != ESP_OK) {
        return err;
    }

    /*
     * 必须先切回 2.4G 再下发 AP 配置：如果当前是 5G-only（例如刚做完 5G 扫描），
     * 带 2.4G 信道的 esp_wifi_set_config(WIFI_IF_AP) 会被驱动拒绝并打印
     * "Channel number 6 (2G) is not supported in current band mode (5G_only)"。
     * 旧顺序（set_config 在切 band 之前）会让 wifi.scan 结束后的热点恢复失败：
     * AP 配置没写进去、band 也还停在 5G（实测于 v0.9.0）。
     */
    if (s_band != RADIO_BAND_2G) {
        err = radio_core_set_band(RADIO_BAND_2G);
        if (err != ESP_OK) {
            return err;
        }
    }

    err = esp_wifi_set_config(WIFI_IF_AP, &ap_cfg);
    if (err != ESP_OK) {
        return err;
    }

    err = esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);
    if (err != ESP_OK) {
        return err;
    }

    s_channel = channel;
    s_ap_channel = channel;
    s_ap_configured = true;
    return ESP_OK;
}

esp_err_t radio_core_set_band(radio_band_t band)
{
    if (!s_ready) {
        return ESP_ERR_INVALID_STATE;
    }
    if (band != RADIO_BAND_2G && band != RADIO_BAND_5G) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = esp_wifi_set_band_mode(band == RADIO_BAND_5G ? WIFI_BAND_MODE_5G_ONLY
                                                                  : WIFI_BAND_MODE_2G_ONLY);
    if (err != ESP_OK) {
        return err;
    }

    s_band = band;
    /* 切 band 后 esp_wifi 会分配默认信道：2.4G -> 1，5G -> 36 */
    s_channel = (band == RADIO_BAND_5G) ? 36 : 1;
    return ESP_OK;
}

esp_err_t radio_core_set_channel(uint8_t channel)
{
    if (!s_ready) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!radio_core_channel_valid(s_band, channel)) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);
    if (err != ESP_OK) {
        return err;
    }

    s_channel = channel;
    return ESP_OK;
}

radio_band_t radio_core_get_band(void)
{
    return s_band;
}

uint8_t radio_core_get_channel(void)
{
    return s_channel;
}


void radio_core_tune_max_perf(void)
{
    /* 省电关闭：接收/发送全速（modem sleep 会让收包延迟和吞吐变差） */
    esp_err_t err = esp_wifi_set_ps(WIFI_PS_NONE);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "set_ps(NONE) failed: %s", esp_err_to_name(err));
    }
    /* 发射功率最大：esp_wifi_set_max_tx_power 单位为 0.25 dBm，范围 [8, 84] = 2~20 dBm */
    err = esp_wifi_set_max_tx_power(84);
    if (err == ESP_OK) {
        s_tx_power_raw = 84;
    } else {
        int8_t cur = 0;
        if (esp_wifi_get_max_tx_power(&cur) == ESP_OK) {
            s_tx_power_raw = cur;
        }
        ESP_LOGW(TAG, "set_max_tx_power(84) failed: %s", esp_err_to_name(err));
    }
    /* 原始值单位 0.25 dBm：84 -> 21.00 dBm（旧日志把原始值直接当整数部分，打成 "84.25 dBm"） */
    ESP_LOGI(TAG, "max perf tuned: ps=NONE, tx_power=%d.%02d dBm (raw %d)",
             (int)s_tx_power_raw / 4, ((int)s_tx_power_raw % 4) * 25, (int)s_tx_power_raw);
}

int radio_core_get_tx_power_dbm(void)
{
    return (int)s_tx_power_raw / 4;
}

esp_err_t radio_core_restore_default_ap(void)
{
    chimera_settings_t cfg;
    chimera_settings_load(&cfg);
    uint8_t mac[6] = {0};
    esp_wifi_get_mac(WIFI_IF_STA, mac);
    char auto_ssid[24];
    snprintf(auto_ssid, sizeof(auto_ssid), "ChimeraC5-%02X%02X", mac[4], mac[5]);
    const char *ssid = (cfg.ap_ssid[0] != '\0') ? cfg.ap_ssid : auto_ssid;
    radio_ap_auth_t auth = RADIO_AP_AUTH_WPA2_WPA3_PSK;
    (void)radio_core_ap_auth_from_name(cfg.ap_auth, &auth);

    /*
     * 快速恢复路径（v0.7.0）：AP 配置没有被其他工具改动（例如只是扫描/攻击切了
     * band 或信道），就不必重设 AP 配置（重设会让已连接客户端全部重新握手）。
     * 直接把 band 切回 2.4G 并把信道切回 AP 设置里的信道即可。
     */
    if (s_ap_configured) {
        wifi_config_t cur;
        memset(&cur, 0, sizeof(cur));
        if (esp_wifi_get_config(WIFI_IF_AP, &cur) == ESP_OK) {
            size_t ssid_len = strlen(ssid);
            wifi_auth_mode_t want_auth = WIFI_AUTH_OPEN;
            size_t pass_len = strlen(cfg.ap_pass);
            bool pass_ok = (pass_len >= 8 && pass_len <= 63);
            if (auth == RADIO_AP_AUTH_WPA2_PSK) {
                want_auth = pass_ok ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
            } else if (auth == RADIO_AP_AUTH_WPA2_WPA3_PSK) {
                want_auth = pass_ok ? WIFI_AUTH_WPA2_WPA3_PSK : WIFI_AUTH_OPEN;
            } else if (auth == RADIO_AP_AUTH_WPA3_PSK) {
                want_auth = pass_ok ? WIFI_AUTH_WPA3_PSK : WIFI_AUTH_OPEN;
            }
            bool same = (cur.ap.ssid_len == ssid_len) &&
                        (memcmp(cur.ap.ssid, ssid, ssid_len) == 0) &&
                        (strncmp((const char *)cur.ap.password, cfg.ap_pass, sizeof(cur.ap.password)) == 0) &&
                        (cur.ap.authmode == want_auth) &&
                        (cur.ap.channel == cfg.ap_channel) &&
                        (cur.ap.max_connection == cfg.ap_max_conn) &&
                        (cur.ap.ssid_hidden == (cfg.ap_hidden ? 1 : 0));
            if (same) {
                esp_err_t err = ESP_OK;
                if (s_band != RADIO_BAND_2G) {
                    err = radio_core_set_band(RADIO_BAND_2G);
                }
                if (err == ESP_OK && s_channel != cfg.ap_channel) {
                    err = radio_core_set_channel(cfg.ap_channel);
                }
                if (err == ESP_OK) {
                    return ESP_OK;
                }
            }
        }
    }

    /* 慢速路径：AP 配置被改动过（如 Evil Portal 换成了开放热点）或首次启动 */
    esp_err_t err = radio_core_start_ap(ssid, cfg.ap_pass, cfg.ap_channel, auth,
                                        cfg.ap_max_conn, cfg.ap_hidden != 0);
    if (err == ESP_OK) {
        s_ap_channel = cfg.ap_channel;
    }
    return err;
}

uint8_t radio_core_get_ap_channel(void)
{
    return s_ap_channel;
}
