#include "chimera_buttons.h"

#include <stdbool.h>
#include <stdio.h>

#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define BTN_PROBE_STACK 3072
#define BTN_PROBE_PRIO  3

/* 除 LED(27)、USB(13/14) 和未引出的 16-22 之外的候选 GPIO */
static const int s_probe_pins[] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 23, 24, 25, 26, 28,
};
#define PROBE_NPINS ((int)(sizeof(s_probe_pins) / sizeof(s_probe_pins[0])))

static void btn_probe_task(void *arg)
{
    uint32_t secs = (uint32_t)(uintptr_t)arg;
    uint64_t mask = 0;
    for (int i = 0; i < PROBE_NPINS; i++) {
        mask |= 1ULL << s_probe_pins[i];
    }

    gpio_config_t io = {
        .pin_bit_mask = mask,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t err = gpio_config(&io);
    if (err != ESP_OK) {
        printf("BTNPROBE config failed: %s\n", esp_err_to_name(err));
        vTaskDelete(NULL);
        return;
    }

    vTaskDelay(pdMS_TO_TICKS(80));
    int prev[PROBE_NPINS];
    for (int i = 0; i < PROBE_NPINS; i++) {
        prev[i] = gpio_get_level((gpio_num_t)s_probe_pins[i]);
    }
    printf("BTNPROBE ready secs=%lu pins=%d poll=5ms\n", (unsigned long)secs, PROBE_NPINS);
    printf("BTNPROBE base");
    for (int i = 0; i < PROBE_NPINS; i++) {
        printf(" %d=%d", s_probe_pins[i], prev[i]);
    }
    printf("\n");

    int64_t end_us = esp_timer_get_time() + (int64_t)secs * 1000000LL;
    while (esp_timer_get_time() < end_us) {
        for (int i = 0; i < PROBE_NPINS; i++) {
            int lvl = gpio_get_level((gpio_num_t)s_probe_pins[i]);
            if (lvl != prev[i]) {
                printf("BTNPROBE change pin=%d level=%d t_ms=%lld\n",
                       s_probe_pins[i], lvl, (long long)(esp_timer_get_time() / 1000LL));
                prev[i] = lvl;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    printf("BTNPROBE done\n");
    vTaskDelete(NULL);
}

void chimera_buttons_probe_start(uint32_t secs)
{
    if (secs == 0) {
        secs = 60;
    }
    if (secs > 3600) {
        secs = 3600;
    }
    if (xTaskCreate(btn_probe_task, "btn_probe", BTN_PROBE_STACK,
                    (void *)(uintptr_t)secs, BTN_PROBE_PRIO, NULL) != pdPASS) {
        printf("BTNPROBE task create failed\n");
    }
}
