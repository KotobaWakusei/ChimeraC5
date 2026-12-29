# 交接说明（给本地 AI Agent / 开发者）

> 仓库：`https://github.com/KotobaWakusei/ChimeraC5`（main 分支）
> 交接日期：2026-12-29（UTC+8，v0.2.0-webui 全能 WebUI 更新）
> 目标硬件：ESP32-C5（XIAO ESP32-C5 / ESP32-C5-DevKitC-1，8MB Flash）

## 1. 现在做到哪了

| 模块 | 状态 | 说明 |
|---|---|---|
| `chimera_core` 命令总线 + Tool 注册表 | ✅ | `help / tools / run / stop / status`，主动工具 `--authorized` 闸门；`chimera_version.h` 统一版本号（`0.2.0-webui`） |
| `radio_core` | ✅ | `esp_wifi` 初始化（STA，RAM 存储），2.4G/5G 双频 band 切换；`radio_core_start_ap(ssid, pass, ch, auth, max_conn, hidden)`（APSTA，WebUI 热点，WPA2 / WPA2+WPA3 过渡 / WPA3-Personal SAE + PMF，支持最大连接数 1–4 与隐藏 SSID） |
| `mod_scan`（`wifi.scan`） | ✅ | 2.4G / 5G 两轮扫描；每次扫描读取设置：主动/被动（`scan_active`）、`show_hidden`、`active.min/max`（`scan_min_ms/scan_max_ms`）或 `passive` 驻留；事件 `EVT:wifi.scan.band/ap/error`、`EVT:task.state`；识别 WPA3 / OWE / WPA3-Enterprise（`wpa3`/`owe` 字段）；结果缓存 128 条；扫完自动切回 2.4G |
| `mod_ble_scan`（`ble.scan`） | ✅ | NimBLE 被动扫描，时长取设置 `ble_scan_sec`（默认 8s），结果缓存 64 条，事件 `EVT:ble.scan.dev` |
| `chimera_settings` | ✅ | NVS 命名空间 `chimera`，13 个键：`ap_ssid ap_pass ap_auth ap_ch ap_maxconn ap_hidden sc_active sc_hidden sc_min sc_max ble_sec ui_lang ui_refresh`；load 时逐字段 sanitize，旧固件旧键缺失自动回退默认值 |
| `sysmon`（新增） | ✅ | 1s 周期低优先级任务采样：CPU%（FreeRTOS `ulTaskGetIdleRunTimeCounter()` 差分：`100 - Δidle/Δt`，依赖 `CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS=y` + `CONFIG_FREERTOS_USE_TRACE_FACILITY=y`，未开启时恒 0）、内部 RAM 总量/空闲/已用%、历史最低堆、最大连续块、任务数、运行时间；`sysmon_get()` 读缓存不阻塞 HTTP |
| `webui` | ✅ 全能版 | 顶部 sticky 状态栏（每页顶端都显示 CPU%/内存%/运行时间，2s 轮询 `/api/sysinfo`）；4 标签：扫描（搜索/频段筛选/排序/停止，卡片含最强信号）、蓝牙（搜索/排序/停止）、设置（4 组 13 项：AP 6 项 + Wi-Fi 扫描 4 项 + BLE 1 项 + 界面语言/刷新间隔；保存/恢复默认并保存/重启设备）、关于（芯片/IDF/MAC/热点/堆/任务/运行时间/工具表）；i18n zh/en/ja 默认中文；`/api/scan/stop` `/api/ble/stop` `/api/settings/reset` `/api/reboot`；结果 JSON 768B 聚合缓冲；CSS/JS 1 小时缓存 + `?v=0.2.0` |
| 串口控制台 | ✅ | `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y`（Type-C 直连即日志+CLI，115200） |
| `sdkconfig.defaults` | ✅ | BLE NimBLE Observer + `CONFIG_FREERTOS_USE_TRACE_FACILITY=y` + `CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS=y` |
| 文档 | ✅ | `README.md`、`docs/USAGE.md`（WebUI/API/设置项/性能说明已更新）、`docs/FAQ.md`、`docs/ROADMAP.md`、本文件 |

## 2. 验证状态（重要，先看这里）

- ✅ 上一版（`2b91dd4` / `8adf98e`）完整 `idf.py build` 已通过：`chimera-c5.bin` 0x142ef0 字节（1,322,736 B），`merged-chimera-c5.bin` 0x152ef0 字节（1,388,272 B）。
- ✅ 本版（v0.2.0-webui，全能 WebUI + sysmon）完整 `idf.py build` 已通过（2026-12-30，commit 见下）：`chimera-c5.bin` = 0x14ca30 字节（1,362,480 B，app 分区 3MB，剩余约 54%），`merged-chimera-c5.bin` = 0x15ca30 字节（1,428,016 B，可从 0x0 直接刷）；sha256 见 `dist/sha256sums.txt`（构建时修掉一处笔误：`info_get` 里 `httpd_resp_send_chunk(&w.req, ...)` 应为 `w.req`）。
- ⚠️ 尚未实机上板验证（WebUI 页面交互、sysmon CPU 读数、BLE 扫描、NVS 设置、WPA3 AP 均未真机跑过）。

## 3. 本地接手步骤

