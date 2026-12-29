# 交接说明（给本地 AI Agent / 开发者）

> 仓库：`https://github.com/KotobaWakusei/ChimeraC5`（main 分支）
> 交接日期：2026-12-29（UTC+8）
> 目标硬件：ESP32-C5（XIAO ESP32-C5 / ESP32-C5-DevKitC-1，8MB Flash）

## 1. 现在做到哪了

| 模块 | 状态 | 说明 |
|---|---|---|
| `chimera_core` 命令总线 + Tool 注册表 | ✅ | `help / tools / run / stop / status`，主动工具 `--authorized` 闸门 |
| `radio_core` | ✅ | `esp_wifi` 初始化（STA，RAM 存储），2.4G/5G 双频 band 切换；`radio_core_start_ap()`（APSTA，WebUI 热点，支持 WPA2 / WPA2+WPA3 过渡 / WPA3-Personal SAE + PMF） |
| `mod_scan`（`wifi.scan`） | ✅ | 2.4G / 5G 两轮阻塞扫描，事件 `EVT:wifi.scan.band/ap/error`、`EVT:task.state`；识别 WPA3 / OWE / WPA3-Enterprise 并附 `wpa3`/`owe` 字段；结果缓存 128 条供 WebUI 读；扫完自动切回 2.4G |
| `mod_ble_scan`（`ble.scan`） | ✅ | NimBLE 被动扫描（`esp_hid` 同款 NimBLE host），时长取设置（默认 8s），结果缓存 64 条，事件 `EVT:ble.scan.dev` |
| `chimera_settings` | ✅ | NVS 命名空间 `chimera`：`ap_ssid / ap_pass / ap_auth / ap_channel / ble_scan_sec`，重启生效 |
| `webui` | ✅ 最小版 | Deauther Web Interface 风格布局：顶部 4 标签（扫描 / 蓝牙 / 设置 / 关于），内嵌 `index.html + style.css + app.js`，`esp_http_server` @ SoftAP `192.168.4.1` |
| 串口控制台 | ✅ | `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y`（Type-C 直连即日志+CLI，115200） |
| `sdkconfig.defaults` | ✅ | 已开启 `CONFIG_BT_ENABLED=y` / `CONFIG_BT_NIMBLE_ENABLED=y` / `CONFIG_BT_NIMBLE_ROLE_OBSERVER=y` |
| 文档 | ✅ | `README.md`、`docs/USAGE.md`（新增）、`docs/FAQ.md`（含 USB 网卡 Q1、USB/BLE 键盘 Q2、持久化 Q3）、`docs/ROADMAP.md` |

## 2. 验证状态（重要，先看这里）

- ✅ 所有工程 C 源文件（`radio_core.c / mod_scan.c / mod_ble_scan.c / chimera_settings.c / webui.c / chimera_main.c / cmd_bus.c / tool_registry.c`）都已用 **真实 ESP-IDF v5.5.4 esp32c5 编译命令**单独编译通过。
- ✅ **完整 `idf.py build`（含链接）已通过**（2026-12-29，commit `2b91dd4`）：`chimera-c5.bin` = 0x142ef0 字节（1,322,736 B，app 分区 3MB，剩余 58%），`merged-chimera-c5.bin` = 0x152ef0 字节（1,388,272 B，可从 0x0 直接刷）。构建过程中修掉两处错误：① `WIFI_AUTH_ENTERPRISE` 与 `WIFI_AUTH_WPA2_ENTERPRISE` 同值导致 duplicate case（`mod_scan.c`）；② `EMBED_FILES` 在 IDF 5.5 生成的符号是 `_binary_index_html_start`（无 `www_` 前缀，`webui.c`）。
- ⚠️ 尚未实机上板验证（WebUI 页面、BLE 扫描、NVS 设置、WPA3 AP 均未真机跑过）。

## 3. 本地接手步骤

```bash
# 1) ESP-IDF v5.5.4（ESP32-C5）
git clone -b v5.5.4 --recursive https://github.com/espressif/esp-idf.git ~/esp/esp-idf
cd ~/esp/esp-idf && ./install.sh esp32c5 && . ./export.sh

# 2) 克隆并构建
git clone https://github.com/KotobaWakusei/ChimeraC5.git && cd ChimeraC5
idf.py set-target esp32c5
idf.py build
idf.py -p <PORT> flash monitor        # Linux: /dev/ttyACM0；Windows: COMx

# 3) 上板验证清单
#  串口: help / tools / run wifi.scan / status wifi.scan / run ble.scan
#  WebUI: 连 Wi-Fi "ChimeraC5-XXXX"（密码 chimera1234）→ http://192.168.4.1/
#    扫描页: 点「扫描 Wi-Fi（2.4G + 5G）」→ 等 2.4G+5G 结果出来、WebUI 自动重连
#    蓝牙页: 点「扫描 BLE 设备」→ 等 8s 出现附近设备
#    设置页: 改 AP 信道/密码/BLE 时长 → 保存 → 重启（断电或 idf.py monitor 复位）→ 生效
#  持久化: 重启后 AP 名称/密码/信道、BLE 时长保持
#  curl: curl http://192.168.4.1/api/info 等（接口见 docs/USAGE.md）
```

