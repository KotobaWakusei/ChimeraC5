#include "chimera_led.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "sdkconfig.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "chimera_radio.h"
#include "chimera_settings.h"

#include "driver/gpio.h"
#if CONFIG_CHIMERA_LED_WS2812
#include "driver/rmt_encoder.h"
#include "driver/rmt_tx.h"
#endif

static const char *TAG = "chimera_led";

static volatile uint8_t s_mode = CHIMERA_LED_AUTO;
static volatile uint8_t s_r = 0, s_g = 0, s_b = 0;
static volatile uint8_t s_bright = 35;

#if !CONFIG_CHIMERA_LED_NONE

/* ---------- 驱动层 ---------- */

#if CONFIG_CHIMERA_LED_WS2812

#define LED_RMT_RES_HZ (10 * 1000 * 1000) /* 0.1us/tick */
#define LED_WS_BITS 24

typedef struct {
    rmt_symbol_word_t sym[LED_WS_BITS + 1]; /* 24 bit GRB + 复位低电平 */
} led_ws_frame_t;

static rmt_channel_handle_t s_rmt;
static rmt_encoder_handle_t s_enc;

static void ws_set_bit(rmt_symbol_word_t *s, bool one)
{
    s->level0 = 1;
    s->duration0 = one ? 9 : 3; /* T1H=0.9us / T0H=0.3us */
    s->level1 = 0;
    s->duration1 = one ? 3 : 9; /* T1L=0.3us / T0L=0.9us */
}

static esp_err_t hw_init(void)
{
    rmt_tx_channel_config_t tx_cfg = {
        .gpio_num = (gpio_num_t)CONFIG_CHIMERA_LED_GPIO,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = LED_RMT_RES_HZ,
        .mem_block_symbols = 48,
        .trans_queue_depth = 4,
    };
    esp_err_t err = rmt_new_tx_channel(&tx_cfg, &s_rmt);
    if (err != ESP_OK) {
        return err;
    }
    rmt_copy_encoder_config_t enc_cfg = {};
    err = rmt_new_copy_encoder(&enc_cfg, &s_enc);
    if (err != ESP_OK) {
        return err;
    }
    err = rmt_enable(s_rmt);
    if (err != ESP_OK) {
        return err;
    }
    return ESP_OK;
}

static void hw_show(uint8_t r, uint8_t g, uint8_t b)
{
    led_ws_frame_t f;
    const uint8_t grb[3] = {g, r, b};
    int idx = 0;
    for (int i = 0; i < 3; i++) {
        for (int bit = 7; bit >= 0; bit--) {
            ws_set_bit(&f.sym[idx++], ((grb[i] >> bit) & 1) != 0);
        }
    }
    /* 复位：保持低电平 >50us（这里 2.4ms），确保下一帧能被灯珠识别为新数据 */
    f.sym[idx].level0 = 0;
    f.sym[idx].duration0 = 12000;
    f.sym[idx].level1 = 0;
    f.sym[idx].duration1 = 12000;

    rmt_transmit_config_t tx_cfg = {.loop_count = 0};
    if (rmt_transmit(s_rmt, s_enc, &f, sizeof(f), &tx_cfg) == ESP_OK) {
        (void)rmt_tx_wait_all_done(s_rmt, 20);
    }
}

#elif CONFIG_CHIMERA_LED_GPIO_SINGLE