```bash
# 1) ESP-IDF v5.5.4（ESP32-C5）
git clone -b v5.5.4 --recursive https://github.com/espressif/esp-idf.git ~/esp/esp-idf
cd ~/esp/esp-idf && ./install.sh esp32c5 && . ./export.sh

# 2) 克隆并构建（改了 sdkconfig.defaults，先删 sdkconfig 或 set-target）
git clone https://github.com/KotobaWakusei/ChimeraC5.git && cd ChimeraC5
idf.py set-target esp32c5
idf.py build
idf.py -p <PORT> flash monitor        # Linux: /dev/ttyACM0；Windows: COMx

# 3) 上板验证清单
#  串口: help / tools / run wifi.scan / status wifi.scan / run ble.scan
#  WebUI: 连 Wi-Fi "ChimeraC5-XXXX"（密码 chimera1234）→ http://192.168.4.1/
#    顶栏: CPU% / 内存% / 运行时间 每 2s 更新，切四个标签都可见
#    扫描页: 扫描 → 2.4G+5G 结果、搜索/筛选/排序、停止按钮；5G 切换后自动重连
#    蓝牙页: 扫描 BLE → 8s 出结果；设置页改语言为 English/日本語 → 立即切换
#    设置页: 改信道/密码/最大连接数/隐藏/扫描主动被动/驻留时间/BLE 时长 → 保存 → 重启 → 生效
#  curl: /api/sysinfo /api/info /api/settings 等（接口见 docs/USAGE.md）
```

## 4. 已知风险点 / 上板要先看

1. **APSTA 启动时机**：`radio_core_init()` 先 STA + start，再 `radio_core_start_ap()` 切 APSTA；若实机 AP 起不来，改成初始化即 APSTA 并在 start 前 set_config。
2. **扫描期间 SoftAP**：`wifi.scan` 会切 5G-only，扫描结束后强制切回 2.4G（信道回 1，不是 `ap_channel`）；若热点不恢复，考虑扫描后重设 AP 信道。
3. **sysmon CPU%**：依赖 `ulTaskGetIdleRunTimeCounter()` 与 `esp_timer_get_time()` 同单位（esp_timer 计数为 us）；若实机显示恒 0 或恒 100，检查 `sdkconfig` 里 `CONFIG_FREERTOS_RUN_TIME_STATS_USING_ESP_TIMER=y`。idle 任务优先级最低，CPU 很闲时四舍五入到 0% 是正常的。
4. **httpd 栈/句柄**：`config.stack_size = 10240`、`max_uri_handlers = 20`（注册了 16 条 URI）。
5. **`sysmon` 任务**：优先级 1、栈 3072B；`portENTER_CRITICAL` 用普通 `portMUX_TYPE` 保护快照拷贝。
6. **设置校验**：`scan_max_ms >= scan_min_ms` 在服务端校验（`settings_post`），前端也用 `reportValidity` 拦截；`ui_lang` 只接受 zh/en/ja。
7. **NimBLE 初始化**：仍是首次 `ble.scan` 时才 `nimble_port_init()`。
8. `sdkconfig` 未入库；改动 `sdkconfig.defaults` 后本地需删 `sdkconfig` 并 `idf.py set-target esp32c5`（或 `reconfigure`）才生效。
9. 编译警告当错误（`-Werror`）：`snprintf` 截断会报错，沿用 `copy_str()` / 检查返回值。

## 5. 未实现 / 下一步（与 ROADMAP 对齐）

- **WebUI 完整版（M4 剩余）**：Deauther 式「SSID/目标列表 + 攻击页」、全量命令总线桥接、主动工具的 `--authorized` 网页授权闸门；当前 WebUI 已具备「全能控制台」形态（扫描/蓝牙/详细设置/多语言/系统监控），但尚无主动测试页面。
- **M2 流式存储**：挂载 `storage` SPIFFS 分区（1.9MB）/ XIAO microSD（SPI），PCAP、WiGLE CSV、GPX、白名单持久化。
- **M3 主动测试与检测**（仅授权网络）：`wifi.deauth` / `beacon` / `evilportal` / `eapol` / `detect.deauth` / `packet-monitor`。
- **BLE HID 键盘**（可选，`hid.ble`）。**USB HID / USB 网卡在 C5 上不可能**（无 USB OTG）。
- 其余：BLE GATT 命令协议、双机 Link、Flipper App、NRF24×3 / CC1101 / PN532 / IR、Lua 脚本、CI 矩阵 + Web Flasher。

## 6. 仓库要点速查

- 默认 AP：SSID `ChimeraC5-<STA MAC 后两字节>`，密码 `chimera1234`，信道 6，最大 2 连接，不隐藏，WPA2/WPA3 过渡。
- WebUI API：`GET /api/sysinfo`、`GET /api/results`、`POST /api/scan`、`POST /api/scan/stop`、`GET /api/ble/results`、`POST /api/ble/scan`、`POST /api/ble/stop`、`GET/POST /api/settings`（表单 urlencoded）、`POST /api/settings/reset`、`GET /api/info`、`POST /api/reboot`；静态：`/`、`/style.css`、`/app.js`、`/favicon.ico`。
- 静态资源版本号写在 `www/index.html` 的 `?v=0.2.0`，改前端后同步改版本号避免浏览器缓存旧文件。
- 分区表：`partitions.csv`（nvs 0x4000、ota_0/ota_1 各 0x300000、storage 0x1F0000）。
- 许可证 AGPL-3.0；合规提示在 README 末尾。
- 提交历史：`d2a7265` 初版；`ecf3e6d` 最小 WebUI/BLE/设置；`2b91dd4` fix build；`8adf98e` docs；本次提交 = 全能 WebUI + sysmon + 多语言。