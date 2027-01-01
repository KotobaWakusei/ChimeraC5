# ChimeraC5 路线图

> 每个里程碑都有可验收的产物；上一项未验收不进入下一项。

## M0 工程骨架（本次交付）

- [x] ESP-IDF 工程结构（`CMakeLists.txt`、`sdkconfig.defaults`、`partitions.csv`）
- [x] 命令总线：`help / tools / run / stop / status` + 主动工具授权闸门
- [x] Tool 注册表 + `chimera_tool_t` 接口
- [x] `wifi.scan` 工具桩、`radio_core` 桩
- [x] 板级 Profile 示例 `boards/xiao_esp32c5.json`
- [x] 在 ESP-IDF v5.5.4 下 `idf.py build` 通过（2026-12-29 云端验证，commit `2b91dd4`，app 0x142ef0 字节）

**验收**：串口输入 `tools` 能看到 `wifi.scan`，`run wifi.scan` 打印桩提示。

## M1 基础无线（单机）

- [x] `radio_core`：`esp_netif` + `esp_event` + `esp_wifi` 初始化（STA，RAM 存储），默认 2.4G-only
- [x] `radio_core`：`esp_wifi_set_band_mode()` 在 2.4G-only / 5G-only 间切换；`set_channel()` 校验并切信道
- [x] 射频占用锁（`chimera_radio` 全局 claim/release，所有扫描/攻击/监听共用）
- [ ] 信道调度器
- [x] `wifi.scan`：2.4G / 5G 两轮扫描（阻塞式），结果按 `EVT:wifi.scan.ap:...` 输出；支持 `stop` 取消
- [x] `ble.scan`：NimBLE 被动扫描（BLE 5，时长可在设置里调，结果缓存 + `EVT:ble.scan.dev` 事件）
- [x] 串口 CLI（`run wifi.scan` / `run ble.scan` 等命令）
- [x] 最小 WebUI（参考 Deauther Web Interface 布局：扫描 / 蓝牙 / 设置 / 关于；`esp_http_server` + SoftAP）
- [x] 全能 WebUI（v0.2.0，2026-12-29）：顶部 CPU/内存/运行时间状态栏（`sysmon`）、搜索/筛选/排序与停止扫描、13 项 NVS 详细设置、zh/en/ja 多语言默认中文、`/api/sysinfo` `/api/scan/stop` `/api/ble/stop` `/api/settings/reset` `/api/reboot`
- [x] 串口设置 CLI + 桌面设置页 + 全帧监听 PCAP 抓包下载（v0.5.0）：`get/set/reset/reboot` 命令，`/api/pcap`（64 帧环形缓冲，Wireshark 可开），桌面软件 1.1.0 设置标签
- [x] 板载 LED 状态灯（v0.6.0）：GPIO27，DevKitC-1 WS2812（RMT）/ XIAO 单色灯（Kconfig 切换），按射频占用者自动变换灯效，CLI `led auto|off|on|r g b`，桌面软件 1.2.0 快捷按钮
- [x] v0.7.0 扩展攻击包：`wifi.probeflood`、`wifi.authflood`；攻击页三类分组（Wi-Fi 主动 / Wi-Fi 监听检测 / BLE）；新增设置 deauth_burst / deauth_interval_ms / deauth_reason / beacon_interval_ms / ble_spam_ms / led_bright；AP 快速恢复路径与 WebUI 实时生效；-O2 + 1000Hz + AMPDU BA 16
- [x] v0.8.0 BLE 扩展攻击包：`ble.spam` mode 5（AirTag/FindMy 风格）/ mode 6（随机设备名广播）；新增 `ble.ibeacon`（iBeacon 泛洪）、`ble.eddystone`（Eddystone-URL 泛洪）、`ble.connectflood`（可连接广播风暴，连接即断开）、`ble.drop`（自动连接可连接设备后立即断开，循环）；WebUI 攻击卡片参数折叠为「高级选项」一键启动；桌面软件新增 4 张卡片 + 状态字段；`CONFIG_BT_NIMBLE_ROLE_PERIPHERAL=y`；桌面 1.4.0
- [x] 桌面串口控制软件（v0.4.0）：`tools/desktop/chimera_ctl.py` 单文件 Tkinter GUI（Win/Linux/macOS），串口 CLI `info` / `EVT:monitor.stat`，WebUI `/download` 下发，`build_windows.bat` / `build_linux.sh` / Actions 构建（C5 无 USB OTG，做不了 USB MSC 只读 U 盘）
- [x] 设置持久化（NVS：AP 名称/密码/加密/信道/最大连接数/隐藏、扫描主动被动/驻留/隐藏 SSID、BLE 时长、界面语言、刷新间隔）
- [ ] 简易终端 TUI（对应 M5SHARK 的终端风格）