static esp_err_t hw_init(void)
{
    gpio_config_t io = {
        .pin_bit_mask = 1ULL << CONFIG_CHIMERA_LED_GPIO,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t err = gpio_config(&io);
#if CONFIG_CHIMERA_LED_SINGLE_ACTIVE_LOW
    gpio_set_level((gpio_num_t)CONFIG_CHIMERA_LED_GPIO, 1); /* 熄灭 */
#else
    gpio_set_level((gpio_num_t)CONFIG_CHIMERA_LED_GPIO, 0);
#endif
    return err;
}

static void hw_show(uint8_t r, uint8_t g, uint8_t b)
{
    bool on = (r | g | b) != 0;
#if CONFIG_CHIMERA_LED_SINGLE_ACTIVE_LOW
    gpio_set_level((gpio_num_t)CONFIG_CHIMERA_LED_GPIO, on ? 0 : 1);
#else
    gpio_set_level((gpio_num_t)CONFIG_CHIMERA_LED_GPIO, on ? 1 : 0);
#endif
}

#endif /* CONFIG_CHIMERA_LED_WS2812 / CONFIG_CHIMERA_LED_GPIO_SINGLE */

/* ---------- 状态灯效 ---------- */

static bool is_active_attack(const char *owner)
{
    return strcmp(owner, "wifi.deauth") == 0 || strcmp(owner, "wifi.beacon") == 0 ||
           strcmp(owner, "evilportal") == 0 || strcmp(owner, "ble.spam") == 0;
}

#if !CONFIG_CHIMERA_LED_GPIO_SINGLE
/* RGB 灯效：根据当前射频占用者给出颜色（0-255，未乘全局亮度） */
static void auto_rgb(uint32_t t_ms, const char *owner, uint8_t *r, uint8_t *g, uint8_t *b)
{
    *r = 0;
    *g = 0;
    *b = 0;
    if (owner == NULL) {
        /* 空闲：蓝色呼吸（周期 3s，最低 15% 亮度） */
        uint32_t ph = t_ms % 3000;
        uint32_t k = ph < 1500 ? ph : 3000 - ph; /* 0..1500 */
        k = 150 + (k * 850) / 1500;              /* 150..1000 */
        *g = (uint8_t)(30 * k / 1000);
        *b = (uint8_t)(255 * k / 1000);
    } else if (strcmp(owner, "wifi.scan") == 0) {
        if (t_ms % 500 < 250) {
            *g = 110;
            *b = 255;
        }
    } else if (strcmp(owner, "ble.scan") == 0) {
        if (t_ms % 500 < 250) {
            *g = 255;
            *b = 70;
        }
    } else if (strcmp(owner, "monitor") == 0) {
        /* 被动监听：青色呼吸（周期 2s） */
        uint32_t ph = t_ms % 2000;
        uint32_t k = ph < 1000 ? ph : 2000 - ph;
        k = 150 + (k * 850) / 1000;
        *g = (uint8_t)(200 * k / 1000);
        *b = (uint8_t)(255 * k / 1000);
    } else if (is_active_attack(owner)) {
        /* 主动测试：红色急闪 4Hz */
        if (t_ms % 250 < 125) {
            *r = 255;
        }
    } else {
        /* 其他占用者：黄色常亮 */
        *r = 255;
        *g = 180;
    }
}

#else /* CONFIG_CHIMERA_LED_GPIO_SINGLE */
/* 单色灯效：无法表现颜色，用节奏区分状态 */
static bool auto_single_on(uint32_t t_ms, const char *owner)
{
    if (owner == NULL) {
        return (t_ms % 2000) < 60; /* 空闲：每 2s 短心跳 */
    }
    if (strcmp(owner, "wifi.scan") == 0 || strcmp(owner, "ble.scan") == 0) {
        return (t_ms % 500) < 250; /* 扫描：2Hz */
    }
    if (strcmp(owner, "monitor") == 0) {
        return (t_ms % 1000) < 500; /* 监听：1Hz */
    }
    if (is_active_attack(owner)) {
        return (t_ms % 200) < 100; /* 主动测试：5Hz 急闪 */
    }
    return true;
}
#endif /* !CONFIG_CHIMERA_LED_GPIO_SINGLE */

static void led_task(void *arg)
{
    (void)arg;
    uint8_t last_r = 0, last_g = 0, last_b = 0;
    bool have_last = false;

    while (1) {
        uint32_t t_ms = (uint32_t)(esp_timer_get_time() / 1000);
        chimera_led_mode_t mode = (chimera_led_mode_t)s_mode;
        uint8_t r = 0, g = 0, b = 0;

        if (mode == CHIMERA_LED_STATIC) {
            r = s_r;
            g = s_g;
            b = s_b;
        } else if (mode == CHIMERA_LED_AUTO) {
            const char *owner = chimera_radio_owner();
#if CONFIG_CHIMERA_LED_GPIO_SINGLE
            if (auto_single_on(t_ms, owner)) {
                r = g = b = 255;
            }
#else
            auto_rgb(t_ms, owner, &r, &g, &b);
#endif
            uint32_t brightness = s_bright;
            r = (uint8_t)(r * brightness / 100);
            g = (uint8_t)(g * brightness / 100);
            b = (uint8_t)(b * brightness / 100);
        }
        /* CHIMERA_LED_OFF 保持 0,0,0 */

        if (!have_last || r != last_r || g != last_g || b != last_b) {
            hw_show(r, g, b);
            last_r = r;
            last_g = g;
            last_b = b;
            have_last = true;
        }
        vTaskDelay(pdMS_TO_TICKS(40));
    }
}

#endif /* !CONFIG_CHIMERA_LED_NONE */

/* ---------- 对外接口 ---------- */

const char *chimera_led_type(void)
{
#if CONFIG_CHIMERA_LED_WS2812
    return "ws2812";
#elif CONFIG_CHIMERA_LED_GPIO_SINGLE
    return "gpio";
#else
    return "none";
#endif
}

esp_err_t chimera_led_init(void)
{
#if CONFIG_CHIMERA_LED_NONE
    ESP_LOGI(TAG, "LED disabled by Kconfig");
    return ESP_OK;
#else
    chimera_settings_t cfg;
    chimera_settings_load(&cfg);
    if (cfg.led_bright <= 100) {
        s_bright = cfg.led_bright;
    }
    esp_err_t err = hw_init();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "LED init failed: %s", esp_err_to_name(err));
        return err;
    }
    BaseType_t ok = xTaskCreate(led_task, "chimera_led", 3072, NULL, 1, NULL);
    if (ok != pdPASS) {
        ESP_LOGW(TAG, "LED task create failed");
        return ESP_ERR_NO_MEM;
    }
    ESP_LOGI(TAG, "LED ready: type=%s gpio=%d brightness=%u%%", chimera_led_type(),
             CONFIG_CHIMERA_LED_GPIO, (unsigned)s_bright);
    return ESP_OK;
#endif
}

void chimera_led_set_mode(chimera_led_mode_t mode)
{
    s_mode = (uint8_t)mode;
}

chimera_led_mode_t chimera_led_get_mode(void)
{
    return (chimera_led_mode_t)s_mode;
}

void chimera_led_set_rgb(uint8_t r, uint8_t g, uint8_t b)
{
    s_r = r;
    s_g = g;
    s_b = b;
    s_mode = CHIMERA_LED_STATIC;
}

void chimera_led_set_brightness(uint8_t pct)
{
    s_bright = (pct > 100) ? 100 : pct;
}

uint8_t chimera_led_get_brightness(void)
{
    return s_bright;
}

void chimera_led_get_rgb(uint8_t *r, uint8_t *g, uint8_t *b)
{
    if (r) {
        *r = s_r;
    }
    if (g) {
        *g = s_g;
    }
    if (b) {
        *b = s_b;
    }
}
