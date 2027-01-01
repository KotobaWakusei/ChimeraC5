# 交接说明（给本地 AI Agent / 开发者）

> 仓库：`https://github.com/KotobaWakusei/ChimeraC5`（main 分支）
> 交接日期：2026-12-30（UTC+8，v0.5.0-console：串口设置命令 get/set/reset/reboot + 桌面设置页 + 全帧监听 PCAP 抓包下载）
> 目标硬件：ESP32-C5（XIAO ESP32-C5 / ESP32-C5-DevKitC-1，8MB Flash）

## 1. 现在做到哪了

| 模块 | 状态 | 说明 |
|---|---|---|
| `chimera_core` 命令总线 + Tool 注册表 | ✅ | `help / tools / info / run / stop / status`，主动工具 `--authorized` 闸门；`chimera_version.h` 统一版本号（`0.5.0-console`）；`info` 输出单行 JSON：`INFO:{"name":"ChimeraC5","ver":"...","chip":"esp32c5","rev":N,"cores":N,"heap":N,"min_heap":N,"up":N}`（供桌面上位机探测）；**v0.5.0 新增 `get [key]`（key=value 行 + 末行 `get: ok`）、`set <key> <value>`（与 WebUI settings JSON 同名字段，范围校验同 webui.c，`ap_ssid -` 清空，保存 NVS）、`reset`（恢复默认并保存）、`reboot`（esp_restart）**；全局射频锁 `chimera_radio_claim/release/owner`（`chimera_radio.c`） |
| `radio_core` | ✅ | `esp_wifi` 初始化（STA，RAM 存储），2.4G/5G 双频 band 切换；`radio_core_start_ap(ssid, pass, ch, auth, max_conn, hidden)`（APSTA，WebUI 热点，WPA2 / WPA2+WPA3 过渡 / WPA3-Personal SAE + PMF，支持最大连接数 1–4 与隐藏 SSID） |
| `mod_scan`（`wifi.scan`） | ✅ | 2.4G / 5G 两轮扫描；每次扫描读取设置：主动/被动（`scan_active`）、`show_hidden`、`active.min/max`（`scan_min_ms/scan_max_ms`）或 `passive` 驻留；事件 `EVT:wifi.scan.band/ap/error`、`EVT:task.state`；识别 WPA3 / OWE / WPA3-Enterprise（`wpa3`/`owe` 字段）；结果缓存 128 条；扫完自动切回 2.4G |
| `mod_ble_scan`（`ble.scan`） | ✅ | NimBLE 被动扫描，时长取设置 `ble_scan_sec`（默认 8s），结果缓存 64 条，事件 `EVT:ble.scan.dev`；导出 `mod_ble_ensure_init()` 供 ble.spam 复用 host；扫描占锁 `ble.scan` |
| `mod_deauth`（`wifi.deauth`） | ✅ | 主动，`WIFI_2G|5G|ACTIVE`；`mod_deauth_configure(bssid,ch,band,client_or_null,secs)`；每 20ms 发 4 帧 Deauth（reason 7），`EVT:deauth.stat`，失败计数+`last_err`；结束时 `radio_core_restore_default_ap()` |
| `mod_beacon`（`wifi.beacon`） | ✅ | 主动，`WIFI_2G|ACTIVE`；`mod_beacon_configure(ch,mode,interval,secs)`；随机 SSID 或 24 个预设 SSID；间隔 10–1000ms |
| `mod_evilportal`（`evilportal`） | ✅ | 主动，开放 AP `Free_WiFi`（保存/恢复原 `wifi_config_t`）+ UDP :53 DNS 劫持到 192.168.4.1 + 登录页 `/portal` + `/portal/login` + 8 个 captive 路径 302 + 捕获凭据最多 8 条（`mod_evilportal_get_cred`） |
| `mod_monitor`（`wifi.eapol` / `detect.deauth` / `wifi.monitor`） | ✅ | 被动，共用一套 promiscuous 回调，占锁 `"monitor"`，同一时刻只能开一个；EAPOL 解析 M1–M4（hostapd key info 位），detect 按源 MAC 统计 16 条，monitor 全帧计数并每 2 秒发 `EVT:monitor.stat`（total/mgmt/ctrl/data/beacon/probe/deauth/disassoc/eapol）；**v0.5.0：wifi.monitor 启动时在堆上分配 64×252B（≈16KB）环形缓冲，promiscuous 回调每帧 memcpy（截断 240B + 时间戳），停止后保留；`mod_monitor_pcap_count()/mod_monitor_pcap_copy(i, &frame)` 供 HTTP 读取；alloc 失败时自动降级为不抓包**；`mod_monitor_configure_channel(ch)`（0 = 当前 AP 信道）；结束时关闭 promiscuous + 恢复默认 AP |
| `mod_ble_spam`（`ble.spam`） | ✅ | 主动，NimBLE Broadcaster；`mod_ble_spam_configure(mode,secs)`，mode 0 混合 / 1 Apple 0x004C 0x07 / 2 Android 0x00E0 / 3 Samsung 0x0075 / 4 Windows Swift Pair 0x0006；约每 100ms 换一条广播 |
| `chimera_settings` | ✅ | NVS 命名空间 `chimera`，13 个键：`ap_ssid ap_pass ap_auth ap_ch ap_maxconn ap_hidden sc_active sc_hidden sc_min sc_max ble_sec ui_lang ui_refresh`；load 时逐字段 sanitize，旧固件旧键缺失自动回退默认值 |
| `sysmon`（新增） | ✅ | 1s 周期低优先级任务采样：CPU%（FreeRTOS `ulTaskGetIdleRunTimeCounter()` 差分：`100 - Δidle/Δt`，依赖 `CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS=y` + `CONFIG_FREERTOS_USE_TRACE_FACILITY=y`，未开启时恒 0）、内部 RAM 总量/空闲/已用%、历史最低堆、最大连续块、任务数、运行时间；`sysmon_get()` 读缓存不阻塞 HTTP |
| `webui` | ✅ 全能版 + 攻击页 | 顶部 sticky 状态栏（每页顶端都显示 CPU%/内存%/运行时间，2s 轮询 `/api/sysinfo`）；5 标签：扫描、蓝牙、**攻击**（授权确认勾选 + 目标下拉（来自 Wi-Fi 扫描结果）+ 7 张紧凑卡片：Deauth / Beacon / Evil Portal / EAPOL / Deauth 检测 / 全帧监听 / BLE 刷屏，全部 1s 轮询 `/api/attack/status`）、设置（4 组 13 项：AP 6 项 + Wi-Fi 扫描 4 项 + BLE 1 项 + 界面语言/刷新间隔；保存/恢复默认并保存/重启设备）、关于（芯片/IDF/MAC/热点/堆/任务/运行时间/工具表）；i18n zh/en/ja 默认中文；`/api/scan/stop` `/api/ble/stop` `/api/settings/reset` `/api/reboot`、`/api/attack/status` `/api/attack/start` `/api/attack/stop`、`/portal` `/portal/login`、8 个 captive 路径；`max_uri_handlers=36`（32 条已注册）；主动工具后端校验 `authorized=1` 否则 403；结果 JSON 768B 聚合缓冲；**v0.4.0 新增 `/download`（下载页）、`/download/chimera_ctl.py`、`/download/README.txt`**（嵌入 `www/chimera_ctl.py`、`www/desktop_readme.txt`，chunked 2KB 发送，attachment 头），关于页有下载链接（i18n `about.download` zh/en/ja）；**v0.5.0 新增 `/api/pcap`（chunked：24B pcap 全局头 linktype 105 + 每帧 16B 记录头 + 帧数据，Content-Disposition `chimera-c5.pcap`；`/api/attack/status` 的 `monitor` 加 `pcap` 计数），前端全帧监听卡片加「下载 PCAP（Wireshark）」链接 + 帧数提示（i18n `atk.pcap.dl` / `atk.pcap.n` zh/en/ja）**；32→33 条 URI；CSS/JS 1 小时缓存 + `?v=0.5.0` |
| 串口控制台 | ✅ | `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y`（Type-C 直连即日志+CLI，115200） |
| 桌面串口控制软件 `tools/desktop/`（v0.4.0 新增，v0.5.0 加设置页） | ✅ | `chimera_ctl.py`：单文件 Tkinter GUI（APP_VER 1.1.0，仅标准库，自带串口层 POSIX termios / Windows ctypes，无 pyserial）；顶栏串口选择/自动探测（发 `info` 找 `INFO:`）/连接；5 标签：概览（info 表 5s 刷新 + 快捷命令）、Wi-Fi 扫描（含 WPA3/OWE 标记、筛选、选行设目标）、BLE 扫描、攻击/监听（授权勾选 gating + 目标下拉 + 7 卡：Deauth / Beacon(含 mode) / Evil Portal（凭据流）/ EAPOL（M1–M4 点亮）/ Deauth 检测 / 全帧监听（monitor.stat 计数）/ BLE 刷屏）、终端/日志（着色、任意命令、清除/保存）；**v0.5.0 新增「设置」标签：连接后自动 `get` 填充 13 项（AP 6 + 扫描 5 + BLE + 语言/刷新），「应用设置」逐条 `set`（120ms 间隔，数值本地预校验），「恢复默认」`reset` + 重读，「重启设备」`reboot`（确认框）；`refused: invalid/unknown ...` 显示为「设备拒绝：…」**；1.5s 轮询 `status <tool>`；`--probe` / `--info <port>` CLI 调试；`build_windows.bat`（PyInstaller `--onefile --windowed --name ChimeraC5-Control`）、`build_linux.sh`、`README.txt`；`.github/workflows/desktop.yml` 云端构建 Win exe + Linux ELF；**ESP32-C5 只有 USB Serial/JTAG 无 USB OTG，不能枚举只读 U 盘（MSC）**，因此控制软件改由 WebUI `/download` 提供，串口即控制通道 |
| `sdkconfig.defaults` | ✅ | BLE NimBLE Observer + Broadcaster + `CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ_240=y`（`=240`）+ `CONFIG_FREERTOS_USE_TRACE_FACILITY=y` + `CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS=y` |
| 文档 | ✅ | `README.md`、`docs/USAGE.md`（WebUI/API/设置项/性能说明已更新）、`docs/FAQ.md`、`docs/ROADMAP.md`、本文件 |

## 2. 验证状态（重要，先看这里）

