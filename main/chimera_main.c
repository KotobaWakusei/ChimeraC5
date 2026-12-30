#include <stdio.h>

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"

#include "chimera_cmd.h"
#include "chimera_buttons.h"
#include "chimera_led.h"
#include "chimera_tool.h"
#include "chimera_version.h"
#include "mod_authflood.h"
#include "mod_beacon.h"
#include "mod_ble_scan.h"
#include "mod_ble_spam.h"
#include "mod_ble_extra.h"
#include "mod_spectrum.h"
#include "mod_deauth.h"
#include "mod_evilportal.h"
#include "mod_probeflood.h"
#include "mod_monitor.h"
#include "mod_scan.h"
#include "sysmon.h"
#include "webui.h"

void app_main(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    ESP_ERROR_CHECK(chimera_cmd_bus_init());
    (void)sysmon_start();
    /* 板载 LED 状态指示（GPIO27；失败不影响其他功能） */
    (void)chimera_led_init();

    /* 内置工具在此注册；M1 起改为由 Kconfig / board profile 决定编入哪些 */
    ESP_ERROR_CHECK(chimera_tool_register(&chimera_tool_wifi_scan));
    ESP_ERROR_CHECK(chimera_tool_register(&chimera_tool_ble_scan));
    /* 主动测试（仅授权网络；CLI 需 --authorized，WebUI 需勾选授权确认） */
    ESP_ERROR_CHECK(chimera_tool_register(&chimera_tool_wifi_deauth));
    ESP_ERROR_CHECK(chimera_tool_register(&chimera_tool_wifi_beacon));
    ESP_ERROR_CHECK(chimera_tool_register(&chimera_tool_evilportal));
    ESP_ERROR_CHECK(chimera_tool_register(&chimera_tool_wifi_probeflood));
    ESP_ERROR_CHECK(chimera_tool_register(&chimera_tool_wifi_authflood));
    /* 被动监听 / 检测 */
    ESP_ERROR_CHECK(chimera_tool_register(&chimera_tool_wifi_eapol));
    ESP_ERROR_CHECK(chimera_tool_register(&chimera_tool_detect_deauth));
    ESP_ERROR_CHECK(chimera_tool_register(&chimera_tool_wifi_monitor));
    ESP_ERROR_CHECK(chimera_tool_register(&chimera_tool_ble_spam));
    ESP_ERROR_CHECK(chimera_tool_register(&chimera_tool_ble_ibeacon));
    ESP_ERROR_CHECK(chimera_tool_register(&chimera_tool_ble_eddystone));
    ESP_ERROR_CHECK(chimera_tool_register(&chimera_tool_ble_connectflood));
    ESP_ERROR_CHECK(chimera_tool_register(&chimera_tool_ble_drop));
    ESP_ERROR_CHECK(chimera_tool_register(&chimera_tool_ble_jammer));
    ESP_ERROR_CHECK(chimera_tool_register(&chimera_tool_wifi_spectrum));

    /* 最小 WebUI：SoftAP + HTTP 页面（失败不影响串口 CLI） */
    esp_err_t web_err = webui_start();
    if (web_err != ESP_OK) {
        printf("WebUI start failed: %s (serial CLI still available)\n", esp_err_to_name(web_err));
    }

    printf("\nChimeraC5 v%s (ESP32-C5)\n", CHIMERA_VERSION_FULL);
    printf("Legal: 仅限你拥有或已获书面授权的网络/设备；输入 help 查看命令。\n\n");

    /* BOOT 按键（GPIO28）开关不限时 Beacon；boot_scan=1 时开机自动扫描 Wi-Fi+BLE */
    chimera_buttons_start();

    /*
     * 串口 CLI。
     * 注意：USB Serial/JTAG 控制台的 VFS 默认是「非阻塞读」，没有数据时 read() 返回
     * -1/EWOULDBLOCK，fgets() 会立刻返回 NULL。原来 while (fgets(...) != NULL) 的写法会在
     * 开机瞬间退出循环（日志里 "main_task: Returned from app_main()"），串口从此不响应任何命令。
     * 这里改为逐字符轮询：EOF/错误时 clearerr + 短暂延时重试，自己拼行并回显、支持退格。
     */
    char line[192];
    size_t len = 0;
    int prev = 0;
    for (;;) {
        int c = fgetc(stdin);
        if (c == EOF) {
            clearerr(stdin);
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        if (c == '\n' && prev == '\r') {   /* 吃掉 CRLF 的第二个字符 */
            prev = c;
            continue;
        }
        prev = c;
        if (c == '\r' || c == '\n') {
            putchar('\n');
            if (len > 0) {
                line[len] = '\0';
                chimera_cmd_execute(line);
                len = 0;
            }
            continue;
        }
        if (c == '\b' || c == 0x7f) {
            if (len > 0) {
                len--;
                printf("\b \b");
            }
            continue;
        }
        if (c >= 0x20 && c < 0x7f && len + 1 < sizeof(line)) {
            line[len++] = (char)c;
            putchar(c);
        }
    }
}
