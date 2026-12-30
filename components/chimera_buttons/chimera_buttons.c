#include "chimera_buttons.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "chimera_radio.h"
#include "chimera_settings.h"
#include "chimera_tool.h"
#include "mod_beacon.h"
#include "mod_ble_scan.h"
#include "mod_scan.h"

#define BTN_GPIO          28       /* 板载 BOOT；实测拉低为按下（RESET 是 CHIP_EN，不可用） */
#define BTN_POLL_MS       10
#define BTN_DEBOUNCE_US   40000    /* 40ms 消抖 */
#define BTN_TASK_STACK    4096
#define BTN_TASK_PRIO     4

#define BOOT_SCAN_DELAY_MS 1800    /* 等 WebUI/SoftAP 稳定后再扫 */
#define WIFI_SCAN_TIMEOUT_US (45000000LL)  /* 45s 上限 */
#define BOOT_SCAN_TASK_STACK 4096
#define BOOT_SCAN_TASK_PRIO  4

static const char *TAG = "buttons";

static bool radio_busy(void)
{
    const char *owner = chimera_radio_owner();
    return owner != NULL && owner[0] != '\0';
}

/* 上次 WiFi 扫描结果中信号最强的 2.4GHz AP（排除本机 SoftAP 自己） */
static bool pick_strongest_2g(mod_scan_result_t *out)
{
    int n = mod_scan_result_count();
    const mod_scan_result_t *aps = mod_scan_results();
    if (aps == NULL || n <= 0) {
        return false;
    }
    uint8_t own[6] = {0};
    bool have_own = (esp_wifi_get_mac(WIFI_IF_AP, own) == ESP_OK);
    int best = -1;
    int best_rssi = -128;
    for (int i = 0; i < n; i++) {
        if (aps[i].band != 0) {
            continue;
        }
        if (aps[i].channel < 1 || aps[i].channel > 13) {
            continue;
        }
        if (have_own && memcmp(aps[i].bssid, own, 6) == 0) {
            continue;
        }
        if ((int)aps[i].rssi > best_rssi) {
            best_rssi = (int)aps[i].rssi;
            best = i;
        }
    }
    if (best < 0) {
        return false;
    }
    *out = aps[best];
    return true;
}

static void toggle_beacon(void)
{
    mod_beacon_status_t st;
    mod_beacon_get_status(&st);
    if (st.running) {
        (void)mod_beacon_stop();
        printf("EVT:button.beacon:{\"state\":\"stopping\"}\n");
        return;
    }

    /* 若自动扫描正在占射频，先停掉扫描，再开信标（最多等 1.5s 让扫描任务释放锁） */
    const char *owner = chimera_radio_owner();
    if (owner != NULL && (strcmp(owner, "wifi.scan") == 0 || strcmp(owner, "ble.scan") == 0)) {
        const chimera_tool_t *scan = chimera_tool_find(owner);
        if (scan != NULL && scan->stop != NULL) {
            (void)scan->stop();
        }
        for (int i = 0; i < 30 && radio_busy(); i++) {
            vTaskDelay(pdMS_TO_TICKS(50));
        }
    }

    chimera_settings_t cfg;
    chimera_settings_load(&cfg);
    uint8_t ch = cfg.ap_channel;
    mod_scan_result_t ap;
    if (pick_strongest_2g(&ap)) {
        ch = ap.channel;
    }

    /* 不限时（secs=0），随机 SSID 模式；再次按 BOOT 即停止 */
    mod_beacon_configure(ch, 0, cfg.beacon_interval_ms, 0);
    const chimera_tool_t *t = chimera_tool_find("wifi.beacon");
    esp_err_t err = (t != NULL && t->run != NULL) ? t->run(0, NULL) : ESP_ERR_NOT_FOUND;
    printf("EVT:button.beacon:{\"state\":\"start\",\"ch\":%u,\"err\":\"%s\"}\n",
           (unsigned)ch, esp_err_to_name(err));
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "beacon start failed: %s", esp_err_to_name(err));
    }
}