- ✅ 上一版（`2b91dd4` / `8adf98e`）完整 `idf.py build` 已通过：`chimera-c5.bin` 0x142ef0 字节（1,322,736 B），`merged-chimera-c5.bin` 0x152ef0 字节（1,388,272 B）。
- ✅ 上一版（v0.3.0-arsenal，攻击/监听工具集 + WebUI 攻击页 + 最大性能）完整 `idf.py build` 已通过（2026-12-30，commit `c096561`）：`chimera-c5.bin` = 0x15d6c0 字节（1,431,232 B），`merged-chimera-c5.bin` = 0x16d6c0 字节（1,496,768 B，可从 0x0 直接刷）。
- ✅ 本版（v0.4.0-desktop，桌面串口控制软件 + `/download` + CLI `info`/`monitor.stat`/beacon mode）完整 `idf.py build` 已通过（2026-12-30）：`chimera-c5.bin` = 0x16e670 字节（1,500,784 B，app 分区 3MB 剩余约 52%），`merged-chimera-c5.bin` = 0x17e670 字节（1,566,320 B，可从 0x0 直接刷；sha256 `5e8accd4…d3da`）；`sdkconfig` 已确认 `CONFIG_BT_NIMBLE_ROLE_BROADCASTER=y`、`CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ_240=y`。
- ✅ 桌面工具验证：`tools/desktop/chimera_ctl.py` 用伪设备 PTY + Xvfb 做全流程冒烟（连接 / info / 扫描含转义 SSID / 选目标 / 授权 gating / deauth / beacon / evilportal 凭据 / eapol M1–M4 / detect / monitor / ble.spam / 超长命令拒绝 / 断开）全部通过；Linux 二进制 `tools/desktop/dist/chimera-ctl`（PyInstaller onefile，系统 Python 3.10 + Tk 8.6，约 11MB）实测 `--probe`、PTY `--info`、Xvfb 下 GUI 启动正常。Windows exe 由 GitHub Actions `desktop-builds`（run 52563510794，push `f6ee1a0` 触发）构建成功：`ChimeraC5-Control.exe` 11,578,718 B（sha256 `b9238e4e…285b`，PE32+ GUI，PyInstaller onefile），与 Linux 套件一并上传到 Release `v0.4.0-desktop`（标签在提交 `f6ee1a0` 上）。
- ✅ 上一版（v0.2.0-webui，全能 WebUI + sysmon）完整 `idf.py build` 通过：`chimera-c5.bin` = 0x14ca30 字节（1,362,480 B，app 分区 3MB，剩余约 54%），`merged-chimera-c5.bin` = 0x15ca30 字节（1,428,016 B，可从 0x0 直接刷）；sha256 见 `dist/sha256sums.txt`（构建时修掉一处笔误：`info_get` 里 `httpd_resp_send_chunk(&w.req, ...)` 应为 `w.req`）。
- ✅ 本版（v0.5.0-console）完整 `idf.py build` 已通过（2026-12-30）：`chimera-c5.bin` = 0x172320 字节（1,516,320 B，app 分区 3MB 剩余约 52%），`merged-chimera-c5.bin` = 0x182320 字节（1,581,856 B，可从 0x0 直接刷；sha256 `a483824a…d053`）；桌面 `chimera_ctl.py` 1.1.0 冒烟测试（含设置页：自动 get / 应用 13 项 set / 非法值拦截 / reset 重读 / reboot）通过，Xvfb 截图目检正常，Linux 二进制重打包并测通 `--info` 与 GUI 启动。
- ✅ v0.5.0 配套 Windows exe 由 GitHub Actions `desktop-builds`（run 52567545363，commit `02aaddb`）重新构建成功：`ChimeraC5-Control.exe` 11,316,644 B（sha256 `81530f00…9bf4`，PE32+ GUI，内含 1.1.0 设置页）；Linux 二进制 13.7MB。
- ⚠️ 尚未实机上板验证（WebUI 页面交互、sysmon CPU 读数、BLE 扫描、NVS 设置、WPA3 AP、全部攻击/监听工具、`/download`、`/api/pcap`、桌面软件真机串口连接均未真机跑过）。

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
#    攻击页: 先扫描 → 勾选授权 → 选目标 → Deauth(30s) 看 sent/failed；Evil Portal 后连 Free_WiFi → 任意网址 → 登录页 → 输入测试账号 → 页面 creds 出现；BLE 刷屏看 sent 增长
#  串口: run wifi.deauth <bssid> <ch> 2.4g 10 --authorized；run detect.deauth；run wifi.monitor；run ble.spam 0 10 --authorized
#  curl: /api/sysinfo /api/info /api/settings 等（接口见 docs/USAGE.md）
```

## 4. 已知风险点 / 上板要先看

1. **APSTA 启动时机**：`radio_core_init()` 先 STA + start，再 `radio_core_start_ap()` 切 APSTA；若实机 AP 起不来，改成初始化即 APSTA 并在 start 前 set_config。
2. **扫描期间 SoftAP**：`wifi.scan` 会切 5G-only，扫描结束后强制切回 2.4G（信道回 1，不是 `ap_channel`）；若热点不恢复，考虑扫描后重设 AP 信道。
3. **sysmon CPU%**：依赖 `ulTaskGetIdleRunTimeCounter()` 与 `esp_timer_get_time()` 同单位（esp_timer 计数为 us）；若实机显示恒 0 或恒 100，检查 `sdkconfig` 里 `CONFIG_FREERTOS_RUN_TIME_STATS_USING_ESP_TIMER=y`。idle 任务优先级最低，CPU 很闲时四舍五入到 0% 是正常的。
4. **httpd 栈/句柄**：`config.stack_size = 10240`、`max_uri_handlers = 36`（注册了 29 条 URI）。
5. **`sysmon` 任务**：优先级 1、栈 3072B；`portENTER_CRITICAL` 用普通 `portMUX_TYPE` 保护快照拷贝。
6. **设置校验**：`scan_max_ms >= scan_min_ms` 在服务端校验（`settings_post`），前端也用 `reportValidity` 拦截；`ui_lang` 只接受 zh/en/ja。
7. **NimBLE 初始化**：仍是首次 `ble.scan` 时才 `nimble_port_init()`。
8. `sdkconfig` 未入库；改动 `sdkconfig.defaults` 后本地需删 `sdkconfig` 并 `idf.py set-target esp32c5`（或 `reconfigure`）才生效。
9. 编译警告当错误（`-Werror`）：`snprintf` 截断会报错，沿用 `copy_str()` / 检查返回值。
10. **`esp_wifi_80211_tx` 在 C5 上发送 Deauth**：IDF 文档只保证 Beacon/Probe/Action/非 QoS Data，Deauth 在 ESP32 系通常可行但 C5 未实测——代码已对发送返回错误计数并只打一次 warning，WebUI 会显示失败数/`last_err`。若上板发现 sent 恒为 0，先查 `esp_wifi_80211_tx` 返回码（`ESP_ERR_WIFI_TIMEOUT` 等）。
11. **攻击时掉线**：目标 5G/异信道、Beacon 换信道、Evil Portal 换 AP 都会切射频 → WebUI 客户端断开属预期；`mod_evilportal_start` 同步执行时 `/api/attack/start` 响应可能发不出去，前端只在 `atkPost` 报 net 错误，重连 Free_WiFi 后 1s 内状态会纠正。
12. **同一个 NimBLE host**：`ble.spam` 用 `mod_ble_ensure_init()` 复用 `ble.scan` 的 host，`ble_hs_cfg.sync_cb` 只有 mod_ble_scan 一份；两者由 `chimera_radio` 锁互斥（"ble.scan" vs "ble.spam"）。

## 5. 未实现 / 下一步（与 ROADMAP 对齐）

- **WebUI 全量命令总线桥接**：攻击页已覆盖全部 7 个新工具；任意 CLI 命令的网页桥接未做。
- **M2 流式存储**：挂载 `storage` SPIFFS 分区（1.9MB）/ XIAO microSD（SPI），PCAP、WiGLE CSV、GPX、白名单持久化。
- **M3 剩余**：NVS 白名单（SSID/BSSID）+ 审计日志；5G 频道表按地区裁剪/DFS 跳过；EAPOL 握手仅做识别未保存 PMKID/握手包（需要 M2 流式存储落盘才能导出 hashcat）。
- **BLE HID 键盘**（可选，`hid.ble`）。**USB HID / USB 网卡在 C5 上不可能**（无 USB OTG）。
- 其余：BLE GATT 命令协议、双机 Link、Flipper App、NRF24×3 / CC1101 / PN532 / IR、Lua 脚本、CI 矩阵 + Web Flasher。

## 6. 仓库要点速查

- 默认 AP：SSID `ChimeraC5-<STA MAC 后两字节>`，密码 `chimera1234`，信道 6，最大 2 连接，不隐藏，WPA2/WPA3 过渡。
- WebUI API：`GET /api/attack/status`、`POST /api/attack/start`、`POST /api/attack/stop`、`GET /portal`、`POST /portal/login`、（captive 302：`/generate_204` `/gen_204` `/hotspot-detect.html` `/library/test/success.html` `/connecttest.txt` `/ncsi.txt` `/canonical.html` `/success.txt`）、`GET /api/sysinfo`、`GET /api/results`、`POST /api/scan`、`POST /api/scan/stop`、`GET /api/ble/results`、`POST /api/ble/scan`、`POST /api/ble/stop`、`GET/POST /api/settings`（表单 urlencoded）、`POST /api/settings/reset`、`GET /api/info`、`POST /api/reboot`、`GET /api/pcap`、`/download*`；静态：`/`、`/style.css`、`/app.js`、`/favicon.ico`。
- 静态资源版本号写在 `www/index.html` 的 `?v=0.5.0`，改前端后同步改版本号避免浏览器缓存旧文件。
- 分区表：`partitions.csv`（nvs 0x4000、ota_0/ota_1 各 0x300000、storage 0x1F0000）。
- 许可证 AGPL-3.0；合规提示在 README 末尾。
- 提交历史：`d2a7265` 初版；`ecf3e6d` 最小 WebUI/BLE/设置；`2b91dd4` fix build；`8adf98e` docs；`119bd00` 全能 WebUI + sysmon + 多语言；本次提交 = v0.3.0 攻击/监听工具集 + WebUI 攻击页 + 最大性能默认。
## v0.8.0-ble-pack 构建记录（2026-12-30）

- 构建环境：ESP-IDF v5.5.4，目标 esp32c5，`idf.py build` 全量通过（EXIT=0，1259 步）。
- 产物：`build/chimera-c5.bin` 1,569,776 B（sha256 `1ff8e03c0027de35adc35fc7a0497f04424a8cc83efdf7454152cf1285af39f5`）；`merged-chimera-c5.bin` 1,635,312 B（sha256 `e9a4a61f67a45aee3d4697e85ac155e4e5dca6ca5fcd8596680654950a02b449`）；bootloader 22,128 B；partition-table 3,072 B；ota_data_initial 8,192 B。
- 合并命令：`python -m esptool --chip esp32c5 merge_bin -o merged-chimera-c5.bin --flash_mode dio --flash_freq 80m --flash_size 8MB 0x2000 bootloader.bin 0x8000 partition-table.bin 0xd000 ota_data_initial.bin 0x10000 chimera-c5.bin`。
- 构建速度提示：IDF / 工具链放在 `/home/user`（hpvs_fs 虚拟盘）时单个 cc1 大量时间耗在 FUSE 等待（`request_wait_answer`），约 13 obj/min；复制到 `/tmp`（overlay 本地盘）后全量 1259 步约 2.5 分钟。
- v0.8.0 新增：`ble.spam` mode 5/6；`ble.ibeacon` / `ble.eddystone` / `ble.connectflood` / `ble.drop`（`components/mod_ble_extra`）；WebUI 攻击页 BLE 4 张新卡片 + 参数折叠「高级选项」一键启动；桌面软件 1.5.0 对应卡片；`CONFIG_BT_NIMBLE_ROLE_PERIPHERAL=y`。
- **未上板验证**：v0.6.0–v0.8.0 固件仅通过编译与静态检查，LED / 新攻击工具均未在真实 ESP32-C5 上实测。

## v0.8.1-reconnect-fix 构建记录（2026-12-30）

- 修复：WebUI 断线重连后仍显示「热点切换中」——前端 fetch 加 AbortController 超时 + 轮询防并发，恢复后强制刷新当前页并显示「已重新连接，已刷新数据」；蓝牙页同样处理；增加 `online` 事件监听；顶栏 sysinfo 恢复后触发当前页刷新。
- 设置页新增独立「板载 LED 状态灯」分组（亮度 `led_bright` 0–100，保存即生效）。
- 产物：`chimera-c5.bin` 1,571,888 B sha256 `0f707078932aabbb7b3a94c3683344e15d2cc43ca51dd5daec5dceb0bc84c473`；`merged-chimera-c5.bin` 1,637,424 B sha256 `df9bfbcbc0bc05d99b046f8cda8ca09ddea661b157bcfac5244c6a4ae9a48639`。
- 桌面端无改动（仍为 1.5.0），固件为唯一变更。

## v0.9.0-allinone 构建记录（2026-12-30）

- 新增 `components/mod_spectrum`（`wifi.spectrum`，2.4GHz 13 信道频谱，promiscuous 回调按信道计数 + 1s 指数平滑，`GET /api/spectrum`）。
- `mod_ble_extra` 新增 `ble.jammer`（非连接广播 20ms 最小间隔，随机 26B 厂商负载，37/38/39 信道）；`mod_ble_spam` AirTag 模式负载上限修为 26B（避免超 31B 广播上限）。
- WebUI 扫描页新增频谱柱状图卡片；攻击页 BLE 分类新增 BLE 广播阻塞卡片；桌面软件 1.6.0 新增对应卡片与标签。
- 产物：`chimera-c5.bin` 1,579,936 B sha256 `56cc2f1c5d23a33d8072da4a5f48e30759be648c9f582812bcc8e71061e4b9b0`；`merged-chimera-c5.bin` 1,645,472 B sha256 `28ecdc49effa97b66cc407d4eb98868dba1aeaaf7759c270041fb3849224caff`。
- 未移植（C5 单板硬件不支持）：Sub-GHz / IR / RFID-NFC / GPS / nRF24 128 信道频谱与硬件干扰 / Zigbee ProtoKill / BLE HID Rubber Ducky / GATT Explorer / WPS·ARP·Karma。

## v0.9.0 实机验证与修复（2026-12-30，ESP32-C5 rev v1.2，USB Serial/JTAG）

首次真正上板（之前只验证到编译通过），用串口日志定位并修复了 4 个只有上板才会暴露的问题：

1. **开机 boot loop（commit `38bc524`）**：串口反复 `rst:0xc (SW_CPU)`，panic 为
   `ESP_ERROR_CHECK failed: esp_err_t 0x101 (ESP_ERR_NO_MEM) ... chimera_tool_register(&chimera_tool_wifi_spectrum)`。
   原因：`CHIMERA_MAX_TOOLS` 只有 16，而 v0.9.0 共注册 17 个工具，第 17 个 `wifi.spectrum` 返回 `ESP_ERR_NO_MEM`，`ESP_ERROR_CHECK` 直接 abort。
   修复：`components/chimera_core/tool_registry.c` 的 `CHIMERA_MAX_TOOLS` 16 → 32。
2. **串口 CLI 开机即退出（commit `655a484`）**：日志出现 `main_task: Returned from app_main()`，之后串口不响应任何命令。
   原因：USB Serial/JTAG 控制台的 VFS 默认是非阻塞读，没数据时 `read()` 返回 -1/EWOULDBLOCK，`fgets()` 立刻返回 NULL，原来的 `while (fgets(...) != NULL)` 循环在开机瞬间退出。
   修复：`main/chimera_main.c` 改为 `fgetc(stdin)` 轮询 + `clearerr(stdin)` + 10 ms `vTaskDelay` 重试，自己拼行，带输入回显、退格（`\b`/`0x7f`）和 CRLF 处理。
3. **`wifi.scan` 后 SoftAP 失效（commit `6d49481`）**：扫描结束日志出现
   `E wifi:Channel number 6 (2G) is not supported in current band mode (5G_only)`，之后热点消失。
   原因：`radio_core_start_ap()` 先 `esp_wifi_set_config(WIFI_IF_AP, ...)`（2.4G 信道）再切 band；5G 扫描后 band 仍是 5G-only，`set_config` 被拒并提前 return，band 没切回 2.4G。
   修复：`components/radio_core/radio_core.c` 调整顺序——先 `radio_core_set_band(RADIO_BAND_2G)`，再 `esp_wifi_set_config`、`esp_wifi_set_channel`。
4. **WebUI 一直显示「连接断开，正在重连…」（commit `fea7aac`）**：`/api/results` 与 `/api/ble/results` 的 `cw_end_json()` 只补最外层的 `}`，数组 `[` 没有闭合（少了 `]`），浏览器 `r.json()` 解析抛异常 → `pollWifi` / `pollBle` 的 catch 把 `wifiOffline` / `bleOffline` 置 true，即使 Wi-Fi 已连上也一直显示断线。修复：两个 handler 在 `cw_end_json(&w)` 之前补 `cw_printf(&w, "]")`。

**新增 CI**：`.github/workflows/firmware.yml`（`firmware-builds`）——push 到 main 且改动 `main/**`、`components/**`、`CMakeLists.txt`、`sdkconfig.defaults`、`partitions.csv` 或该 workflow 时，在 `espressif/idf:v5.5.4` 容器里 `idf.py set-target esp32c5 && idf.py build`，合并 `merged-chimera-c5.bin` 并上传 artifact `chimera-c5-firmware`（`chimera-c5.bin` / `merged-chimera-c5.bin` / `sha256sums.txt`）。全流程约 3 分钟。

**实机验证通过项（串口 CLI，COM5 / USB Serial/JTAG，115200）**：

- `help` / `tools`（17 个工具分组列出）/ `info`（`ver=0.9.0-allinone`、`heap≈124 KB`）/ `get` / `set` / `reset` / `reboot`；
- NVS 持久化：`set ble_scan_sec 6` → `reboot` → `get ble_scan_sec` 仍为 6；`reset` 后恢复 8；
- `run wifi.scan`：2.4G 53 个 AP + 5G 16 个 AP，输出 `EVT:wifi.scan.band/ap` 与 `EVT:task.state:done`，WPA3 识别正常（`"wpa3":true`），结束日志 `wifi set band mode, new band mode 1, old band mode 2` + DHCP server 重新启动，热点 `ChimeraC5-1EE4` 恢复广播；
- `run ble.scan`：NimBLE 被动扫描，输出 `EVT:ble.scan.dev` 与 `EVT:task.state:done`；
- `run wifi.spectrum 5`：输出 5 次 `EVT:wifi.spectrum:{"bins":[13 个值]}` 与 `EVT:task.state:done`；
- `run wifi.monitor 6` → `status wifi.monitor` 为 running → `stop wifi.monitor` → `EVT:task.state:{"tool":"wifi.monitor","state":"cancelled"}`，热点仍正常广播。
- 更早的 v0.9.0 原始构建（`28ecdc49…`）在修复前也确认过 AP 以 **WPA3-Personal (H2E/SAE, CCMP, 2.4G 信道 6)** 广播且可被 Windows 11 以 SAE 关联成功。

**实测注意**：用 pyserial 打开/关闭 USB Serial/JTAG 的 COM 口时，DTR/RTS 电平变化可能触发芯片复位（表现为 `info` 的 `up` 重新计时或串口出现 ROM 启动日志），属正常现象，不是固件崩溃；要保留现场日志请使用不拉 DTR/RTS 的串口工具或关闭自动复位。

## v0.10.0-attackopt 攻击实现优化（2026-12-30）

> 版本：`0.10.0-attackopt`；纯固件优化，命令 / API / 状态 JSON 字段不变，桌面软件仍为 1.6.0。
> 详细说明见 `docs/USAGE.md` 4.4.4。

### 改了什么

| 文件 | 改动 |
|---|---|
| `components/mod_deauth/mod_deauth.c` | 绝对时间固定节拍（`next_tx_us += interval`，超时则重新排程，不追发积压帧）；本地 `ok/fail/last_err` 每秒及退出时批量 `stats_flush`（临界区）；退出顺序改为「锁内清 running/done/cancel → 打印 state → 释放射频锁 → 锁内清 busy」；启动时锁内二次检查 busy（同 owner 重复 claim 不再 release 正在运行任务的锁） |
| `components/mod_authflood/mod_authflood.c` | 同上（沿用 `deauth_burst` / `deauth_interval_ms` 设置；`EVT:authflood.stat` 格式不变） |
| `components/mod_probeflood/mod_probeflood.c` | 同上（本地统计每秒 + 退出时 flush；无 `last_err` 字段保持不变） |
| `components/mod_beacon/mod_beacon.c` | 24 槽位伪 AP 池 + `slot_seed_random/preset`：每个伪 AP 固定 BSSID/SSID 连发 16 帧（`BEACON_SLOT_TTL`）后再换身份；预设模式 24 个预设各自固定 BSSID（与旧实现同一算法 `h=(idx+1)*2654435761u`），槽位换种子后仍复用同一预设；其余节拍/统计/生命周期同 deauth |
| `components/mod_ble_spam/mod_ble_spam.c` | `sent/errors` 计数加锁；退出/失败路径先清本任务状态再释放 busy；启动锁内二次检查；失败时补发 `EVT:task.state:...state:"error"` |
| `components/mod_ble_extra/mod_ble_extra.c` | `wait_flag()` 5ms 轮询等 GAP 回调；connectflood：terminate 后等 DISCONNECT 回调（500ms 上限）再继续；drop：等待 CONNECT 结论（3s，超时 `ble_gap_conn_cancel()`），用 `s_drop_conn_active` 判断连接（修复 `conn_handle==0` 不断开），断开后等 500ms 内 DISCONNECT；`sent/events` 只在成功连上时自增、失败计 `errors`；所有模式退出顺序修正 + 锁内 busy 设置 |
| `components/mod_evilportal/mod_evilportal.c` | 切 2.4G + 写 AP 配置后显式 `radio_core_set_channel(p.ap.channel)`；stop / 启动失败 / DNS socket·bind 失败统一 `radio_core_restore_default_ap()`；DNS 失败输出 error 事件；`dns_queries` / `http_hits` / 凭据读取加锁 |
| `components/chimera_core/include/chimera_version.h` | `0.10.0-attackopt` |
| `components/webui/www/index.html` | CSS/JS 缓存串 `?v=0.10.0` |
| `docs/USAGE.md` / `docs/ROADMAP.md` / `README.md` | 更新说明与版本号 |

### 验证状态

- ✅ **CI 构建通过**：GitHub Actions `firmware-builds` run `52786122295`（commit `b92896b`，ESP-IDF v5.5.4 容器、esp32c5，job `163387190568` success，1261/1261 步，无编译警告）。
  - `chimera-c5.bin` = 1,583,360 B（0x182900，app 分区 3MB 剩余 50%），sha256 `ccf81725cf1b1c9ab011bcec8d4c0b6ee42cfd4511e6fdfea4f66f88fad01284`。
  - `merged-chimera-c5.bin` = 1,648,896 B（0x192900，可从 0x0 直接刷），sha256 `d8799d1e436faf70f75c01a6d77529f84294a1d89d97c3c81a86f34ff89e6055`。
  - CI artifact `chimera-c5-firmware`（id `18255876422`，保留 30 天），含两个 bin 与 `sha256sums.txt`；也可在 Actions 页面按 run 下载。
  - 首次 push `5db06ae` 的 CI 失败原因：`ble_gap_connect_cancel` 函数名写错（NimBLE 实际为 `ble_gap_conn_cancel()`），`b92896b` 修正后重新构建通过。
- ℹ️ 本机（Windows，无 ESP-IDF / 编译器 / WSL）无法 `idf.py build`；以上结果由 push main 自动触发的 CI（`.github/workflows/firmware.yml`）给出。
- 未上板：节拍、Beacon 池效果、BLE drop/connectflood 状态机、Evil Portal 信道修复均只经过代码审查 / CI 编译，需实机复测。
- 兼容性：`/api/attack/status` 字段、WebUI、桌面软件解析不变；`info` 的 `ver` 变为 `0.10.0-attackopt`。

## v0.11.x 实机攻击测试与修复（2026-12-30/31，ESP32-C5 rev v1.2，COM5 USB Serial/JTAG）

> 本轮起开始真实上板：Windows 主机（无 IDF）+ GitHub Actions 构建 + 下载 artifact + `python -m esptool ... write_flash 0x0 merged-chimera-c5.bin` 直接刷 COM5（esptool 因中文用户名路径报 `[Errno 22]`，固件先拷到 `C:\ProgramData\ChimeraC5\` 后刷写正常）。
> 测试对象仅限自有设备：本机 SoftAP `ac:a2:6a:24:1e:e5`（信道 6）、不存在的 dummy BSSID（吞吐探针）、BLE 周边设备（短时 2–3s）。未对任何第三方 AP 发起测试。

### v0.10.0 首次上板（CI artifact 18255876422）

- 已刷入并启动：`info` → `ver=0.10.0-attackopt`，heap ≈ 123 KB。
- Beacon（6 信道, 2s, 20ms）与 Probe（2s, 10ms）正常结束，无驱动报错。
- **Deauth 0 发送**：2s 运行 1s 时 `EVT:deauth.stat:{"sent":0,"failed":204}`；串口 `E wifi:unsupport frame type: 0c0`、`W deauth: 80211_tx failed: ESP_ERR_INVALID_ARG`。**Auth flood** 同样：`unsupport frame type: 0b0`。
  - 根因：ESP-IDF v5.5.4 的 ESP32-C5 官方 `libnet80211.a` 中 `ieee80211_raw_frame_sanity_check` 只放行 Beacon(0x80)、Probe Req/Resp(0x40/0x50)、Action(0xD0)，拒绝 Deauth(0xC0) / Auth(0xB0)。此前固件每秒约 200 次重试并刷错误日志，永远 sent=0。
- BLE：`ble.spam 0 2`、`ble.ibeacon 2`、`ble.eddystone 2`、`ble.connectflood 2`、`ble.drop 2`、`ble.jammer 2` 全部 `done`（无统计数字段，未能判断真实发送数）；`ble.drop 2` 实际耗时约 2.93s。
- Evil Portal：`run evilportal --authorized` → `EVT:evilportal.state:running`，`status evilportal` = running → `stop evilportal` → `EVT:task.state:done`，日志 `evil portal started` / `evil portal stopped, AP restored`，状态 done。

### v0.11.0-c5tx（commit `35f4362`，CI run `52788431920`，artifact `18257336603`）

- 产物：`chimera-c5.bin` 1,585,552 B（0x183190，sha256 `baf125409dff461d2eb57dcaafaee44b84e3ce41fb8a1fc3806d2cc719f080b1`）；`merged-chimera-c5.bin` 1,651,088 B（0x193190，sha256 `f3b14360262ae50d80cf43a754be003719601f273feffe909a282ef107458576`）。
- CI 新增步骤：构建前运行 `python tools/patch_c5_tx.py`，对容器内 `$IDF_PATH/components/esp_wifi/lib/esp32c5/libnet80211.a` 做 1 字节补丁（0xD0→0xC0，社区 Deauth-only 变体），自动备份 `.orig`，`--check/--revert` 可校验/回滚；补丁仅作用于 CI 本地 SDK，不入库二进制。
- 实机结果（v0.11.0）：
  - **Deauth 2.4G 生效**：自有 SoftAP 目标，2s → 1s 时 `sent=204`，最终 `sent=400, failed=0`（20ms×4 帧 ×100 轮 = 400，节拍准确）。
  - Authflood 仍被拒（0xB0 不在放行表）：快速失败生效，约 0.38s 结束，`EVT:authflood.unsupported`，4 帧失败后停止（不再刷屏）。
  - Beacon 2s@20ms → `51`（1s）/`100`（终值），failed=0；Probe 2s@10ms → `101`/`200`，failed=0。
  - BLE 终值计数：`ble.spam` 20/0，`ble.ibeacon` 20/0，`ble.eddystone` 20/0，`ble.connectflood` 20/0，`ble.jammer` 91/0（sent/errors）；`ble.drop 2` 实际 3.89s（bug，见下）。
- 发现 bug：`ble.drop` 连接等待循环不看 `end_us`，2s 任务被 2.5s connect 超时拖到 3.89s。

### v0.11.1-c5tx（commit `146e068`，CI run `52789582507`，artifact `18257326637`）

- 产物：`chimera-c5.bin` 1,585,664 B（0x183200，sha256 `5c8b308294a817222db5df084f72351ac6fe340759109e47dba68d9ee6755875`）；`merged-chimera-c5.bin` 1,651,200 B（0x193200，sha256 `59fc5cce9804ae0b3c9aa288a18fcce1c27964e6dd947e934cf22ac8f03669ad`）。
- 补丁升级为 2 字节（`tools/patch_c5_tx.py`）：`addi a3,zero,0xD0; beq a5,a3,allow` → `addi a3,zero,0xB0; bgeu a5,a3,allow`，放行 0xB0..0xF0 管理子类型（Auth 0xB0 / Deauth 0xC0 / Action 0xD0 / Action-NoAck 0xE0），Beacon/Probe 分支不动。需用 12 字节唯一模式 `9306000d638cd702b7060000` 定位（短模式在库中出现 2 次，已改用 12 字节）。
- 实机结果（v0.11.1）：
  - Deauth 2.4G：`204`@1s / `400` 终值，failed=0。**5G**：对自有 BSSID 在 36 信道发 1s → `sent=200, failed=0`（仅验证驱动放行，未对任何真实 5G AP 测试）。
  - **Authflood**：不再被帧类型检查拒绝，但 2s 仅 `sent=63, failed=337`（1s 时 47/153），失败原因是 `ESP_ERR_NO_MEM`（并非 ESP_ERR_INVALID_ARG）。换 dummy BSSID 02:00:00:00:00:01 结果相同（49/155@1s，63/337 终值）→ 不是本机 SoftAP 回环响应导致，而更像驱动对伪造 SA Auth 帧的 TX/状态资源限制（前 ~47 帧后开始大量失败）。**暂记为部分可用，待做 NO_MEM 退避或降低 burst。**
  - `ble.drop` 时限修复：2s → 2.38s（sent=1/errors=0/events=1）；3s → 3.38s（sent=0/errors=1/events=0，连接超时被 end_us 取消）。不再超出时限 ~1.9s。
  - 其余工具与 v0.11.0 同（BLE/Beacon/Probe 的 sent 计数均正常）。
- 桌面软件 1.6.1（`tools/desktop/chimera_ctl.py` 与 WebUI 内嵌副本一致修改）：`task.state:"error"` 现在会清除运行中标记并显示「出错（驱动拒绝或初始化失败）」；CI `desktop-builds` run `52788431899`（commit `35f4362`）windows/linux 均 success。

### 仍待办

- 修改 `docs/USAGE.md` 的 Deauth/Authflood 说明：**本地直接 `idf.py build` 不打补丁时 C5 会 fail-fast**；需先 `python tools/patch_c5_tx.py` 再 build（CI 已自动执行）。补丁只针对 IDF v5.5.4 的 esp32c5 库，升级 IDF 后脚本会拒绝未知布局。
- Authflood 的 NO_MEM：尝试 `ESP_ERR_NO_MEM` 时短暂退避（1–3ms）/降低 burst 或重试单帧，看成功数能否提高；然后找第二台授权 AP（不要用邻居网络）做真实对端验证。
- 上板复测 v0.10.0 的 Evil Portal 修复（v0.11.x 代码未改该模块）；尝试把 PC 临时连接到 `ChimeraC5-1EE4` 验证 WebUI `/api/attack/status` 新计数与页面。
- 实机已确认：Beacon/Probe/BLE 发送计数与节拍正常；`ble.drop` 只统计到一次成功连接（周边 BLE 设备），未验证对端真的断链。

## v0.11.2–v0.12.0 实机迭代 + BOOT 按键/开机自动扫描（2026-12-31 凌晨，COM5）

### 版本与 CI

| 版本（commit） | CI firmware-builds | 内容 / 实机结果 |
|---|---|---|
| v0.11.2-c5tx（`7b76a54`） | run `52790842456` success | Authflood SA 池试验：每颗新启动随机 2s，`pool=1/4/8/16/32/64` → sent `77/71/78/76/72/76`、failed `323/329/322/324/328/324`（default 72/328）；池大小无效，已回退 |
| v0.11.3-c5tx（`4e59fed`） | run `52791785439` success | Authflood NO_MEM 退避：命中 NO_MEM 立即结束本轮；整轮 0 成功时 20→40→80→160→200ms 退避，成功清零。实测 v0.12.0 上 2s：`sent=62, failed=57`（v0.11.1 为 63/337）；成功帧数不变，白失败大减 |
| v0.11.4-btnprobe（`c49b78c`） | run `52793104587` success（artifact `18257069974`） | 临时 GPIO 探测固件（300s 轮询 0-12,15?,23-26,28 的候选脚）。固定后已从代码移除 |
| **v0.12.0-buttons（`57e0cae`）** | run `52795083244` success，artifact `18258833397` | 当前已刷固件：BOOT 按键开关不限时 Beacon；开机自动扫描 WiFi+BLE（`boot_scan` 可关）；含 v0.11.3 退避。`chimera-c5.bin` 1,594,192 B sha256 `02e0f3d74504546cb04d826881ba63b0b993cebe6261096092da6be2b5bc0351`；`merged` 1,659,728 B sha256 `b125727b265c9366f2f26ab7893587d437bb925114a2a8c6afbc368479940594` |

### 按键探测结论（实测）

- 探测固件（v0.11.4-btnprobe）基线：候选 18 个脚全为 1（内部上拉）。
- 第一次按用户所说“第一个/第二个按钮”：串口只记录到 COM5 消失→重新枚举→`ESP-ROM` 重启，无 GPIO 变化 → 说明其中一个是 **RESET（CHIP_EN）**。
- 让用户只按“不重启的另一个按钮”3 下：`BTNPROBE change pin=28 level=0` → 200ms 左右后 `level=1`，连续 3 次 → **BOOT = GPIO28，低电平有效**。
- 因此本板只有 1 个可编程按键；用户确认调整为：**BOOT 只负责开关信标，扫描改成开机自动执行**。

### v0.12.0 功能（已刷入 COM5 并实测）

- `components/chimera_buttons/`（新）：`chimera_buttons_start()` → 创建按键任务（GPIO28 输入上拉、10ms 轮询、40ms 消抖、按下沿触发）和开机扫描任务。
  - 按键：若 `wifi.beacon` 在运行 → `mod_beacon_stop()`；否则读设置 `ap_channel`、检查上次扫描中信号最强 2.4GHz AP（排除本机 AP MAC）→ 用其信道（无则 `ap_channel`），`mod_beacon_configure(ch, 0, beacon_interval_ms, 0)` → `wifi.beacon->run()`（即 secs=0 不限时）。若 `wifi.scan`/`ble.scan` 正在占射频，先 stop 它们并等释放（≤1.5s）。其它 owner 占用则 run 返回 busy 并打印。
  - 开机扫描：设置 `boot_scan=1`（默认）时延迟 1.8s → `wifi.scan->run()` → 等 `mod_scan_is_running()` 结束（≤45s）→ 等射频释放（≤2.5s）→ `ble.scan->run()`（最多重试 10 次 200ms）。期间若 owner 被按键改成 `wifi.beacon` 则 `aborted` 不启动 BLE。
  - 事件：`EVT:buttons.ready:{"boot_scan":N,"gpio":28}`、`EVT:button.press:{"gpio":28}`、`EVT:button.beacon:{"state":"start|stopping","ch":N,"err":"..."}`、`EVT:bootscan:{"state":"start|wifi_done|ble_started|done|disabled|skip|wifi_err|wifi_timeout|aborted"}`。
- 设置 `boot_scan`（NVS 键 `boot_scan`，默认 1）：`chimera_settings_t.boot_scan`、load/save/sanitize；CLI `get/set boot_scan`；`/api/settings` JSON 字段+POST 校验；WebUI 设置页「开机与按键」复选框（zh/en/ja i18n）。重启后生效。
- 版本：`0.12.0-buttons`；WebUI 缓存串 `?v=0.12.0`。桌面软件未改（仍 1.6.1，不显示新的 boot_scan 设置/按键说明）。

### v0.12.0 实机验证（ESP32-C5 rev v1.2，COM5）

- 刷入 CI artifact 后开串口（会复位）：`ChimeraC5 v0.12.0-buttons`；`EVT:buttons.ready:{"gpio":28,"action":"beacon_toggle"}` 与 `{"boot_scan":1,"gpio":28}`。
- 开机自动扫描：`EVT:bootscan start` → `wifi.scan.band 2.4g count=52`、`5g count=13` → `EVT:task.state wifi.scan done` → `bootscan wifi_done aps=65` → `bootscan ble_started err=ESP_OK` → 约 8s 后 `EVT:task.state ble.scan done`。另一轮为 57 个 AP；总耗时约 21s（WiFi 扫描约 10s + BLE 8s）。
- BOOT 按键（用户实际按）：`EVT:button.press:{"gpio":28}` → `EVT:button.beacon:{"state":"start","ch":1,"err":"ESP_OK"}`（ch1 为上次扫描最强 2.4G AP 信道）→ `beacon.stat sent=21`（1s）、`42`（2s）→ 约 6s 后再按 → `button.beacon:{"state":"stopping"}` → `beacon.stat sent=123` → `EVT:task.state:{"tool":"wifi.beacon","state":"cancelled"}`。期间未重启。
- `boot_scan` 关闭：串口 `set boot_scan 0` → `get boot_scan`=0 → `reboot`：只出现 `EVT:bootscan:{"state":"disabled"}` 与 `EVT:buttons.ready:{"boot_scan":0,...}`，没有 wifi/ble 扫描事件。测试后 `set boot_scan 1`，`get boot_scan`=1（已恢复）。
- Authflood v0.11.3 退避在同版固件上验证：等自动扫描完成后 `run wifi.authflood ac:a2:6a:24:1e:e5 6 2.4g 2 --authorized` → `EVT:authflood.stat:{"sent":46,"failed":28}`（1s）→ `{"sent":62,"failed":57}`（终值），耗时 2.00s；对比 v0.11.1 的 63/337 失败大减。

### 未验证 / 待办（本轮）

- **未在浏览器里验证 WebUI 设置页的新「开机与按键」分组**（固件页面已内嵌，i18n 已加；需要对端连热点目检表单提交/回读）。
- 未专门实测“自动扫描进行中按 BOOT 打断扫描再开信标”的路径（代码已处理 stop+等待）；`boot_scan` 改动的“保存即生效”未做（文档说明重启生效）。
- 桌面软件 1.6.1 的设置页还没有 `boot_scan` 字段/按键说明（它只更新固定字段，忽略新增 JSON 字段不会坏）。
- 上轮遗留：Authflood 真实对端验证、WebUI `/api/attack/status` 页面实测、Evil Portal 新修复复测。

## v0.12.1/v0.12.2 Authflood 接口对比与 NO_MEM 冷却（2026-12-31 凌晨，COM5）

- **v0.12.1-c5auth（`c50e7d0`，CI run `52800012837` success）**：Authflood 改用 `WIFI_IF_STA` + 手动 seq、`en_sys_seq=false`（参考社区 C5 deauther 做法）。
  - 实机 2s：`sent=69..76, failed=62..63`（v0.12.0 AP 接口为 `sent=53..70, failed=62`）→ 差别不大、无明确收益。
  - 新发现：在 Authflood 结束后**立刻**运行 Deauth 1s，两种接口的版本都只有 `sent=21, failed=179`，错误 `ESP_ERR_NO_MEM`；等 3s 后再跑 Deauth 恢复 `sent=200, failed=0`。注意：这与“帧类型被拒”无关，是 Authflood 的 NO_MEM 留下的 TX 资源耗尽，会连累紧接的下一个工具。
- **v0.12.2-c5auth（`7976af5`，CI run `52801331896` success，artifact `18260474066`）**：
  - Authflood 回退到 `WIFI_IF_AP` + `en_sys_seq=true`（保留 v0.11.3 退避）。
  - 若 Authflood 曾发生 `ESP_ERR_NO_MEM`，在仍持有射频锁时最多冷却 3s（100ms 步进、`stop` 可提前打断），再 restore AP 并释放锁；`EVT:task.state:"done"` 在冷却后发出。
  - 实测：Authflood 2s 任务总耗时 **4.98s**（2s 发送 + 3s 冷却），`EVT:authflood.stat` 终值 `sent=72, failed=62`；**刚 done 立刻** Deauth 1s → `sent=200, failed=0`（修复前 21/179）。未触发 NO_MEM 时不冷却。
  - 回归：v0.12.1 上 fresh deauth 1s = 200/0；v0.12.2 上同样 200/0；BOOT/开机扫描代码未动。
  - 产物：`chimera-c5.bin` 1,594,240 B sha256 `32860f0175c963ef89a84dd7ee32174d5c3eab8dc657aa2e3769ba66518c2e8c`；`merged` 1,659,776 B sha256 `40f5824ab170c308dfba12294ca52cda54258569b560da792a652959659f6c17`。**已刷入 COM5（当前板上版本 0.12.2-c5auth，boot_scan=1，空闲无任务）**。
- 仍未解决：Authflood 成功帧率（2s ~72 帧）仍受驱动资源上限；未对真实第二台授权 AP 验证。

## v0.13.0/v0.13.1 芯片温度显示与热保护（2026-12-31 下午/晚，COM5）

### 联网调研（本轮）

- 找到同平台开源项目 [tamvt-dev/esp32-c5-wifi-toolkit](https://github.com/tamvt-dev/esp32-c5-wifi-toolkit)（ESP32-C5 WiFi6 协处理器固件）：
  - 它的 `patch_libnet80211.py` 把 `ieee80211_raw_frame_sanity_check` 整个改成 `return 0`（全放行），比我们的 2 字节最小补丁更激进——我们**不采用**，继续只放行 0xB0..0xF0、保留 Beacon/Probe 检查。
  - 它的 `deauthperf [eco|normal|turbo]` 用 `temperatureRead()` 读芯片温度做降速：**≥80°C 降档（normal→eco），≥90°C 强制 ECO + 20ms sleep**；redline/全 AP 泛洪模式下遇到 `ESP_ERR_NO_MEM` 会 `vTaskDelay(3ms)`（或 `esp_rom_delay_us(500)`）退避（RELEASE_NOTES 明确写「NO_MEM 时让出 3–5ms」）。
  - 它的 Deauth 用 `WIFI_IF_STA` + `en_sys_seq=false` + 手动 seq；dummy 帧速率 normal 约 200 fps。
  - 这验证了我们 Authflood NO_MEM 退避/冷却方向；于是补上**芯片温度 + 热保护**。
- 其他搜索结果基本是 ESP32（非 C5）文章，参考价值低（CSDN 等），未采用。

### 改动（v0.13.0 `1fa93ea` → v0.13.1 `d4c13e0`，当前已刷）

| 文件 | 改动 |
|---|---|
| `components/sysmon/sysmon.c` / `include/sysmon.h` | `temp_sensor_ensure()` 安装并开启内置温度传感器（`TEMPERATURE_SENSOR_CONFIG_DEFAULT(20, 100)`）；每秒 `read_temp_c_x10()` 写入 `sysmon_info_t.temp_c_x10`（0.1°C，`INT16_MIN`=N/A）；新增 `sysmon_thermal_guard(int16_t*)`：≥80°C THROTTLE、≥90°C STOP、STOP 后 <85°C 解除、正常 <75°C 回 OK；状态变化打印 `EVT:thermal:{"temp":xx.x,"state":"ok|throttle|stop"}`；传感器不可用时恒 OK |
| `components/sysmon/CMakeLists.txt` | REQUIRES 加 `esp_driver_tsens esp_wifi` |
| `components/mod_deauth/authflood/beacon/probeflood` | 每个发送轮次调用 `sysmon_thermal_guard(NULL)`：STOP → `thermal_stop=true` 跳出循环，打印 `EVT:<tool>.thermal:{"state":"stopped"}`，`EVT:task.state` 记 `cancelled`；THROTTLE → 本轮步进 `interval × 4`。CMake `PRIV_REQUIRES` 加 `sysmon` |
| `components/webui/webui.c` | `/api/sysinfo` 增加 `"temp_ok":true|false,"temp_c":"xx.x"`（字符串） |
| `components/webui/www/index.html` / `app.js` | 顶栏新增「温度」pill（i18n zh/en/ja `sys.temp`），`temp_ok` 为 true 时显示 `xx.x°C`，≥65 orange、≥80 red，否则 `N/A`；缓存串 `?v=0.13.1` |
| `components/chimera_core/include/chimera_version.h` | `0.13.1-thermal` |

### v0.13.0 实机发现并修复

- 刷 v0.13.0（CI run `52950005557`）后串口：`W (1316) sysmon: temperature sensor install failed: ESP_ERR_INVALID_ARG`。查 ESP-IDF v5.5.4 `components/soc/esp32c5/temperature_sensor_periph.c` 的表：只有 5 档（50–125 / 20–100 / -10–80 / -30–50 / -40–20），`range_min >= 档min && range_max <= 档max` 才算命中，`20~110` 不在任何一档 → 失败。改为 **20~100**。
- v0.13.1（CI run `52952484428`，artifact `18323843934`）：`I (1317) sysmon: temperature sensor ready (range 20~100C)`。

### v0.13.1 实机验证

- 开机：`ChimeraC5 v0.13.1-thermal`，`info` heap≈87 KB；传感器 ready；`boot_scan=1` 自动扫描正常完成（Wi-Fi 50 AP + BLE done）。
- Deauth 1s：`EVT:thermal:{"temp":32.1,"state":"ok"}`，`EVT:deauth.stat:{"sent":200,"failed":0}`。
- **10s Deauth**（自有 SoftAP，2.4G ch6，burst4/20ms）：每秒约 200 帧：204/404/608/808/1008/1208/1408/1612/1812，终值 **2000**，failed=0，耗时 10.03s；温度未到 80°C → 未降速/中止。
- 10s Beacon（ch6, 20ms）：终值 500 帧 failed=0（每秒 ~50）；结束后 1s Deauth 仍 200/0。
- 传感器读数只在状态变化时打印（`EVT:thermal`），本轮室温约 32°C；**80/90°C 降速与中止路径未实测**（需主动加热，未做）。
- 产物：`chimera-c5.bin` 1,600,400 B sha256 `c7e921f4403f1d7ff499ca930211e37f9c302ebc41c4759072f519cc72aab379`；`merged-chimera-c5.bin` 1,665,936 B sha256 `5d67540dce4ab1e830b36a2cde71d49cb2256eb096020dce786282c054cc7646`。**已刷 COM5**。

### 仍待办

- 热保护 80/90°C 阈值未实测（逻辑审查+编译通过）；可选：WebUI 攻击页显示当前温度/降档状态。
- 上轮遗留：浏览器目检新设置分组/温度 pill、Authflood 真实对端验证、WebUI `/api/attack/status` 实测。

## v0.13.2-thermal：热保护扩展到 BLE 广播（2026-12-31 晚，COM5）

- commit `634a686`（CI run `52956992206` **failure**）→ `9ebb485`（CI run `52957848970` **success**，artifact `18327481586`）。失败原因是 `mod_ble_extra.c` 的 `thermal_stop` 在 `drop` 分支 `goto finish` 时尚未声明/初始化（`-Werror=maybe-uninitialized`）；移到函数前部后修好。
- 改动：`mod_ble_spam.c`（`ble.spam`）与 `mod_ble_extra.c`（ibeacon/eddystone/connectflood/jammer）广播循环调用 `sysmon_thermal_guard(NULL)`；≥80°C 间隔 ×4（jammer 20→80ms，其余 `spam_ms`×4）；≥90°C 跳出后 `ble_gap_adv_stop()` + 打印 `EVT:<tool>.thermal:{"state":"stopped"}`，state=`cancelled`；`ble.drop` 的 `drop_flood_loop` 未接入。两个组件 `PRIV_REQUIRES` 加 `sysmon`。
- 实机（已刷 v0.13.2，`ver=0.13.2-thermal`）：开机传感器 ready（20~100C），`EVT:thermal:{"temp":32.1,"state":"ok"}`；2s：ble.spam 20/0、ibeacon 20/0、eddystone 20/0、connectflood 20/0、jammer 90/0；ble.drop 2.07s 正常 done（无目标 sent=0）；Deauth 1s 仍 200/0。80/90°C 路径仍未实测。
- 产物：`chimera-c5.bin` 1,600,912 B sha256 `7878392ff6b6ed39e28172374277f69174854835d51ae14899ba914d36d2b84b`；`merged-chimera-c5.bin` 1,666,448 B sha256 `d807fd88183a4e5a4b7a9b3e94fa6db644a638b20424333e888ecc885e6f31a4`。**已在 COM5 板上，boot_scan=1**。
- 待办：80/90°C 实测（加热或阈值注入测试）、`ble.drop` 热保护、WebUI 攻击页显示温度/状态、浏览器目检、Authflood 对端验证。

## v0.13.3-thermal：串口 temp 命令 + 40s Deauth 压测（2026-12-31 晚，COM5）

- commit `79037c2`（CI run `52960771478` **success**，artifact `18328925008`）：`cmd_bus.c` 新增 `temp` 命令（`TEMP:{"ok":true,"temp_c":32.1,"state":"ok"}`，`sysmon_thermal_guard(&t)` 带出温度与状态；传感器不可用 `ok:false`），`help` 增一行，`chimera_core` `PRIV_REQUIRES` 加 `sysmon`；`app.js` 攻击页中文 `atk.note` 补热保护说明；版本 `0.13.3-thermal`，WebUI 缓存串 `?v=0.13.3`。
- 注意：v0.13.3 第一次下载 artifact 时 `productionresultssa32.blob.core.windows.net` DNS 失败，导致我重复刷了一次旧的 v0.13.2 缓存包（`ci_build` 未更新）——确认后重新下载新包（sha256 `368437a5…9c37d6`，1,666,992 B）并刷入；最终板上 `info` 确认 `0.13.3-thermal`。以后刷写前必须比对 `sha256sums.txt` 与预期版本。
- 实机：`ChimeraC5 v0.13.3-thermal`，传感器 ready；3 次 `temp` 都是 `TEMP:{"ok":true,"temp_c":32.1,"state":"ok"}`；Deauth 1s = 200/0。
- **40s Deauth 压测**（自有 SoftAP，2.4G ch6，burst 4/20ms）：`EVT:deauth.stat` 每约 2s 一跳：204/404/608/…/8000，终值 **sent=8000 failed=0**，耗时 40.0s（约 200 帧/秒）；温度 32.1→33.1°C，全程 state=ok 未触发 80°C 降速；压测后 1s Deauth 仍 200/0。
- 产物：`chimera-c5.bin` 1,601,456 B sha256 `b60313625b12f1c859fcaf275f13a3ed104fc046ba3a2e5fe6b8f73d4295c920`；`merged-chimera-c5.bin` 1,666,992 B sha256 `368437a594d75a8ef5965502989a176494e8d64317b582fe3f6fbaf9869c37d6`。**已在 COM5 板上，boot_scan=1**。
- 待办：80/90°C 路径仍只在逻辑层面验证（可考虑临时注入阈值做单测后用正常固件刷回）；`ble.drop` 热保护未加；WebUI 攻击页温度实时显示可做（目前只有顶栏 pill）。

## v0.13.4-thermal：ble.drop 也接入热保护（2026-12-31 晚，COM5）

- commit `e1cea75`（CI run `52964460885` **success**，artifact `18329064966`）：`drop_flood_loop()` 改为返回 `bool`（true = 因 ≥90°C 停止）；循环里调用 `sysmon_thermal_guard(NULL)`：STOP → `goto out` 取消扫描、断开连接、`thermal_stop=true` → `finish` 打印 `EVT:ble.drop.thermal:{"state":"stopped"}`、state=`cancelled`；THROTTLE → 仅将空闲等待 100ms ×4。至此外面所有 Wi-Fi/BLE 主动工具都有热保护。
- 实机（已刷 v0.13.4，`ver=0.13.4-thermal`）：传感器 ready，`TEMP:{"ok":true,"temp_c":32.1,"state":"ok"}`；`ble.drop 3` 3.01s（sent=1, errors=0, events=1）；`ble.spam 0 2` 2.07s done；`ble.jammer 2` 2.07s done；Deauth 1s 200/0。
- 产物：`chimera-c5.bin` 1,601,648 B sha256 `e1c0cb2714f24c1810d05a2e214e1f26792700534d2bb1917152a59fd5b8b56a`；`merged-chimera-c5.bin` 1,667,184 B sha256 `60bf417db8e26e5bea9e4509e0ee7ceb49708142c351cfb45b6f9a35f52b4991`。**已在 COM5 板上，boot_scan=1**。
- 补充压测（同板 v0.13.4）：`ble.spam 0 15` 15.05s sent=146/errors=0；`ble.jammer 10` 10.07s sent=446/0；`ble.connectflood 5` 5.08s sent=49/0；30s Deauth 30.0s sent=6000/0，温度 32.1→33.1°C 全程 ok；15s jammer sent=674/0，温度 33.1°C。均未触发 80/90°C 路径（室温）。heap≈87 KB。

## v0.14.0-authopt：Authflood burst 实机 sweep 与固定 1 帧/轮（2026-12-31 深夜，COM5）

- **背景**：Authflood 仍受 NO_MEM（2s ~70 成功）；想通过调整 burst/interval 提高成功数。先用 `set deauth_burst` / `set deauth_interval_ms` 在 v0.13.4 上做 2s sweep（每轮前等 3.5s，自有 SoftAP，测完恢复 4/20）：
  - burst 1/2/4/8/16 @20ms → sent **70/67/66/69/70**，failed **15/50/55/62/65**；
  - burst 1 @50ms → sent 40, failed 0, 1.99s（无 NO_MEM）；@100ms → 20/0, 1.93s；
  - burst 2 @50ms → 68/9；burst 4 @50ms → 68/28；burst 8 @50ms → 68/30。
  - 结论：成功上限于 ~35/s（2s ~70）与 burst 无关；大 burst 只是增加 NO_MEM 失败。
- **改动（commit `cf5db8a`，CI run `52986773202` success，artifact `18338524148`）**：`mod_authflood.c` 中 `int burst = 1;`，不再读取 `deauth_burst`；间隔仍读 `deauth_interval_ms`。版本 `0.14.0-authopt`，WebUI `?v=0.14.0`。
- **实机验证（v0.14.0，COM5）**：`ChimeraC5 v0.14.0-authopt`，传感器 ready、`boot_scan=1`（Wi-Fi ~50 AP + BLE 完成）；`get deauth_burst=4`、`deauth_interval_ms=20`；Deauth 1s → 200/0；Authflood 2s → 1s 50/1、终值 **67 sent / 15 failed**、耗时 5.04s；立刻 Deauth 1s → 200/0；`TEMP` 34.1°C ok。
- 产物：`chimera-c5.bin` 1,601,488 B sha256 `c1ada81042d8cd701311e2d7a66d5a0ef5753c8edbab4c29273f17b49d57d506`；`merged-chimera-c5.bin` 1,667,024 B sha256 `2240d428d4c21b98f6924cef03391c4ed772f6ecc469ed4b1e37ff864af81849`。**已刷 COM5，boot_scan=1，空闲**。
- **安全注意**：期间为了验证 WebUI 临时把开发机 WLAN 连到设备热点，用户明确说“**不要连接他的wifi啊**”。已切回 `ChinaNet-403-5G` 并确认联网正常。**后续禁止再自动连接 `ChimeraC5-1EE4` / 设备热点**；设备 WebUI 验证只能做静态/API 代码检查，或在用户明确允许下进行。
- WebUI HTTP 一次性验证结果（当时 v0.13.4）：`/api/sysinfo` → `temp_ok:true,temp_c:"32.1"`；`/api/settings` → `boot_scan=1`；`POST boot_scan=1` ok；`POST boot_scan=2` 400 invalid: boot_scan；HTML 有 boot_scan 复选框 + temp-val；app.js 含 temp_ok/sys.temp/boot_scan。仍未做真实浏览器渲染/交互目检。
- 待办：Authflood 真实对端验证（需要第二台授权 AP，不能用邻居网络）；80/90°C 热保护阈值未实测；`ble.drop` 热路径未实测；WebUI 攻击页要实时温度可再做。

## v0.14.1-authopt：Authflood 冷却可观测化（2026-12-31 深夜，COM5）

- commit `4ac4ae1`（CI run `52987817260` **success**，artifact `18339806113`）：`mod_authflood_status_t` 新增 `cooling`；冷却开始/结束打印 `EVT:authflood.cooling:{"state":"start","ms":3000}` 与 `{"state":"done"}`；`/api/attack/status` 的 `authflood` 增加 `"cooling":true|false`；WebUI `renderAttack()` 在 `af.cooling` 时显示 `冷却中… N`（i18n `atk.st.cooling` zh/en/ja）；启动时重置 `s_st.cooling=false`。
- 实机（已刷 v0.14.1，COM5）：`ver=0.14.1-authopt`，传感器 ready、`boot_scan=1`（Wi-Fi 约 50 AP + BLE done）；Authflood 2s 时间线：1.06s `stat 50/1` → 1.98s `stat 65/16` → `cooling start ms=3000` → 4.98s `cooling done` → `task.state done`；随后 Deauth 1s = **200/0**；`TEMP` 33.1°C ok。
- 产物：`chimera-c5.bin` 1,601,840 B sha256 `3425e593bca4395e9732acd4a7a72ac5d3b79ec185ce05d96496b95f394177ce`；`merged-chimera-c5.bin` 1,667,376 B sha256 `695dd849c8c7e2c81282c81a4fb8c138566a6e164f8968973c33d5ea7ec91985`。**已在 COM5 板上，boot_scan=1，空闲**。
- 用户要求：不要连接设备热点。本轮仅用串口验证，未触碰 WLAN。

## v0.15.0-thermalcfg：可配置热保护阈值 + THROTTLE/STOP 路径实机验证（2026-12-31 深夜，COM5）

- 背景：80/90°C 写死在 sysmon_thermal_guard，室温只到 33°C，降速/中止路径一直未实测。改为设置项后可调，也可用低阈值实测路径。
- commit `d0cbf3e`（CI run `52989050225` **success**，artifact `18338539110`）：
  - `chimera_settings_t` 新增 `thermal_throttle`（键 `thr_c`，20–100，默认 80）与 `thermal_stop`（键 `stp_c`，21–110，默认 90，须 > thr_c）；load/save/sanitize。
  - `cmd_bus.c`：`get/set thr_c`、`stp_c`（范围校验 + `stp_c must be > thr_c`）。
  - `sysmon.c`：`sysmon_start()` 读取设置并缓存 `s_thr_c/s_stp_c`；`sysmon_thermal_guard()` 用变量阈值（thr、stp、stp-50、thr-50 滞回）；CMake REQUIRES `chimera_settings`。修改阈值**重启后生效**。
  - `webui.c`：`/api/settings` 增 `thr_c/stp_c` 字段；POST 校验范围与交叉条件 `stp_c<=thr_c` → bad。`index.html` 新「热保护（重启后生效）」分组两个 number 输入；`app.js` fillForm/buildFormBody/i18n（zh/en/ja）与提交前交叉校验。
  - 版本 `0.15.0-thermalcfg`，WebUI `?v=0.15.0`。
- 实机（已刷 v0.15.0，COM5）：
  - 默认 `get thr_c=80, stp_c=90`。
  - **THROTTLE**：`set thr_c 31`、`set stp_c 110` → `reboot`（boot_scan=1 自动扫描 57 AP + BLE done）→ `temp` = `TEMP:{"ok":true,"temp_c":32.1,"state":"throttle"}`；`run wifi.deauth ... 2` → `sent=100, failed=0`，耗时 1.94s（正常 2s 为 400 帧；降速后约 50 帧/秒，步进 20→80ms 生效）。
  - **STOP**：`set thr_c 20`、`set stp_c 21` → `reboot`（50 AP + BLE done）→ `temp` = `state:"stop"`；`run wifi.deauth ... 2` → `EVT:deauth.stat:{"sent":0,"failed":0}`、`EVT:deauth.thermal:{"state":"stopped"}`、`EVT:task.state:{"tool":"wifi.deauth","state":"cancelled"}`（首轮发送前中止）。
  - 恢复：`set stp_c 90`、`set thr_c 80` → reboot → get `thr_c=80 stp_c=90 boot_scan=1`；`temp` = `TEMP:{"ok":true,"temp_c":32.1,"state":"ok"}`。当前阈值已恢复默认。
  - CLI 拒绝验证（thr_c=80 时）：`set stp_c 70` → refused: stp_c must be > thr_c；`set thr_c 101` → refused invalid thr_c；`set stp_c 10` → refused invalid stp_c。
- **注意顺序**：从 (20,70) 恢复到 (80,90) 时先 `set stp_c 90` 再 `set thr_c 80` 才可（先设 thr_c 80 会与旧 stp_c 70 冲突被拒）；文档已写明。脚本第一次恢复顺序写反导致板子临时停在 20/70（state=throttle），已按正确顺序恢复并重启确认。
- 产物：`chimera-c5.bin` 1,604,528 B sha256 `c5f3e969c084eb2b10dd98b8e7cc39d807f840a02554749ced649ff9e687778a`；`merged-chimera-c5.bin` 1,670,064 B sha256 `75cc61304246ddd646d632e313d2d922d5d6639de2553e3cf78a34bb26228f0b`。**已刷 COM5（boot_scan=1，热阈值 80/90，空闲）**。
- 未做：新 WebUI 分组浏览器目检（用户禁止再连设备热点）；ble.drop/ibeacon/eddystone/connectflood 的 THROTTLE/STOP 路径未单独测。authflood/ble.spam/ble.jammer 的 THROTTLE/STOP 见下方扩展验证。
- **THROTTLE/STOP 扩展验证（同 v0.15.0，COM5，2026-12-31 晚）**：
  - THROTTLE（31/110）：authflood 2s → 14@1s/25 终值，failed=0，1.94s（正常 65–70）；ble.spam 2s → 5/0（正常 20）；ble.jammer 2s → 25/0（正常约 90）。
  - STOP（20/21）：authflood → 0/0，EVT:authflood.thermal stopped，cancelled 0.06s；ble.spam → 0/0，EVT:ble.spam.thermal stopped，cancelled 0.06s。
  - 已恢复默认：set stp_c 90 → set thr_c 80 → reboot → thr_c=80 stp_c=90 boot_scan=1；TEMP `{"temp_c":33.1,"state":"ok"}`。
  - ble.drop / ibeacon / eddystone / connectflood 的 THROTTLE/STOP 路径随后也已验证（见下）。
  - **其余 BLE 工具验证完成（2026-12-31 深夜，同 v0.15.0）**：THROTTLE(31/110)：ble.ibeacon、ble.eddystone、ble.connectflood 各 2s → **5 sent / 0 errors**；ble.drop 2s → sent=2, events=2, errors=0（2.11s）；STOP(20/21)：上述四工具均 **0 sent/0 errors**、`EVT:ble.<tool>.thermal:{"state":"stopped"}`、state=cancelled、0.06s 内结束。已恢复 `thr_c=80, stp_c=90` 重启，`TEMP:{"temp_c":33.1,"state":"ok"}`；`boot_scan=1`。**所有主动 Wi-Fi/BLE 工具的热降速与中止路径均已实机验证。**

## v0.15.1-webui：WebUI 深度校验与修复（2027-01-01 00:xx）

- 用户指示“继续校验代码，检测错误，特别是 WebUI”。此时 **COM5 已消失**（系统仅 COM4 CH340），不能刷写，只做静态审计/CI 构建。
- **发现并修复 WebUI 真 bug（提交 `dacb4dc`，CI run `53000110608` success，artifact `18343827759`）**：
  1. **粘性 customValidity 导致设置表单无法提交**：v0.15.0 在 submit 中给 `form.stp_c` 设置 `setCustomValidity('stp_c must be > thr_c')`；之后用户改正 `thr_c/stp_c` 时，`input` 监听只清除 `scan_max_ms` 的校验，`stp_c` 旧错误一直保留；再次提交时 `form.reportValidity()` 在交叉校验之前就返回 false，永远提交不了。修复：submit 开头清除 `scan_max_ms`/`stp_c` 的 customValidity 再 `reportValidity()`；`input` 事件同时清两者。
  2. **设置 POST body 512 太小**：所有 22 个字段经 URLSearchParams 提交，31 字符 SSID + 63 字符密码含转义字符时最坏约 600B+ → `settings_post` 的 `char body[512]` 会返回 413。改为 `body[1024]`。
  3. i18n 补全：en/ja `atk.note` 增加热保护说明；zh 说明改为可调阈值。版本 `0.15.1-webui`，WebUI 缓存串 `?v=0.15.1`。
- **自动静态审计结果（全部通过）**：HTML 88 个 id 无重复、标签闭合正常；设置表单 22 个字段全部被 `form.X` 引用；`$()` 引用的 58 个 id 全部存在于 index.html；123 个 `data-i18n` key 在 zh/en/ja 均存在；53 个 `t()` key 三语齐全；`app.js` 的 12 个 `apiFetch` 端点与 15 个 `/api/*` 字符串全部在 webui.c 已注册；settings JSON 字段 ↔ fillForm ↔ buildFormBody ↔ settings_post 接受字段 四方一致；esprima 解析 app.js OK；tree-sitter 解析 webui.c OK。
- **未刷入**：v0.15.1 固件已构建并下载到 `C:\ProgramData\ChimeraC5\ci_v151`：`chimera-c5.bin` 1,605,440 B sha256 `84b2991cb1fae904439fb08c88d7e365e9e5a88671b189e5ff0fed74bd6f953b`；`merged` 1,670,976 B sha256 `61eac01cd145e9d6e44a3aa345132f7154b81267484af084ce4395cf39b1e544`。**COM5 恢复后第一件事是刷 v0.15.1 并验证**（板上仍是 v0.15.0）。
- 浏览器实测仍因“不要连接设备热点”的限制未做。

## v0.15.2-webui：uint8 信道截断修复 + 温度色随阈值（2027-01-01 00:xx）

- commit `3ca1546`（CI run `53001309931` **success**，artifact `18344363378`）。
- 修复：`webui.c` 的 `attack_start_post` 中 deauth / authflood / eapol 三处 `radio_core_channel_valid(..., (uint8_t)ch)` 先截断再校验（`ch=292`→36 在 5G 被误接受）；改为 `ch < 1 || ch > 177 || !radio_core_channel_valid(..., (uint8_t)ch)`。CLI `mod_deauth.c` / `mod_authflood.c` 的 `long ch` 同样补齐 long 范围检查。
- 修复：顶栏温度 pill 颜色写死 80/65°C；改为 `tempThrC/tempStpC` 全局变量，`fillForm(s)` 从 `thr_c/stp_c` 更新，`pollSys()` 用 `tc >= tempStpC` 红、`tc >= tempThrC` 橙。
- 静态审计重跑全部通过（`webui_audit.py`：HTML/id/i18n；esprima；tree-sitter）。
- 产物：`chimera-c5.bin` 1,605,424 B sha256 `0c1072c4d1a8fb7557cdda0100191b0ba6193d3ffab0d6d92b30339df48d682e`；`merged` 1,670,960 B sha256 `358a51d901ca2dd82ea26b351140e03c466d1d64ec2c6bef50ae99cca4101c42`。已下载到 `C:\ProgramData\ChimeraC5\ci_v152`。
- **COM5 仍不存在**（仅 COM4 CH340），v0.15.1 / v0.15.2 均未刷入；板上仍是 v0.15.0-thermalcfg。恢复后第一件事：刷 `ci_v152\merged-chimera-c5.bin` 并做 WebUI 实测（customValidity 修复、thr_c/stp_c 表单、温度颜色）。
- **Headless Edge 真实浏览器校验（2027-01-01，本地 mock，不连设备热点）**：用 `C:\ProgramData\ChimeraC5\webui_cdp_test.py` 启本地 `127.0.0.1:8123` mock API + Edge `--headless=new --remote-debugging-port=9333` + CDP 执行 app.js：
  - 初始：thr_c=80、stp_c=90、boot_scan=true；mock 温度 85.0 → `temp-val`=`85.0°C`，`style.color`=`rgb(255, 179, 71)`（≥80 橙、<90）。
  - 设 thr_c=80/stp_c=70 派发 submit → `stp_c.validationMessage='stp_c must be > thr_c'`、`checkValidity()=false`；改 stp_c=85 派发 input → `validationMessage=''`、`checkValidity()=true`；再派发 submit → 实际 `POST /api/settings`，body 含 `thr_c=80&stp_c=85`，`#set-status`=“已保存（热点设置在射频空闲时立即生效；界面与 LED 设置已生效）”。
  - `location.hash='#attack'`（mock authflood running/cooling/sent=50/failed=1）→ `st-authflood`=“冷却中… 50 / ✗1”，启动按钮 disabled，停止按钮可见；`st-deauth`/`st-blespam` 待机。
  - Runtime.exceptionThrown / console error = 0。
  - 结论：v0.15.1 的 sticky validation 修复、v0.15.2 的温度色阈值逻辑在真实浏览器引擎中通过；仍未在设备端（实际固件 + 实际 Wi-Fi）验证。

## v0.15.2 刷机 + v0.16.0 Deauth reason 轮换（2027-01-01）

### v0.15.2-webui 终于刷入
- 板子 USB 恢复（`USB\VID_303A&PID_1001` 的 MI_00 Ports / MI_02 JTAG / Composite 均 OK，COM5 回来）后刷 `ci_v152\merged-chimera-c5.bin`（sha256 `358a51d9…4101c42`，esptool 校验通过）。
- 启动 `ChimeraC5 v0.15.2-webui`；传感器 ready；`boot_scan=1` 自动扫描（2.4G 52 + 5G 13 AP，BLE done）；`thr_c=80 stp_c=90`；`TEMP 30.1°C ok`；heap ≈ 87 KB。
- **信道截断修复实机确认**：`run wifi.deauth ... 292 5g 1 --authorized` → `err: invalid channel 292 for band 5g`（旧版会 `(uint8_t)292 → 36` 误接受）。Deauth 1s = 200/0。

### v0.16.0-deauthrot（commit `97c67ce`，CI run `53093762804` success，artifact `18383112245`）
- 新增 `deauth_rot`（NVS 键 `d_rot`，0/1，默认 0）：为 1 时 Deauth 每帧轮换 reason `1/3/6/7/8`；`mod_deauth.c` 里 burst 循环改 `frame[24]`（并清 `frame[25]`），不重建整帧，节拍不受影响。灵感来自 esp32-c5-wifi-toolkit 的 `REASONS[]` 轮换。
- 接线：`chimera_settings_t.deauth_rot` + defaults/sanitize/load/save；`cmd_bus.c` `get/set deauth_rot`（0/1，非法拒绝）；`webui.c` `/api/settings` JSON + POST（`apply_num(..., 0, 1, F_BOOL, ...)`）；`index.html` 复选框；`app.js` fillForm/buildFormBody + zh/en/ja i18n。
- 实机（已刷 v0.16.0，COM5）：`deauth_rot=0` → Deauth 1s 200/0；`set deauth_rot 1` → Deauth 2s `204@1s / 400`、failed=0（帧速不变）；`set deauth_rot 2` → `refused: invalid deauth_rot (0|1)`；恢复 `deauth_rot=0`；`TEMP 33.1°C ok`。
- Headless Edge + mock：`deauth_rot=1` 回填复选框勾选；取消勾选提交 → `POST /api/settings` body 含 `deauth_rot=0&deauth_reason=7`；JS 异常 0。
- 静态审计：表单 23 字段 = buildFormBody = settings_post（三方完全一致）；124 个 data-i18n 三语齐全；esprima / tree-sitter / HTML id 审计全过。
- 产物：`chimera-c5.bin` 1,606,752 B sha256 `c9963ed34be15b0c7884d5213fef3d2d108072cd368461dd31a2b303afc4b5a8`；`merged` 1,672,288 B sha256 `60b9b4e051a58afea5d2627e94ff942ff4ddecd65a5dc3c69aa0ffc62966306d`。**已刷 COM5，boot_scan=1，deauth_rot=0，空闲**。
- 待办：reason 轮换对战真实客户端的掉线效果（需第二台授权 AP + 客户端）；设备端 WebUI 目检（受“不连设备热点”限制）。

## v0.16.1-vendorssid：厂商风格随机 SSID + Beacon 端到端验证（2027-01-01）

- commit `721d995`（CI run `53094508612` success，artifact `18383931544`）。
- `mod_beacon.c` 新增 `make_vendor_ssid()`：24 个厂商模板 + 4 位随机后缀（80%），20% 保留纯随机串；`slot_seed_random()` 改调它。预设模式不变。
- **端到端验证（首次拿到“别人能看到伪 AP”的证据）**：
  - 关键技巧：Windows 连接状态下 `netsh wlan show networks` 只给缓存；用 `wlanapi.dll` 的 `WlanScan()` 强制扫描后再读 netsh（脚本 `C:\ProgramData\ChimeraC5\wlanscan.ps1`，PowerShell Add-Type + P/Invoke，返回 ret=0）。
  - 设备 `run wifi.beacon 6 40 20 0 --authorized`；PC 基线 43 个真实 AP → beacon 期间 46 个可见、新增 15 个，明确出现 `DIRECT-5n8b`、`CMCC-y9Q7`（模板生成）与 `bRLX-zpukrVRkh` 等随机串。
  - 设备侧 `EVT:beacon.stat:{"sent":2000,"failed":0}`（40s → 50/s）。
- 回归：mode 0/1 各 2s 均 100/0；Deauth 1s 正常；TEMP 33.1°C；deauth_rot=0。
- 产物：`chimera-c5.bin` 1,607,440 B sha256 `47566c093bf8e18a2f4483d629db931af5c776c6350fc00247932e04772e89a2`；`merged` 1,672,976 B sha256 `c2196ad21e10c84c61389392fab9395094810a9a5500d0e4004dfcdd14ac38d3`。**已刷 COM5，boot_scan=1，空闲。**
- 后续可选：把 beacon 的 RSN IE 补上（让伪 AP 在扫描列表里显示为 WPA2 加密，更像真实 AP）；beacon 支持 5G 信道（目前只校验 1-13）。

## v0.16.2-rsn：Beacon 伪装 WPA2（RSN IE）+ 对照实验（2027-01-01）

- commit `a713ab9`（CI run `53101807132` success，artifact `18387330193`）。
- `build_beacon()` 增加 `bool wpa2`：capability 置 Privacy(0x10)，并在 TIM 之后追加 22 字节 RSN IE（0x30/20：ver 1、group CCMP 00-0F-AC-04、pairwise 1+CCMP、AKM 1+PSK、caps 0）。`beacon_task` 启动时读 `sc.beacon_rsn` 决定。
- 新设置 `beacon_rsn`（`b_rsn`，默认 1）：settings / CLI / `/api/settings` / WebUI 全接线。
- **对照实验（PC 强制扫描读 Authentication）**：
  - `beacon_rsn=1`：基线 39 → beacon 期间 54，新增 25 个，全部 `WPA2-Personal`（`ChinaNet-TWda`/`TP-LINK_7E38`/`HiWiFi_07ax`…）；设备 1500 帧/30s。
  - `beacon_rsn=0`：基线 38，新增 17 个，其中 `CMCC-29E1`/`DIRECT-y19w`/`ZTE-D93A` 为 `Open`。
  - → RSN IE 生效且开关有效；测后已恢复 `beacon_rsn=1`。
- 产物：`chimera-c5.bin` 1,608,688 B sha256 `064655a7e063bf6daf8ea799bdd287b004a257f0e2a537d122a9ba146fd6aebf`；`merged` 1,674,224 B sha256 `f1c7df15d887bef26b50690fc716a1a1017b76fcc3db74076f36bb48a843326f`。**已刷 COM5，beacon_rsn=1，boot_scan=1，空闲。**
- 后续可选：Beacon 支持 5G 信道（`beacon_run` 目前只校验 1-13，`radio_core_channel_valid` 5G 已支持 32-177）；Beacon 加 HT/VHT Capabilities IE 让伪 AP 显示 Wi-Fi 4/5 速率能力。

## v0.16.3–v0.16.5：Beacon 5GHz + 错误上报修复 + 5G 端到端验证（2027-01-01）

- v0.16.3（`c7390d7`，run 53108485271）：`mod_beacon` 按信道推断 band（`<=14`→2.4G，`>=32`→5G），任务里 `radio_core_set_band()`；CLI/WebUI/API 校验改用 `radio_core_channel_valid`；`s_st.band` 新增。
- v0.16.4（`392ed34`，run 53109145093）：切换失败不再静默 done/sent=0，打印 `EVT:beacon.error` 并让 `EVT:task.state` 为 `error`。
- v0.16.5（`c7efef9`，run 53110382071）：修复错误事件里 `err` 恒为 ESP_OK（`set_channel` 返回值被丢），拆成 `err` + `err_band`。
  - 期间 `f260cb2` 的 CI **failure**：`mod_beacon.c:347: 'err' undeclared`（重构把共享 err 挪进 else 作用域），`c7efef9` 修复。
- **5G 信道实测**：ch36 / ch44 正常（100 帧/2s，failed=0）；**ch149 / ch157 失败**：`EVT:beacon.error:{"ch":149,"band":1,"err":"ESP_ERR_INVALID_ARG","err_band":"ESP_OK"}` → 本板/当前地区配置下 UNII-3 不可用（band 切换 OK，set_channel 拒绝）。
- **5G 端到端验证（预设 SSID 做标识）**：`run wifi.beacon 36 25 20 1`（预设模式）→ PC 基线 46 个 SSID（无预设名）→ beacon 期间 50 个、新增 17 个，含 `Test-AP` / `CCTV_CAM` / `IoT_Device` 全部 **WPA2-Personal**；设备 `sent=1250`（25s，50/s）。**这是 5G Beacon 被其他设备看到的直接证据。**
- 产物（v0.16.5）：`chimera-c5.bin` 1,609,040 B sha256 `484b26030ac370c845caefe0384ec9a6a42b8ebde2c4cf08b0d233f0e6933f19`；`merged` 1,674,576 B sha256 `13629ceef3853e8b30034338ad15b0e9527ca52c5e1dad62ececedadc5fc3f7b`。**已刷 COM5。**
- 后续可选：把 ch149/157 之类的“地区不可用信道”在 WebUI 里标注（或允许用户强制指定后由固件回退）；Beacon 加 HT/VHT Capabilities IE。

## v0.16.6-beaconfb：Beacon 不可用信道自动回退（2027-01-01）

- commit `17559dd`（CI run `53114923205` success，artifact `18391808385`）。
- `beacon_task`：`set_channel` 失败且 band OK 时，按同频段常用信道依次重试（2.4G: 1/6/11/3/9；5G: 36/40/44/48），成功则用该信道并打印 `EVT:beacon.fallback:{"want":N,"use":M}`；`channel` 变量同步更新，保证 DS Parameter 与实际发射信道一致；全部失败才走 `EVT:beacon.error` + state=error。
- 实机：ch149 → fallback 36（150 帧/3s）；ch157 → fallback 36；ch36 无 fallback；2.4G ch14 本板接受（100 帧/2s）。
- 回退后 PC 可见性：`run wifi.beacon 149 20 20 1` → PC 新增 17 个 SSID，含预设 `Get Free WiFi`/`Test-AP`/`IoT_Device`；设备 sent=1000/20s。
- 产物：`chimera-c5.bin` 1,609,184 B sha256 `d970b2ed450ea8327e99d19e40a5a8931f54653727a722ba5c4054851e125b74`；`merged` 1,674,720 B sha256 `e5fd5b19b90ba8be0020e15f1a06ce3a658fef9798a94f2764af323ac54345e9`。**已刷 COM5。**

## v0.16.7-beaconht：Beacon 增加 HT Capacilities/Operation（802.11n）（2027-01-01）

- commit `a1c3e4c` + `b801a2b`（CI run `53125120912` success，artifact `18395986652`）。
- `build_beacon()` 在 RSN 之后追加 IE 45（HT Capabilities，26B，HT cap info 0x096C / A-MPDU 0x1B / MCS0-7）与 IE 61（HT Operation，22B，primary channel 用实际发射信道）。`BEACON_MAX_FRAME` 160→220；`memset` 改为按缓冲清零。
- 实机：2.4G ch6 / 5G ch36 / 5G ch149(回退) 均 `sent=100`（2s）、failed=0；预设模式 20s `sent=1000`，PC 扫描新增 10–11 个 SSID 含 `Get Free WiFi`/`NETGEAR`/`Linksys`。
- 局限：netsh 不显示 802.11n，无抓包工具，HT IE 仅验证“帧能发、AP 可见”，未做比特级解析确认。
- 产物：`chimera-c5.bin` 1,609,360 B sha256 `39a1f3d891cf5dd1ee289dd84a0be6f8e96a4257f1d381159b176c8bca18c096`；`merged` 1,674,896 B sha256 `05efb331621f985c674c080011e79e401c92e7ac526c339805e65c88941c8a49`。**已刷 COM5。**
- 期间遇到 GitHub 间歇性不可达（多次 push 失败后重试成功），CI 与 artifact 下载也各重试过一次。
