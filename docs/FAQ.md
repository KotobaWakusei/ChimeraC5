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

---

## Q2：插上电脑能当键盘输入吗？能通过网页配置吗？

**结论：USB 键盘（BadUSB / USB HID）不行；蓝牙（BLE）HID 键盘可行（ESP-IDF 有官方示例，支持 ESP32-C5），网页配置按键内容在架构上可做，但还没实现。**

### USB 方向：不行

- ESP32-C5 只有硬件固定功能的 **USB Serial/JTAG**，没有 USB OTG 控制器（`soc_caps.h` 只有 `SOC_USB_SERIAL_JTAG_SUPPORTED`，无 `SOC_USB_OTG_SUPPORTED`），无法枚举成 HID 设备（键盘/鼠标）。
- 要「插 USB 线当键盘」必须换带 USB OTG 的芯片（ESP32-S2 / S3 / S31 / P4），用 TinyUSB 的 HID class（Bruce、Marauder 的 BadUSB 功能就是这么做的）。C5 上做不到。

### 蓝牙方向：可行（BLE HID）

- ESP32-C5 支持 BLE 5。ESP-IDF v5.5.4 自带 `esp_hid` 组件（含 `ble_hidd.c` / `nimble_hidd.c`，BLE HID Device）和示例 `examples/bluetooth/esp_hid_device`，其 README 的 Supported Targets 包含 **ESP32-C5**；做的是 BLE HID over GATT 键盘，**需要电脑/手机蓝牙配对**，不是插线。
- 网页配置：可以在 WebUI 设置页里存要发送的按键/文本（NVS 或 storage 分区，见 Q3），再由一个 `hid.ble` 工具通过 BLE HID Report 发出去。相当于 Bruce 的「BadUSB 文本」换成 BLE 通道。
- 现状：**未实现**，已列入可选扩展（见 `ROADMAP.md` M5 的可选 `hid.ble` 模块）。注意 BLE HID 键盘属于双用途功能，同样只能用于你自己或已获书面授权的设备。

参考（信息截至 2026-12-29）：

- `esp_hid_device` 示例（Supported Targets 含 ESP32-C5）：<https://github.com/espressif/esp-idf/blob/v5.5.4/examples/bluetooth/esp_hid_device/README.md>
- `esp_hid` 组件源码：<https://github.com/espressif/esp-idf/tree/v5.5.4/components/esp_hid>
- ESP32-C5 USB Serial/JTAG 指南（固定功能，不能当其他 USB 设备）：<https://documentation.espressif.com/projects/esp-idf/en/v5.4.3/esp32c5/api-guides/usb-serial-jtag-console.html>

---

## Q3：能持久化存储吗？

**结论：能。内部 Flash 有 NVS + 数据分区，XIAO ESP32-C5 还带 microSD 卡槽；本固件已经把 WebUI 设置存进 NVS（掉电不丢），重启生效。**

### 可用介质

| 介质 | 说明 |
|---|---|
| **NVS**（内部 Flash `nvs` 分区 16KB） | 键值对，适合存设置、白名单、计数器。WebUI 的 AP 名称/密码/信道、BLE 扫描时长已存入 NVS 命名空间 `chimera`（`components/chimera_settings`）。 |
| **数据分区**（内部 Flash `storage` 分区 1.9MB，SPIFFS/LittleFS/FAT 均可） | 已在 `partitions.csv` 里预留，M2 做流式存储（PCAP / WiGLE CSV / 抓包日志）时挂载。 |
| **microSD 卡**（XIAO ESP32-C5 板载 SPI 卡槽） | 适合大文件（抓包、字典、日志）；M2 实现。 |

### 当前实现状态

- ✅ `nvs_flash_init()` 已在启动时调用（`main/chimera_main.c`）。
- ✅ WebUI 设置页 → `POST /api/settings` → `chimera_settings_save()` → NVS，重启后 `webui_start()` 读取 NVS 应用 AP 名称/密码/信道。
- ⚠️ `wifi` 驱动配置故意用 `WIFI_STORAGE_RAM`（不写 flash，减少擦写）；扫描结果目前只放 RAM 缓存（Wi-Fi 128 条 / BLE 64 条）并实时打印事件，重启清空。大容量持久化留给 M2 流式存储。

参考：

- ESP-IDF NVS 文档：<https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32c5/api-reference/storage/nvs_flash.html>
- 工程分区表：`partitions.csv`（nvs 0x9000/0x4000、storage 0x610000/0x1F0000）
- 板级 Profile：`boards/xiao_esp32c5.json`（microSD SPI）
## Q：插上电脑能显示“只读存储设备（U 盘）”并附带 Windows/Linux 控制软件吗？

**结论：不能。ESP32-C5 没有 USB OTG / TinyUSB Device 控制器（只有固定功能的 USB Serial/JTAG），无法枚举成 USB 大容量存储（MSC）或任何非串口类 USB 设备。** 因此“插上显示一个只读 U 盘、里面放 exe 和 Linux 版控制软件”在 C5 硬件上做不到（与 Q1 USB 网卡同一个原因）。

已落地的替代方案（v0.4.0）：
- **USB 串口即控制通道**：插上后电脑出现 CDC-ACM 串口（Linux `/dev/ttyACM0`，Windows `COMx`），用 `tools/desktop/chimera_ctl.py`（Windows/Linux/macOS 通用 Tkinter GUI，单文件、仅标准库、自带串口层）直接控制全部功能（扫描 / BLE / 攻击监听 / 终端）。
- **控制软件由设备“自带”下载**：连接设备热点 `ChimeraC5-XXXX` 后打开 `http://192.168.4.1/download`，即可下载 `chimera_ctl.py` 与 `README.txt`（固件内嵌，见 `docs/USAGE.md` 4.5 节）。
- **Windows exe**：在 Windows 上运行 `tools/desktop/build_windows.bat`（PyInstaller，生成 `dist\ChimeraC5-Control.exe`），或推送到 GitHub 后从 Actions `desktop-builds` 下载；**Linux 单文件二进制** `chimera-ctl` 已在仓库 Release / dist 提供。

若一定要“插上就是只读 U 盘”，需要换带 USB OTG 的芯片（ESP32-S3 / S3 / P4 + `esp_tinyusb` MSC 只读卷，把 exe 放进去），C5 无法实现。
