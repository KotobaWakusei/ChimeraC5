#include <stdio.h>

#include "esp_err.h"
#include "nvs_flash.h"

#include "chimera_cmd.h"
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

    char line[192];
    while (fgets(line, sizeof(line), stdin) != NULL) {
        if (line[0] == '\n' || line[0] == '\r') {
            continue;
        }
        chimera_cmd_execute(line);
    }
}