# FAQ（常见问题）

## Q1：ESP32-C5 用 USB 连电脑，能当无线网卡吗？

**结论：不能直接变成 USB 无线网卡。乐鑫官方 ESP-IoT-Bridge 的 `wireless_nic` 示例虽然把 ESP32-C5 列为支持目标，但在 C5 上只能用 SPI（给另一颗 MCU 当网卡），不能用 USB。**

### 硬件事实：C5 只有 USB Serial/JTAG，没有 USB OTG

- ESP-IDF v5.5.4 的 `components/soc/esp32c5/include/soc/soc_caps.h` 里只有 `SOC_USB_SERIAL_JTAG_SUPPORTED`，没有 `SOC_USB_OTG_SUPPORTED`。
- ESP-IDF 文档明确说明：ESP32-C5 的 USB Serial/JTAG 控制器是**硬件实现的固定功能 USB 设备**，只能做串口和 JTAG 调试，**不能重配置成其他 USB 设备类型**（对比：ESP32-S2/S3/P4 的 USB OTG 控制器可以模拟多种 USB 设备）。
- 因此插上电脑只会出现一个 CDC-ACM 串口，不会出现 "USB 以太网 / Wi-Fi 网卡"。用 TinyUSB 模拟 CDC-NCM 网卡需要 USB OTG，C5 不具备。

### 关于 ESP-IoT-Bridge 的 `wireless_nic`

`esp-iot-bridge` 的 `examples/wireless_nic` README 顶部的 Supported Targets 确实写了 ESP32-C5（这是按能否编译自动生成的），但要看接口选项：

- `components/iot_bridge/Kconfig` 中 `BRIDGE_DATA_FORWARDING_NETIF_USB`（"Use USB interface to provide network data forwarding..."）的依赖是
  `IDF_TARGET_ESP32S2 || IDF_TARGET_ESP32S3 || IDF_TARGET_ESP32S31 || IDF_TARGET_ESP32P4` —— **不含 C5**。
- `components/iot_bridge/User_Guide.md` 的芯片能力表：ESP32-C5 的 Wireless NIC 标注为 **(SPI)**，Wired NIC 为 (SPI)，MCU USB Bridge 为 **N/A**；并注明"ESP32 无 USB-OTG，ESP32-C3 等芯片的 USB Serial/JTAG 不能用于 USB 组网，需要 USB NIC 请选 ESP32-S2/S3/S31/P4"。
- 结论：C5 可以跑 `wireless_nic`，但只能作为 **SPI（或 SDIO）从设备**接另一颗 MCU（如 ESP32 作 host_mcu），给那颗 MCU 提供 Wi-Fi WAN——不是插电脑的 USB 网卡。
- 另外，当前 `iot_bridge` ≥ 1.0.0 的 USB 转发走的是 **CDC-NCM**（`esp_tinyusb`，Linux/macOS/Windows 10 1903+/Windows 11 原生驱动），**不是 RNDIS**；ECM/RNDIS 在当前 `esp_tinyusb` 集成里不支持。只有老版本 `iot_bridge 0.11.9` 在 ESP-IDF 5.0–5.1.3 + S2/S3 上才用 RNDIS。

### 那 C5 想做"USB 网卡"的替代方案

1. **PPP over USB 串口（最接近，但速率低）**
   - ESP32-C5 连上游 Wi-Fi（STA），在串口上跑 PPP 服务端 + NAPT，把 Wi-Fi 网络转发给电脑；
   - 电脑端把 USB 串口当 PPP 设备拨号：Linux 用 `pppd`，Windows 用支持 PPP 的串口拨号工具；
   - 乐鑫官方组件 `eppp_link`（<https://components.espressif.com/components/espressif/eppp_link>）的官方用例就是 "Bring Wi-Fi connectivity to a computer using ESP32 chip"；
   - 限制：现成的 `eppp_link` 传输层是 UART / SPI / SDIO / Ethernet。要直接用 C5 片上 USB 口（USB-Serial-JTAG），需要自定义传输层把 PPP 接到 `usb_serial_jtag` 驱动流上；走 UART 引脚 + 外部 USB 转串口模块则可直接用现成方案。USB Serial/JTAG 是 Full-Speed USB 串口，带宽远低于真实网卡，只适合轻量上网 / 调试；
   - 规划：没列入 M1，可作为后续可选模块 `net.gateway`。

2. **SoftAP + NAPT（不用 USB 的"无线共享"）**
   - C5 连上游 Wi-Fi 的同时开 SoftAP，并启用 NAPT（`esp_netif_napt_enable()`）把 STA 网络共享给连进来的设备；
   - 电脑连 C5 的热点上网，带宽比 USB 串口方案好；
   - 缺点：电脑要切 Wi-Fi，不是"USB 网卡"形态。

3. **只当抓包数据通道（不是网卡）**
   - 通过 USB 串口把 802.11 帧 / PCAP 流送给电脑上的 Wireshark（GhostESP 就是这么做的）。

### 想要真正的 USB 双频网卡？

- 换硬件：ESP32-S3（USB OTG，仅 2.4 GHz Wi-Fi）、ESP32-P4 + ESP32-C6（USB OTG，Wi-Fi 仅 2.4 GHz）；
- 或直接买现成的 USB 双频 Wi-Fi 网卡（MediaTek / Realtek 方案）。

### 参考（信息截至 2026-12-29）

- ESP-IDF ESP32-C5 USB Serial/JTAG 控制台指南：<https://documentation.espressif.com/projects/esp-idf/en/v5.4.3/esp32c5/api-guides/usb-serial-jtag-console.html>
- ESP-IDF v5.5.4 C5 SoC caps：<https://github.com/espressif/esp-idf/blob/v5.5.4/components/soc/esp32c5/include/soc/soc_caps.h>
- ESP-IoT-Bridge User Guide：<https://github.com/espressif/esp-iot-bridge/blob/master/components/iot_bridge/User_Guide.md>
- ESP-IoT-Bridge Kconfig（USB 接口依赖）：<https://github.com/espressif/esp-iot-bridge/blob/master/components/iot_bridge/Kconfig>
- wireless_nic 示例 README：<https://github.com/espressif/esp-iot-bridge/blob/master/examples/wireless_nic/README.md>
- eppp_link 组件：<https://components.espressif.com/components/espressif/eppp_link>