## 4. 已知风险点 / 上板要先看

1. **APSTA 启动时机**：`radio_core_init()` 先 `esp_wifi_set_mode(WIFI_MODE_STA)` + `esp_wifi_start()`，之后 `radio_core_start_ap()` 再 `esp_wifi_set_mode(WIFI_MODE_APSTA)` + `esp_wifi_set_config(WIFI_IF_AP, ...)`。ESP-IDF 允许 start 后切换模式，但若 C5 实机上 AP 起不来，改成初始化时直接 APSTA 并在 start 前设置 AP 配置。
2. **扫描期间 SoftAP**：`wifi.scan` 会把 band 切到 5G-only，SoftAP 可能掉线或被移频；扫描结束已强制 `radio_core_set_band(RADIO_BAND_2G)` 切回（信道回到 1，不是设置里的 `ap_channel`）。若实机扫描后热点不恢复，考虑扫描前暂停 AP 或扫描后重设 AP 信道。
3. **BLE 与 Wi-Fi 射频共存**：C5 单射频分时；`ble.scan` 与 `wifi.scan` 同时跑可能互相干扰；NimBLE 与 WiFi APSTA 同时启用的内存占用需实测（当前 httpd 栈 8KB、`max_uri_handlers=12`）。
4. **NimBLE 初始化**：`nimble_port_init()` 在 `ble.scan` 第一次运行时才初始化（不是开机），`ble_store_config_init()` 在源文件里手写了前向声明（IDF 头文件没导出它）。
5. `sdkconfig` 未入库（`.gitignore`）；`sdkconfig.defaults` 已包含全部必要项。改动 defaults 后本地需删除 `sdkconfig` 并 `idf.py reconfigure`（或 `set-target`）才生效。
6. 编译警告当错误（`-Werror`）：所有 `snprintf` 截断都会报错，已用 `copy_str()` 处理；后续加代码注意。

## 5. 未实现 / 下一步（与 ROADMAP 对齐）

- **WebUI 完整版**（M4 拆出）：Deauther 式「SSID/目标列表 + 攻击页」、全量命令总线桥接、主动工具的 `--authorized` 网页授权闸门；目前 WebUI 只有被动扫描 + 设置 + 关于。
- **M2 流式存储**：挂载 `storage` SPIFFS 分区（1.9MB）/ XIAO microSD（SPI），PCAP、WiGLE CSV、GPX、白名单持久化。
- **M3 主动测试与检测**（仅授权网络）：`wifi.deauth` / `beacon` / `evilportal` / `eapol` / `detect.deauth` / `packet-monitor`。
- **BLE HID 键盘**（可选，`hid.ble`）：ESP-IDF `esp_hid` 的 BLE HID Device 支持 ESP32-C5（`examples/bluetooth/esp_hid_device` Supported Targets 含 C5）；WebUI 存文本到 NVS → BLE HID 发送。**USB HID 在 C5 上不可能**（无 USB OTG，只有固定功能 USB Serial/JTAG）。
- **USB 当网卡**：C5 不可能（同上）；替代方案见 `docs/FAQ.md` Q1。
- 其余：BLE GATT 命令协议、双机 Link、Flipper App、NRF24×3 / CC1101 / PN532 / IR、Lua 脚本、CI 矩阵 + Web Flasher。

## 6. 仓库要点速查

- 默认 AP：SSID `ChimeraC5-<STA MAC 后两字节>`，密码 `chimera1234`，信道 6（`components/webui/webui.c` / `components/chimera_settings/chimera_settings.c` 里可改默认值）。
- WebUI API：`GET /api/results`、`POST /api/scan`、`GET /api/ble/results`、`POST /api/ble/scan`、`GET/POST /api/settings`（表单 urlencoded）、`GET /api/info`。
- 分区表：`partitions.csv`（nvs 0x4000、ota_0/ota_1 各 0x300000、storage 0x1F0000）。
- 许可证 AGPL-3.0；合规提示在 README 末尾。
- 提交历史：`d2a7265` M0+M1 初版；本次提交包含 WebUI/BLE/设置/USAGE/FAQ。
