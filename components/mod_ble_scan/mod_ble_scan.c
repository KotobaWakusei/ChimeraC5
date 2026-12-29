#include "mod_ble_scan.h"

#include <stdio.h>
#include <string.h>

#include "esp_err.h"
#include "esp_log.h"

#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "store/config/ble_store_config.h"

#include "chimera_radio.h"
#include "chimera_settings.h"

static const char *TAG = "mod_ble";

/* 由 NVS 后端（ble_store_nvs.c）提供，头文件里没有声明 */
void ble_store_config_init(void);

static bool s_inited = false;
static volatile bool s_synced = false;
static volatile bool s_running = false;
static volatile bool s_pending = false;
static volatile bool s_done = false;
static volatile bool s_cancel = false;
static uint32_t s_duration_ms = 8000;

static mod_ble_result_t s_results[MOD_BLE_MAX_RESULTS];
static int s_count = 0;

bool mod_ble_is_running(void)
{
    return s_running;
}

bool mod_ble_is_done(void)
{
    return s_done;
}

int mod_ble_result_count(void)
{
    return s_count;
}

const mod_ble_result_t *mod_ble_results(void)
{
    return s_results;
}

static void copy_adv_name(char *dst, size_t dst_len, const struct ble_hs_adv_fields *fields)
{
    if (fields == NULL || fields->name == NULL || fields->name_len == 0) {
        return;
    }
    size_t n = fields->name_len < (dst_len - 1) ? fields->name_len : (dst_len - 1);
    for (size_t i = 0; i < n; i++) {
        uint8_t c = fields->name[i];
        dst[i] = (c >= 0x20 && c < 0x7f) ? (char)c : '?';
    }
    dst[n] = '\0';
}

static void print_evt_dev(const mod_ble_result_t *r)
{
    printf("EVT:ble.scan.dev:{\"addr\":\"%02x:%02x:%02x:%02x:%02x:%02x\","
           "\"rssi\":%d,\"name\":\"%s\"}\n",
           r->addr[5], r->addr[4], r->addr[3], r->addr[2], r->addr[1], r->addr[0],
           (int)r->rssi, r->name);
}

static void add_result(const struct ble_gap_disc_desc *disc, const struct ble_hs_adv_fields *fields)
{
    /* 同一个地址只保留一条，更新 RSSI / 名称 */
    for (int i = 0; i < s_count; i++) {
        mod_ble_result_t *r = &s_results[i];
        if (memcmp(r->addr, disc->addr.val, 6) == 0) {
            r->rssi = disc->rssi;
            if (!r->has_name) {
                copy_adv_name(r->name, sizeof(r->name), fields);
                r->has_name = (r->name[0] != '\0');
            }
            return;
        }
    }

    if (s_count >= MOD_BLE_MAX_RESULTS) {
        return;
    }

    mod_ble_result_t *r = &s_results[s_count];
    memset(r, 0, sizeof(*r));
    memcpy(r->addr, disc->addr.val, 6);
    r->addr_type = disc->addr.type;
    r->rssi = disc->rssi;
    copy_adv_name(r->name, sizeof(r->name), fields);
    r->has_name = (r->name[0] != '\0');
    s_count++;

    print_evt_dev(r);
}

static int ble_gap_event_cb(struct ble_gap_event *event, void *arg)
{
    (void)arg;

    switch (event->type) {
    case BLE_GAP_EVENT_DISC: {
        struct ble_hs_adv_fields fields;
        int rc = ble_hs_adv_parse_fields(&fields, event->disc.data, event->disc.length_data);
        add_result(&event->disc, rc == 0 ? &fields : NULL);
        return 0;
    }
    case BLE_GAP_EVENT_DISC_COMPLETE:
        if (s_running || s_pending) {
            bool was_cancel = s_cancel;
            s_running = false;
            s_pending = false;
            s_done = true;
            s_cancel = false;
            chimera_radio_release("ble.scan");
            printf("EVT:task.state:{\"tool\":\"ble.scan\",\"state\":\"%s\"}\n",
                   was_cancel ? "cancelled" : "done");
        }
        return 0;
    default:
        return 0;
    }
}

static void start_scan(void)
{
    uint8_t own_addr_type;
    int rc = ble_hs_id_infer_auto(0, &own_addr_type);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_hs_id_infer_auto failed: %d", rc);
        s_running = false;
        s_pending = false;
        chimera_radio_release("ble.scan");
        return;
    }

    struct ble_gap_disc_params params = {0};
    params.passive = 1;           /* 被动扫描：只听广播，不发 SCAN_REQ */
    params.filter_duplicates = 0; /* 自行按地址去重，实时刷新 RSSI */

    rc = ble_gap_disc(own_addr_type, (int32_t)s_duration_ms, &params, ble_gap_event_cb, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_gap_disc failed: %d", rc);
        s_running = false;
        s_pending = false;
        chimera_radio_release("ble.scan");
    }
}

static void ble_on_sync(void)
{
    s_synced = true;
    ESP_LOGI(TAG, "NimBLE host synced");
    if (s_pending) {
        s_pending = false;
        start_scan();
    }
}

static void ble_host_task(void *param)
{
    (void)param;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

esp_err_t mod_ble_ensure_init(void)
{
    if (s_inited) {
        return ESP_OK;
    }

    esp_err_t err = nimble_port_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nimble_port_init failed: %s", esp_err_to_name(err));
        return err;
    }

    ble_hs_cfg.sync_cb = ble_on_sync;
    ble_store_config_init();
    nimble_port_freertos_init(ble_host_task);
    s_inited = true;
    return ESP_OK;
}

static esp_err_t scan_run(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    esp_err_t err = mod_ble_ensure_init();
    if (err != ESP_OK) {
        return err;
    }
    if (s_running || s_pending) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!chimera_radio_claim("ble.scan")) {
        return ESP_ERR_INVALID_STATE;
    }

    chimera_settings_t cfg;
    chimera_settings_load(&cfg);
    s_duration_ms = (uint32_t)cfg.ble_scan_sec * 1000u;

    s_count = 0;
    s_done = false;
    s_cancel = false;
    s_running = true;

    if (!s_synced) {
        s_pending = true; /* 等 NimBLE host 同步完成后在 ble_on_sync 里启动 */
        return ESP_OK;
    }

    start_scan();
    return ESP_OK;
}

static esp_err_t scan_stop(void)
{
    if (!s_running && !s_pending) {
        return ESP_OK;
    }
    s_cancel = true;
    if (s_pending && !s_running) {
        /* 还在等 NimBLE 同步，直接取消 */
        s_pending = false;
        s_done = true;
        s_cancel = false;
        chimera_radio_release("ble.scan");
        return ESP_OK;
    }
    if (s_synced) {
        (void)ble_gap_disc_cancel();
    }
    return ESP_OK;
}

static esp_err_t scan_status(char *out, size_t out_len)
{
    const char *state = "idle";
    if (s_running || s_pending) {
        state = s_cancel ? "stopping" : "running";
    } else if (s_done) {
        state = "done";
    }
    snprintf(out, out_len, "%s", state);
    return ESP_OK;
}

const chimera_tool_t chimera_tool_ble_scan = {
    .name = "ble.scan",
    .summary = "BLE 设备被动扫描（NimBLE，时长可在设置里改）",
    .category = CHIMERA_CAT_BLE,
    .caps = CHIMERA_CAP_BLE,
    .init = mod_ble_ensure_init,
    .run = scan_run,
    .stop = scan_stop,
    .status = scan_status,
    .deinit = NULL,
};