**验收**：在窗边能同时列出 2.4G 与 5G 的 AP，含 band / channel / BSSID / SSID / RSSI。

## M2 抓包与测绘

- 流式存储组件：PCAP（DLT 127 + radiotap）、WiGLE CSV、GPX
- GPS 服务（NMEA，9600 波特）
- `wardrive`（Wi-Fi + BLE 双行 WiGLE CSV，无 GPS fix 时记 0,0）
- `foxhunt`（按 RSSI 蜂鸣，Warwalker 思路）
- 定长哈希去重表

**验收**：走一段路，产出的 WiGLE CSV 能导入 WiGLE 地图；内存占用全程基本不变。

## M3 主动测试与检测（仅授权网络）

- [x] `wifi.deauth` 去认证（广播 / 指定 client，1–3600s，reason 7，20ms 一组 4 帧）
- [x] `wifi.beacon` Beacon 泛洪（随机 SSID / 24 预设 SSID，间隔 10–1000ms）
- [x] `evilportal` 钓鱼门户（开放 AP `Free_WiFi` + DNS 劫持 :53 + 登录页 + captive 302 + 凭据捕获 8 条）
- [x] `wifi.eapol` 握手抓包（被动，M1–M4 标记 + 完整性推断）
- [x] `detect.deauth`（监听 Deauth/Disassoc 并按来源统计，16 条）
- [x] `wifi.monitor` 全帧计数（管理/控制/数据/Beacon/Probe/Deauth/Disassoc/EAPOL）
- [x] `ble.spam` BLE 广播刷屏（Apple / Android / Samsung / Windows / 随机轮换，NimBLE Broadcaster）
- [x] WebUI「攻击」标签：授权确认勾选 + 目标下拉 + 7 张紧凑卡片 + 实时状态/捕获列表/M1–M4 指示
- [x] 默认最大性能：`WIFI_PS_NONE` + 发射功率 84（20 dBm）+ CPU 240 MHz（`CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ_240=y`）
- [ ] NVS 白名单（SSID/BSSID）+ 审计日志
- 5 GHz 频道表按地区裁剪，DFS 默认跳过

**验收**：在自有实验室路由器上验证，抓包文件能进 Wireshark / hashcat。

## M4 多前端与双机

- [x] WebUI 最小版（AP 模式 + 嵌入式静态页 + 扫描/蓝牙/设置/关于 4 个标签 + API；见 `docs/USAGE.md`）
- [x] WebUI 完整版之攻击页：Deauther 式目标选择（Wi-Fi 扫描结果下拉）+ 7 张工具卡片 + 授权闸门（后端 `authorized=1` 校验，缺失 403）
- [ ] WebUI 全量命令总线桥接（任意 CLI 命令）
- BLE GATT 命令协议（CMD/RSP/STATUS/DATA，仿 Biscuit）与手机 App
- 双机 Link：UART / ESP-NOW，`manager` / `node` 角色与 `REQ/RSP/EVT` 帧
- Flipper App（可选）

**验收**：无屏 C5 dongle 用手机 App 完成扫描；两台 C5 一机 2.4G、一机 5G 同时 wardrive。

## M5 扩展与发布

- 外设：NRF24×3、CC1101、PN532（NFC）、IR、BadUSB（USB HID 需 S2/S3/P4，C5 只能用 BLE HID）
- 可选：`hid.ble` BLE HID 键盘模块（WebUI 配置文本 → NVS → 通过 BLE HID 发送，仅限授权设备）
- 脚本运行时（Lua 或 JS 二选一）与 SD 原生 App
- GitHub Actions 构建矩阵 + Web Flasher + `merged.bin`