static void button_task(void *arg)
{
    (void)arg;
    gpio_config_t io = {
        .pin_bit_mask = 1ULL << BTN_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t err = gpio_config(&io);
    if (err != ESP_OK) {
        printf("EVT:button.error:{\"err\":\"gpio_config %s\"}\n", esp_err_to_name(err));
        vTaskDelete(NULL);
        return;
    }

    int raw_prev = gpio_get_level((gpio_num_t)BTN_GPIO) ? 1 : 0;
    int stable = raw_prev;
    int64_t raw_since = esp_timer_get_time();
    printf("EVT:buttons.ready:{\"gpio\":%d,\"action\":\"beacon_toggle\"}\n", BTN_GPIO);

    for (;;) {
        int raw = gpio_get_level((gpio_num_t)BTN_GPIO) ? 1 : 0;
        int64_t now = esp_timer_get_time();
        if (raw != raw_prev) {
            raw_prev = raw;
            raw_since = now;
        }
        if (raw != stable && (now - raw_since) >= BTN_DEBOUNCE_US) {
            stable = raw;
            if (stable == 0) { /* 按下沿（低电平）触发一次 */
                printf("EVT:button.press:{\"gpio\":%d}\n", BTN_GPIO);
                toggle_beacon();
            }
        }
        vTaskDelay(pdMS_TO_TICKS(BTN_POLL_MS));
    }
}

static void boot_scan_task(void *arg)
{
    (void)arg;
    /* 给 WebUI/SoftAP 一点启动时间，再开始双频扫描 */
    vTaskDelay(pdMS_TO_TICKS(BOOT_SCAN_DELAY_MS));

    printf("EVT:bootscan:{\"state\":\"start\"}\n");
    if (radio_busy()) {
        printf("EVT:bootscan:{\"state\":\"skip\",\"owner\":\"%s\"}\n", chimera_radio_owner());
        goto done;
    }

    const chimera_tool_t *ws = chimera_tool_find("wifi.scan");
    if (ws == NULL || ws->run == NULL) {
        printf("EVT:bootscan:{\"state\":\"wifi_err\",\"err\":\"not_found\"}\n");
        goto done;
    }
    esp_err_t err = ws->run(0, NULL);
    if (err != ESP_OK) {
        printf("EVT:bootscan:{\"state\":\"wifi_err\",\"err\":\"%s\"}\n", esp_err_to_name(err));
        goto done;
    }

    int64_t deadline = esp_timer_get_time() + WIFI_SCAN_TIMEOUT_US;
    while (mod_scan_is_running() && esp_timer_get_time() < deadline) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    if (mod_scan_is_running()) {
        if (ws->stop != NULL) {
            (void)ws->stop();
        }
        printf("EVT:bootscan:{\"state\":\"wifi_timeout\"}\n");
        goto done;
    }
    printf("EVT:bootscan:{\"state\":\"wifi_done\",\"aps\":%d}\n", mod_scan_result_count());

    /* 等扫描任务释放射频锁/恢复 AP；若这期间按键开了 Beacon 等，则放弃 BLE 扫描 */
    for (int i = 0; i < 25 && radio_busy(); i++) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    if (radio_busy()) {
        printf("EVT:bootscan:{\"state\":\"aborted\",\"owner\":\"%s\"}\n", chimera_radio_owner());
        goto done;
    }

    const chimera_tool_t *bs = chimera_tool_find("ble.scan");
    err = ESP_ERR_NOT_FOUND;
    if (bs != NULL && bs->run != NULL) {
        for (int i = 0; i < 10; i++) {
            err = bs->run(0, NULL);
            if (err != ESP_ERR_INVALID_STATE) {
                break;
            }
            vTaskDelay(pdMS_TO_TICKS(200));
        }
    }
    printf("EVT:bootscan:{\"state\":\"ble_started\",\"err\":\"%s\"}\n", esp_err_to_name(err));

done:
    printf("EVT:bootscan:{\"state\":\"done\"}\n");
    vTaskDelete(NULL);
}

void chimera_buttons_start(void)
{
    chimera_settings_t cfg;
    chimera_settings_load(&cfg);

    if (xTaskCreate(button_task, "button", BTN_TASK_STACK, NULL, BTN_TASK_PRIO, NULL) != pdPASS) {
        printf("EVT:buttons.error:{\"err\":\"task_create\"}\n");
    }
    if (cfg.boot_scan) {
        if (xTaskCreate(boot_scan_task, "boot_scan", BOOT_SCAN_TASK_STACK, NULL,
                        BOOT_SCAN_TASK_PRIO, NULL) != pdPASS) {
            printf("EVT:bootscan:{\"state\":\"task_create_failed\"}\n");
        }
    } else {
        printf("EVT:bootscan:{\"state\":\"disabled\"}\n");
    }
    printf("EVT:buttons.ready:{\"boot_scan\":%u,\"gpio\":28}\n", (unsigned)(cfg.boot_scan ? 1 : 0));
}
