#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/*
 * 板载 BOOT 按键（实测 GPIO28，低电平有效）：
 *   - 每按一次（消抖后）开/关不限时 Beacon 假 Wi-Fi（secs=0）。
 *   - 关闭时读取设置 ap_channel 作为默认信道；若上次扫描结果里有 2.4GHz AP，
 *     优先用信号最强的 2.4GHz AP 的信道。
 *   - 自动扫描占用射频时先停止扫描再开信标。
 *
 * chimera_buttons_start() 同时负责开机自动扫描：设置 boot_scan=1（默认）时，
 * 开机约 1.8 秒后依次运行 wifi.scan（2.4G+5G）与 ble.scan；boot_scan=0 时跳过。
 * RESET 按键接 CHIP_EN（硬件复位），不能作为普通按键。
 */
void chimera_buttons_start(void);

#ifdef __cplusplus
}
#endif
