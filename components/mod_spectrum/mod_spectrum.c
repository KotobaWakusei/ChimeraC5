#include "mod_spectrum.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_err.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "chimera_radio.h"
#include "mod_monitor.h"
#include "radio_core.h"

#define SPEC_TASK_STACK 3072
#define SPEC_TASK_PRIO  3

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static volatile uint32_t s_raw[MOD_SPECTRUM_BINS];
static uint16_t s_avg[MOD_SPECTRUM_BINS];
static volatile uint32_t s_total = 0;
static volatile bool s_running = false;
static volatile bool s_done = false;
static volatile bool s_cancel = false;
static volatile uint16_t s_secs = 30;
static TaskHandle_t s_task = NULL;

void mod_spectrum_configure(uint16_t secs)
{
    portENTER_CRITICAL(&s_lock);
    s_secs = (secs > 3600) ? 3600 : secs;
    portEXIT_CRITICAL(&s_lock);
}

void mod_spectrum_get_status(mod_spectrum_status_t *out)
{
    if (out == NULL) {
        return;
    }
    memset(out, 0, sizeof(*out));
    out->running = s_running;
    out->done = s_done;
    out->total = s_total;
    portENTER_CRITICAL(&s_lock);
    for (int i = 0; i < MOD_SPECTRUM_BINS; i++) {
        out->bins[i] = s_avg[i];
    }
    portEXIT_CRITICAL(&s_lock);
}

static void spec_rx_cb(void *buf, wifi_promiscuous_pkt_type_t type)
{
    (void)type;
    const wifi_promiscuous_pkt_t *pkt = (const wifi_promiscuous_pkt_t *)buf;
    if (pkt == NULL) {
        return;
    }
    uint8_t ch = pkt->rx_ctrl.channel;
    if (ch >= 1 && ch <= MOD_SPECTRUM_BINS) {
        s_raw[ch - 1]++;
        s_total++;
    }
}

static void spec_task(void *arg)
{
    (void)arg;
    esp_err_t err = radio_core_set_band(RADIO_BAND_2G);
    if (err == ESP_OK) {
        err = radio_core_set_channel(1);
    }
    if (err != ESP_OK) {
        goto fail;
    }

    wifi_promiscuous_filter_t filter = {0};
    filter.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT | WIFI_PROMIS_FILTER_MASK_CTRL |
                         WIFI_PROMIS_FILTER_MASK_DATA;
    (void)esp_wifi_set_promiscuous_filter(&filter);
    (void)esp_wifi_set_promiscuous_rx_cb(spec_rx_cb);
    if (esp_wifi_set_promiscuous(true) != ESP_OK) {
        (void)radio_core_restore_default_ap();
        goto fail;
    }

    int64_t end_us = s_secs ? (esp_timer_get_time() + (int64_t)s_secs * 1000000LL) : 0;
    int64_t next_sample = esp_timer_get_time() + 1000000LL;
    uint8_t ch = 1;

    while (!s_cancel && (end_us == 0 || esp_timer_get_time() < end_us)) {
        /* 每个信道驻留 120ms（利用 promiscuous 回调按 rx channel 计数） */
        (void)radio_core_set_channel(ch);
        vTaskDelay(pdMS_TO_TICKS(120));
        ch = (uint8_t)(ch % MOD_SPECTRUM_BINS + 1);

        int64_t now = esp_timer_get_time();
        if (now >= next_sample) {
            next_sample = now + 1000000LL;
            portENTER_CRITICAL(&s_lock);
            for (int i = 0; i < MOD_SPECTRUM_BINS; i++) {
                uint32_t raw = s_raw[i];
                s_raw[i] = 0;
                uint32_t v = (uint32_t)s_avg[i] * 3 / 5 + raw * 2 / 5;
                s_avg[i] = (v > 65535) ? 65535 : (uint16_t)v;
            }
            portEXIT_CRITICAL(&s_lock);
            printf("EVT:wifi.spectrum:{\"bins\":[");
            for (int i = 0; i < MOD_SPECTRUM_BINS; i++) {
                printf("%s%u", i ? "," : "", (unsigned)s_avg[i]);
            }
            printf("]}\n");
        }
    }

    (void)esp_wifi_set_promiscuous(false);
    (void)radio_core_restore_default_ap();

    s_running = false;
    s_done = true;
    printf("EVT:task.state:{\"tool\":\"wifi.spectrum\",\"state\":\"%s\"}\n",
           s_cancel ? "cancelled" : "done");
    chimera_radio_release("wifi.spectrum");
    s_cancel = false;
    s_task = NULL;
    vTaskDelete(NULL);
    return;

fail:
    s_running = false;
    s_done = true;
    chimera_radio_release("wifi.spectrum");
    s_task = NULL;
    vTaskDelete(NULL);
}

static esp_err_t spectrum_run(int argc, char **argv)
{
    if (argc >= 1 && argv[0][0] >= '0' && argv[0][0] <= '9') {
        long secs = strtol(argv[0], NULL, 10);
        if (secs < 0 || secs > 3600) {
            printf("usage: run wifi.spectrum [secs]\n");
            return ESP_ERR_INVALID_ARG;
        }
        mod_spectrum_configure((uint16_t)secs);
    }
    if (s_running) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!chimera_radio_claim("wifi.spectrum")) {
        return ESP_ERR_INVALID_STATE;
    }
    portENTER_CRITICAL(&s_lock);
    memset((void *)s_raw, 0, sizeof(s_raw));
    memset(s_avg, 0, sizeof(s_avg));
    s_total = 0;
    portEXIT_CRITICAL(&s_lock);
    s_running = true;
    s_done = false;
    s_cancel = false;
    if (xTaskCreate(spec_task, "wifi_spec", SPEC_TASK_STACK, NULL, SPEC_TASK_PRIO, &s_task) != pdPASS) {
        s_running = false;
        chimera_radio_release("wifi.spectrum");
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

static esp_err_t spectrum_stop(void)
{
    if (!s_running) {
        return ESP_OK;
    }
    s_cancel = true;
    return ESP_OK;
}

static esp_err_t spectrum_status(char *out, size_t out_len)
{
    const char *state = s_running ? (s_cancel ? "stopping" : "running") : (s_done ? "done" : "idle");
    snprintf(out, out_len, "%s", state);
    return ESP_OK;
}

const chimera_tool_t chimera_tool_wifi_spectrum = {
    .name = "wifi.spectrum",
    .summary = "2.4GHz 频谱分析（13 信道活动柱状图，被动接收）",
    .category = CHIMERA_CAT_DETECT,
    .caps = CHIMERA_CAP_WIFI_2G,
    .init = NULL,
    .run = spectrum_run,
    .stop = spectrum_stop,
    .status = spectrum_status,
    .deinit = NULL,
};