**验收**：新增一块板子只需加一个 `boards/<id>.json` + 配置，CI 自动出固件。
- [x] v0.8.1 重连修复：前端请求超时+防并发、断线恢复自动刷新并提示「已重新连接」、`online` 事件重拉；设置页 LED 亮度独立分组
- [x] v0.9.0 对标 ESP32-DIV / nRFBox：新增 `wifi.spectrum`（2.4GHz 频谱柱状图）、`ble.jammer`（BLE 广播阻塞）、WebUI 扫描页频谱卡片、桌面 1.6.0；列出硬件外设类功能（Sub-GHz/IR/RFID/GPS/nRF24 Zigbee 等）无法在 C5 单板实现
- [x] v0.10.0 攻击实现优化（`0.10.0-attackopt`）：deauth/authflood/probeflood/beacon 绝对时间固定节拍；统计批量加锁；修复 stop/start 竞争与同 owner claim 误释放；Beacon 24 槽位伪 AP 池（每身份 16 帧）；BLE connectflood 等断连回调、BLE drop 等连接回调并用 active 标志（修复 conn_handle=0）；Evil Portal 设 AP 信道与失败恢复。详见 `docs/USAGE.md` 4.4.4
- [x] v0.11.0/v0.11.1 实机迭代（`0.11.1-c5tx`）：COM5 上板确认 C5 官方库拒绝 0xC0/0xB0 原始帧 → fail-fast + `EVT:*.stat` 统计事件；`tools/patch_c5_tx.py` 构建期 2 字节补丁放行 0xB0..0xF0；Deauth 2.4G 2s 400 帧 0 失败、5G 1s 200 帧 0 失败；Authflood 部分可用（63/337，NO_MEM 待优化）；修复 ble.drop 超时；桌面 1.6.1。详见 `docs/USAGE.md` 4.4.5 与 `docs/HANDOFF.md`
- [x] v0.11.2/v0.11.3：Authflood SA 池试验无效已回退；NO_MEM 指数退避实测 2s 62 成功/57 失败（原 63/337）
- [x] v0.12.0 按键与开机扫描（`0.12.0-buttons`）：实测 BOOT=GPIO28 低有效（RESET=CHIP_EN 不可编程）；按 BOOT 开/关不限时 Beacon（最强 2.4GHz AP 信道）；新增 `boot_scan` 设置（默认 1）开机自动顺序扫描 WiFi+BLE，可在 WebUI 设置「开机与按键」或 `set boot_scan 0` 关闭；CLI/API/WebUI/i18n 同步；已刷 COM5 实测。详见 `docs/USAGE.md` 4.4.6
- [x] v0.12.1/v0.12.2 Authflood：STA 接口试验无收益回退；发现 Authflood NO_MEM 会连累紧接的 Deauth（21/179 → 等 3s 恢复 200/0）；加 3s NO_MEM 冷却后 Authflood 2s 结束瞬间 Deauth 1s = 200/0；当前已刷 v0.12.2-c5auth。详见 `docs/USAGE.md` 4.4.7
- [x] v0.13.0/v0.13.1 芯片温度与热保护（`0.13.1-thermal`）：sysmon 每秒读 ESP32-C5 内置温度传感器（20~100°C 档；20~110 跨档被驱动拒 → 已修）；`/api/sysinfo` 增 `temp_ok/temp_c`，WebUI 顶栏温度 pill；deauth/authflood/beacon/probeflood 轮次调用热保护：≥80°C 间隔×4 降速、≥90°C 中止（cancelled + EVT:thermal）；实机传感器 ready、32.1°C、10s Deauth 2000 帧 0 失败；80/90°C 路径未实测。参考 tamvt-dev/esp32-c5-wifi-toolkit 热降频。详见 `docs/USAGE.md` 4.4.8
- [x] v0.13.2-thermal：热保护扩展到 BLE 广播（spam/ibeacon/eddystone/connectflood/jammer），实机 v0.13.2 已刷、传感器 ready、BLE/Deauth 正常（80/90°C 路径未实测）；修复 `thermal_stop` 未初始化导致的 CI 失败。见 `docs/HANDOFF.md`
- [x] v0.13.3-thermal：串口 `temp` 命令（`TEMP:{ok,temp_c,state}`）+ 攻击页热保护说明；40s 连续 Deauth 压测 8000 帧 0 失败（200 帧/秒），温度 32.1→33.1°C 全程 ok；已刷 COM5
- [x] v0.13.4-thermal：`ble.drop` 接入热保护（所有主动工具覆盖完毕）；实机 v0.13.4 已刷、drop/spam/jammer/deauth 回归正常
- [x] v0.14.0-authopt：Authflood burst/interval 实机 sweep（2s 成功上限 ~70 与 burst 无关；burst=4 失败 55 → burst=1 失败 15）；Authflood 固定每轮 1 帧（deauth_burst 只影响 Deauth）；实机 v0.14.0 已刷、Authflood 67/15（5.04s，含冷却）、前后 Deauth 200/0。详见 `docs/USAGE.md` 4.4.9
- [x] v0.14.1-authopt：Authflood 冷却可观测化（status `cooling`、`EVT:authflood.cooling`、WebUI 冷却提示）；实机时间线验证 3.0s 冷却，随后 Deauth 200/0；已刷 COM5
- [x] v0.15.0-thermalcfg：热阈值可配置（`thr_c` 20–100 默认 80、`stp_c` 21–110 默认 90；NVS/CLI/API/WebUI）；实机低阈值验证 THROTTLE（31/110 → deauth 2s 仅 100 帧、约 50 帧/秒）与 STOP（20/21 → deauth 0 帧 cancelled + `EVT:deauth.thermal`）；已恢复默认 80/90 并刷 COM5
- [x] v0.15.0 热保护全覆盖验证：authflood、ble.spam、ble.jammer、ble.ibeacon、ble.eddystone、ble.connectflood、ble.drop 的 THROTTLE/STOP 均已实机验证（降速约 1/4；STOP 0 帧 + cancelled + `EVT:<tool>.thermal`）；阈值已恢复默认 80/90
- [x] v0.15.1-webui：修复 stp_c 粘性 customValidity 阻塞设置表单提交；settings POST body 512→1024；补全 en/ja 热保护说明；静态审计（id/i18n/API 端点/表单字段一致性）全过；CI 成功但板子 COM5 消失未刷
- [x] v0.15.2-webui：修复 WebUI/CLI 信道参数 uint8 截断（292→36）；温度 pill 颜色改为跟随可配置阈值；CI 成功（run 53001309931）；COM5 仍未恢复，v0.15.1/v0.15.2 待刷
- [x] WebUI headless Edge + 本地 mock API 真实浏览器校验（2027-01-01，不连设备热点）：初始字段/温度色（85°C→rgb(255,179,71)）、stp_c 校验消息→改正清空→POST 成功、authflood 冷却显示均通过；JS 异常 0
- [x] v0.15.2 刷入验证：COM5 恢复后刷入并确认信道截断修复（292 → invalid channel）、温度/设置正常、Deauth 200/0
- [x] v0.16.0-deauthrot：新增可选 `deauth_rot`（每帧轮换 reason 1/3/6/7/8，默认关）；NVS/CLI/API/WebUI 全接线；实机验证帧速不变（2s 400/0）、非法值拒绝；已刷 COM5。详见 `docs/USAGE.md` 4.4.12
- [x] v0.16.1-vendorssid：Beacon 随机模式改为厂商风格 SSID（24 模板 + 80% 概率）；端到端验证 PC 强制扫描可见伪 AP（`DIRECT-5n8b`、`CMCC-y9Q7`，基线 43 → 46 个 SSID）；已刷 COM5
- [x] v0.16.2-rsn：Beacon 伪 AP 默认伪装 WPA2（RSN IE + Privacy 位），`beacon_rsn` 可切开放；PC 对照实验确认 `WPA2-Personal` / `Open` 随开关变化；已刷 COM5
- [x] v0.16.3/16.4/16.5-beacon5g：Beacon 支持 5GHz（ch36/44 可用，ch149/157 报 ESP_ERR_INVALID_ARG）；切换失败改为 `EVT:beacon.error` + state=error；修复 err 恒 ESP_OK；5G 预设 SSID 端到端验证（PC 扫到 Test-AP/CCTV_CAM/IoT_Device 均 WPA2）；已刷 COM5
- [x] v0.16.6-beaconfb：Beacon 目标信道被拒时自动回退（2.4G 1/6/11/3/9、5G 36/40/44/48）并打印 `EVT:beacon.fallback`；ch149/157 实机回退到 36 正常工作，PC 侧可见预设伪 AP；已刷 COM5
- [x] v0.16.7-beaconht：Beacon 追加 HT Capabilities/Operation IE（802.11n），缓冲 220、memset 对齐；2.4G/5G/回退信道均正常，PC 可见预设伪 AP；已刷 COM5
