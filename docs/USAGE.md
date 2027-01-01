# ChimeraC5 使用说明（全能 WebUI + 攻击/监听工具 + 桌面串口控制软件 + PCAP/设置命令 + 板载 LED + 扩展攻击包 + BLE 攻击包 + 攻击实现优化 + C5 TX 补丁 + BOOT 按键/开机扫描 + 芯片温度/热保护 + Authflood 节流 + 可配置热阈值 + WebUI 校验修复 + Deauth reason 轮换，v0.16.0）

> 适用版本：`0.16.0-deauthrot`（commit 见仓库 main 分支）
> 硬件：ESP32-C5 开发板（XIAO ESP32-C5 / ESP32-C5-DevKitC-1 等，8MB Flash），一根 USB-C 数据线
> 合规提醒：仅限你自己的网络/设备，或已获得**书面授权**的测试目标。

---

## 1. 编译与烧录

环境要求：ESP-IDF **v5.5.4**（ESP32-C5 支持）。

```bash
# 1) 克隆 ESP-IDF（已安装可跳过）
mkdir -p ~/esp && cd ~/esp
git clone -b v5.5.4 --recursive https://github.com/espressif/esp-idf.git
cd esp-idf && ./install.sh esp32c5
. ./export.sh

# 2) 构建
cd /path/to/chimera-c5
idf.py set-target esp32c5
idf.py build

# 3) 烧录并打开监视器（Linux 一般是 /dev/ttyACM0，Windows 是 COMx，macOS 是 /dev/cu.usbmodem*）
idf.py -p /dev/ttyACM0 flash monitor
```

- 控制台已配置为 **USB Serial/JTAG**（`CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y`），插上板子的 Type-C 口即可看到日志并输入命令，不需要额外的 USB 转串口。
- 分区表（`partitions.csv`）：`nvs 16KB`（设置持久化）、`ota_0/ota_1` 各 3MB、`storage 1.9MB`（SPIFFS，留给 M2 流式存储）。
- CPU 占用率依赖 FreeRTOS 运行时间统计（`sdkconfig.defaults` 中的 `CONFIG_FREERTOS_USE_TRACE_FACILITY=y` + `CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS=y`），已默认开启。

---

## 2. 开机后会发生什么

串口（115200 8N1，USB Serial/JTAG）会依次打印：

```
ChimeraC5 command bus ready. Type 'help'.
WebUI: 连接 Wi-Fi "ChimeraC5-XXXX"（加密 wpa2_wpa3，密码 chimera1234）后访问 http://192.168.4.1/

ChimeraC5 v0.3.0-arsenal (ESP32-C5)
Legal: 仅限你拥有或已获书面授权的网络/设备；输入 help 查看命令。
```

- `ChimeraC5-XXXX`：`XXXX` 是 STA MAC 的后两字节；如果之前在 WebUI 设置过 AP 名称就用你设置的。
- 默认 AP 密码 `chimera1234`、**WPA2/WPA3 过渡模式（SAE，PMF 可选）**、信道 6、最大 2 个客户端；可在设置页切换为仅 WPA3-Personal（强制 PMF）、仅 WPA2 或开放网络，并可隐藏 SSID。

---

## 3. 全能 WebUI（布局参考 Deauther Web Interface）

1. 手机/电脑连接 Wi-Fi：`ChimeraC5-XXXX`，密码 `chimera1234`（如果改过设置，以设置为准）。
2. 浏览器打开 **http://192.168.4.1/**（多数手机会自动弹出登录页）。
3. **每个页面顶端**固定显示状态栏：`CPU 占用率`（带进度条）、`内存占用率`（带进度条）、`运行时间`，每 2 秒刷新一次（`/api/sysinfo`）。
4. 五个标签：**扫描 / 蓝牙 / 攻击 / 设置 / 关于**。

### 3.1 顶部状态栏（CPU / 内存）

- **CPU**：由 FreeRTOS idle 任务运行时间统计推导：`cpu% = 100 - Δidle / Δt`，每秒采样一次（1 秒平均值），Wi-Fi 扫描 / BLE 扫描时会明显上升。
- **内存**：内部 RAM 已用比例 `(total - free) / total`，进度条 50% 以上变黄、80% 以上变红。
- **运行时间**：开机以来的秒数折算为 `1h 2m / 3m 4s / 12s`。
- 顶部栏在页面切换时始终可见（sticky header），不会因为切标签而消失。

### 3.2 扫描（Wi-Fi 2.4G + 5G）

- 点 **「扫描 Wi-Fi（2.4G + 5G）」**：设备依次扫描 2.4G、5G，表格实时刷新；扫描中可点 **「停止」** 提前结束。
- 卡片统计：`2.4 GHz / 5 GHz / 合计 / 最强信号`。
- 表格列：`SSID / BSSID / 信道 / 频段 / 信号(dBm) / 加密`（WPA3 系 / OWE 带高亮徽标）。
- 过滤与排序：搜索框（SSID / BSSID / 加密方式，输入即筛）、频段筛选（全部 / 2.4G / 5G）、排序（信号最强优先 / 按信道 / 按 SSID）。
- 扫描参数（主动/被动、驻留时间、是否报告隐藏 SSID）来自「设置」页，每次扫描开始时读取。
- **注意**：C5 只有一根射频，扫描切到 5 GHz 那几秒 AP 热点会断开，页面会自动显示“热点切换中，正在重连…”，扫完自动回到 2.4 GHz 恢复。

对应接口：

| 方法 | 路径 | 说明 |
|---|---|---|
| GET | `/api/results` | 最近一次扫描结果 JSON：`{running,done,count,aps:[{band,ch,bssid,ssid,rssi,auth,wpa3,owe}]}` |
| POST | `/api/scan` | 触发一次双频扫描（正在扫描时返回 409） |
| POST | `/api/scan/stop` | 停止当前 Wi-Fi 扫描 |

### 3.3 蓝牙（BLE 被动扫描）

- 点 **「扫描 BLE 设备」**：用 NimBLE 做被动扫描（只听广播，不发 SCAN_REQ、不连接），默认 8 秒；可点「停止」。
- 表格字段：`名称 / MAC / 地址类型（公共/随机）/ 信号`，带搜索框，按信号强弱排序。
- 时长在「设置」里的 `BLE 扫描时长` 调整（2–60 秒）。
- BLE 与 Wi-Fi 共用射频，**不要同时跑** `wifi.scan` 和 `ble.scan`。

对应接口：

| 方法 | 路径 | 说明 |
|---|---|---|
| GET | `/api/ble/results` | `{running,done,count,devs:[{addr,type,rssi,name}]}` |
| POST | `/api/ble/scan` | 触发一次 BLE 扫描 |
| POST | `/api/ble/stop` | 停止当前 BLE 扫描 |

### 3.4 攻击 / 测试（仅授权网络，v0.3.0 新增）

> ⚠️ **只能用于你拥有或已获书面授权的网络与设备**。页面顶部有授权确认勾选框，未勾选时 Deauth / Beacon / Evil Portal / BLE 刷屏 的启动请求会被前端拦截，后端也会返回 `403`。

**目标下拉框**：自动列出最近一次 Wi-Fi 扫描的结果（按信号强弱排序，显示 `SSID · BSSID · ch · 频段 · RSSI`），Deauth 与 EAPOL 抓包直接用它取值（BSSID + 信道 + 频段），无需手输 MAC。

| 卡片 | 作用 | 参数 | 说明 |
|---|---|---|---|
| **Deauth 去认证** | 向目标 AP 发 Deauth 帧（强制客户端掉线） | 目标（下拉）、Client MAC（留空 = 广播）、秒数（0 = 持续） | 按设置 `deauth_burst` / `deauth_interval_ms`（默认每 20ms 一组 4 帧）/ `deauth_reason`（默认 7）固定节拍发送（v0.10.0 起为绝对时间排程，无累积漂移），状态显示已发送/失败帧数；结束自动恢复默认 AP |
| **Beacon 泛洪** | 在指定信道大量广播伪造 Beacon | 信道（1–13）、模式（随机 SSID / 24 个预设 SSID 列表）、间隔（10–1000ms）、秒数 | 帧长 24+12+SSID IE+rates+DS+TIM；v0.10.0 起用 24 槽位伪 AP 池，每个 BSSID/SSID 连发 16 帧后再换身份（预设模式固定 24 个预设各自的 BSSID），扫描端可反复观测到同一伪 AP |
| **Evil Portal 钓鱼门户** | 开一个开放热点 `Free_WiFi`，DNS 把任意域名劫持到本机并弹出登录页 | 无（启动 / 停止） | 捕获的账号密码实时显示在卡片下方；`/portal` 为登录页；`/portal/login` 接收 `user`/`pass`；`/generate_204` `/hotspot-detect.html` `/connecttest.txt` 等 captive 探测路径会 302 到 `/portal`；最多保存 8 条捕获记录；停止时恢复原 AP 配置 |
| **EAPOL 握手抓包** | 被动监听目标 BSSID 的 WPA/WPA2 四次握手（只收不发） | 目标（下拉）、秒数（1–3600，默认 60） | 卡片右侧 M1–M4 指示灯，收到 M1+M2 时推断“握手完整”（可配合 Deauth 让客户端重连触发握手） |
| **Deauth 检测** | 被动监听信道上的 Deauth/Disassoc 帧，按发送源 MAC 统计 | 信道（0 = 当前 AP 信道） | 列表：`来源 MAC / 信道 / RSSI / 次数 / 类型(reason)`，最多 16 条 |
| **全帧监听** | 统计信道上的管理/控制/数据帧；同时环形缓冲最近 64 帧（每帧最多 240 字节） | 信道（0 = 当前 AP 信道） | 显示 `总帧 / 管理 / 控制 / 数据 / Beacon / Probe / Deauth / Disassoc / EAPOL`；卡片底部「下载 PCAP（Wireshark）」链接 → `GET /api/pcap`（链路类型 105 IEEE 802.11，停止监听后仍可下载，下次启动监听时清空） |
| **BLE 广播刷屏** | 轮换 Apple 邻近配对 / Android Fast Pair / Samsung Easy Setup / Windows Swift Pair / 随机厂商广播 | 模式（0 混合 / 1 Apple / 2 Android / 3 Samsung / 4 Windows / 5 AirTag·FindMy / 6 随机设备名）、秒数 | 约每 100ms 换一条广播（间隔取设置 `ble_spam_ms`），显示已发送/错误数；需 NimBLE Broadcaster 角色（已默认开启） |
| **iBeacon 泛洪**（v0.8.0） | 广播随机 UUID/major/minor 的 iBeacon 信标 | 秒数 | company 0x004C，type 0x02，每次随机 UUID + major + minor；占锁 `ble.ibeacon` |
| **Eddystone-URL 泛洪**（v0.8.0） | 广播随机短链接的 Eddystone-URL 信标 | 秒数 | UUID 0xFEAA，随机 scheme（http/https）+ 随机域名；占锁 `ble.eddystone` |
| **BLE 连接风暴**（v0.8.0） | 可连接广播（模拟 AirPods / 手环 / 键盘等常见设备名），被连接后立即断开 | 秒数 | 状态额外显示 🔗 被连接次数 `events`；需 NimBLE Peripheral 角色（已默认开启）；占锁 `ble.connectflood` |

**注意事项**

- **单射频互斥**：同一时间只能运行一个占用射频的任务（`wifi.scan` / `ble.scan` / 攻击 / 监听），统一由 `chimera_radio` 锁协调，其余请求返回 `409`（页面提示 busy）。WebUI 状态栏的“目标”下拉只是缓存，不会占射频。
- **掉线预期**：Deauth / EAPOL 目标在 5 GHz 或非 AP 信道时会切走射频、当前 WebUI 热点断开几秒；Evil Portal 会直接把自己的热点换成 `Free_WiFi`（同样断开），停止后恢复。
- **被动三项共用一套 promiscuous 回调**，同一时刻只能开一个；检测/监听为固定信道（不跳频，避免频繁切换弄断热点）。
- **未实机验证**：`esp_wifi_80211_tx` 发送 Deauth / Beacon 在 ESP32-C5 上尚未上板实测（ESP-IDF 文档只保证 Beacon/Probe/ Action/非 QoS Data；Deauth 在 ESP32 系列通常可行但 C5 需实测），页面会如实显示失败计数与 `last_err`。
- **默认最大性能**：固件初始化时自动 `WIFI_PS_NONE`（关闭省电）+ 发射功率上限 84（20 dBm），CPU 默认 240 MHz（`CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ_240=y`）。

**攻击 API**

| 方法 | 路径 | 说明 |
|---|---|---|
| GET | `/api/attack/status` | 聚合状态 JSON：`radio`（当前占用者）、`deauth`、`beacon`、`portal`（含 `creds[]`）、`eapol`（`m1..m4,complete`）、`detect`（`list[]`）、`monitor`（计数 + `pcap` 已缓冲帧数）、`blespam` |
| GET | `/api/pcap` | 下载全帧监听缓冲的 pcap 文件（`chimera-c5.pcap`；64 帧环形，≤240 字节/帧，约 16KB 堆内存，仅 wifi.monitor 启动时分配） |
| POST | `/api/attack/start` | 表单 `tool=deauth|beacon|portal|eapol|detect|monitor|blespam`；主动工具必须带 `authorized=1`，否则 403；参数见下表 |
| POST | `/api/attack/stop` | 表单 `tool=...`（也支持 `scan` / `blescan`） |
| GET | `/portal` | Evil Portal 登录页（未运行时 404） |
| POST | `/portal/login` | 表单 `user`、`pass` → 记录并返回成功页 |
| GET | `/generate_204` 等 8 个 captive 探测路径 | 运行时 302 到 `http://192.168.4.1/portal` |

```bash
# 启动 Deauth（目标 BSSID + 信道 + 频段，2.4G=0 / 5G=1，需授权）
curl -X POST http://192.168.4.1/api/attack/start \
  -d 'tool=deauth&authorized=1&bssid=aa:bb:cc:dd:ee:ff&ch=6&band=0&secs=30'
# 指定单个客户端 + 空 = 广播
curl -X POST http://192.168.4.1/api/attack/start \
  -d 'tool=deauth&authorized=1&bssid=aa:bb:cc:dd:ee:ff&ch=6&band=0&client=11:22:33:44:55:66&secs=60'
curl -X POST http://192.168.4.1/api/attack/start -d 'tool=beacon&authorized=1&ch=6&mode=0&interval=50&secs=30'
curl -X POST http://192.168.4.1/api/attack/start -d 'tool=portal&authorized=1'
curl -X POST http://192.168.4.1/api/attack/start -d 'tool=eapol&bssid=aa:bb:cc:dd:ee:ff&ch=6&band=0&secs=60'
curl -X POST http://192.168.4.1/api/attack/start -d 'tool=detect&ch=0'
curl -X POST http://192.168.4.1/api/attack/start -d 'tool=monitor&ch=0'
curl -X POST http://192.168.4.1/api/attack/start -d 'tool=blespam&authorized=1&mode=0&secs=30'
curl -X POST http://192.168.4.1/api/attack/stop  -d 'tool=deauth'
curl http://192.168.4.1/api/attack/status
```

### 3.5 设置（NVS 持久化，仿 Deauther 的 Settings 页，全部详细设置项）

**热点（SoftAP）**

| 字段 | 说明 | 校验 |
|---|---|---|
| AP 名称 | WebUI 热点 SSID，留空 = 自动 `ChimeraC5-XXXX` | ≤31 个 ASCII 可见字符（不含引号/反斜杠） |
| AP 密码 | WPA2 / WPA2+WPA3 / WPA3-PSK 密码 | 8–63 个 ASCII 可见字符 |
| AP 加密方式 | `wpa2_wpa3`（过渡，默认）/ `wpa3`（SAE，强制 PMF）/ `wpa2` / `open` | 四种预设值 |
| AP 信道 | 2.4G 信道 | 1–13 |
| AP 最大连接数 | SoftAP 同时接入客户端上限 | 1–4（默认 2） |
| 隐藏 AP | 不广播 SSID | 开关 |

**Wi-Fi 扫描**

| 字段 | 说明 | 校验 |
|---|---|---|
| 主动扫描 | 开 = 发送 Probe Request（默认）；关 = 被动只听 | 开关 |
| 报告中包含隐藏 SSID | 扫描结果是否列出隐藏 SSID 的网络 | 开关 |
| 每信道最短驻留 | 主动扫描 `scan_time.active.min`；被动扫描不用 | 20–500 ms（默认 40） |
| 每信道最长驻留 | 主动扫描 `active.max`；被动扫描时作为 `passive` 驻留 | 40–1000 ms（默认 120），须 ≥ 最短驻留 |

**BLE 扫描**

| 字段 | 说明 | 校验 |
|---|---|---|
| BLE 扫描时长 | 每次 `ble.scan` 的时长 | 2–60 秒（默认 8） |

**界面与语言**

| 字段 | 说明 | 校验 |
|---|---|---|
| 界面语言 | `zh`（默认中文）/ `en` / `ja` | 三选一，**保存后立即生效**，也可在设置页切换时即时预览 |
| 状态刷新间隔 | 页面轮询 `/api/results`、`/api/ble/results` 的间隔 | 500–5000 ms（默认 1000），**保存后立即生效** |

- 点 **「保存设置」** → 写入 NVS（掉电不丢）；AP 与扫描相关设置**重启后生效**，语言与刷新间隔立即生效。
- **「恢复默认并保存」** → 直接写回默认值并刷新页面表单。
- **「重启设备」** → 先回响应再调用 `esp_restart()`，页面提示“设备正在重启…”。
- 接口：`GET /api/settings` 读取、`POST /api/settings`（`application/x-www-form-urlencoded`）保存、`POST /api/settings/reset` 恢复默认，例如：

```bash
curl http://192.168.4.1/api/settings
curl -X POST http://192.168.4.1/api/settings \
  -d 'ap_ssid=MyC5&ap_pass=mypassword123&ap_auth=wpa3&ap_channel=11&ap_max_conn=3&ap_hidden=0&scan_active=1&scan_show_hidden=1&scan_min_ms=40&scan_max_ms=120&ble_scan_sec=10&ui_lang=zh&ui_refresh_ms=1000'
curl -X POST http://192.168.4.1/api/settings/reset
curl -X POST http://192.168.4.1/api/reboot
```

### 3.6 关于

- 显示版本、芯片型号与版本/核心数、ESP-IDF 版本、STA/AP MAC、当前热点 SSID 与加密方式、空闲堆 / 历史最低空闲堆 / 最大连续块、任务数、运行时间，以及已注册工具列表（`/api/info`）。
- API 列表和合规提示。

### 3.7 其他设备/工具直接调 API 示例

```bash
curl http://192.168.4.1/api/sysinfo           # CPU / 内存 / 运行时间
curl -X POST http://192.168.4.1/api/scan      # 开始 Wi-Fi 双频扫描
curl http://192.168.4.1/api/results           # 取结果
curl -X POST http://192.168.4.1/api/scan/stop # 停止扫描
curl -X POST http://192.168.4.1/api/ble/scan  # 开始 BLE 扫描
curl http://192.168.4.1/api/ble/results       # 取 BLE 结果
curl -X POST http://192.168.4.1/api/ble/stop  # 停止 BLE 扫描
curl http://192.168.4.1/api/info              # 设备信息 + 工具列表
curl http://192.168.4.1/api/attack/status     # 攻击/监听聚合状态（见 3.4）
curl -o chimera-c5.pcap http://192.168.4.1/api/pcap  # 下载全帧监听抓到的 pcap（Wireshark 打开）
```

### 3.8 性能与实现要点

- 后端：结果 JSON 用聚合缓冲（768B 一次 flush）替代逐行 chunk，减少 HTTP 分块发送次数；CSS/JS 设置 `Cache-Control: public, max-age=3600`，HTML 引用带 `?v=0.5.0` 版本号做缓存失效；`/favicon.ico` 直接 204。
- 前端：仅在当前标签页 + 页面可见（`visibilitychange`）时轮询；JSON 与上次完全一致时不重建 DOM；表格行只拼一次 `innerHTML`；所有动态文本经 `esc()` 转义。
- 固件：`sysmon` 采样任务优先级 1、栈 3072B，每秒一次快照，HTTP 处理函数只读缓存，不阻塞 Web 服务。

---

## 4. 串口 CLI

串口监视器里直接输入命令（回车执行）：

```
help                       显示帮助
tools                      列出已注册工具（9 个）
info                       设备信息单行 JSON（供上位机探测）
get [key]                  读取设置（key=value 多行，末行 get: ok；key 省略读全部）
set <key> <value>          修改一项设置并保存到 NVS（热点项重启生效；ap_ssid 用 - 表示清空）
reset                      恢复默认设置并保存（重启生效）
reboot                     重启设备
run wifi.scan              启动双频 Wi-Fi 扫描（非阻塞，结果边扫边打印；参数取设置）
status wifi.scan           查看状态：idle / running / stopping
stop wifi.scan             停止扫描
run ble.scan               启动 BLE 被动扫描（时长取设置里的 ble_scan_sec）
status ble.scan
stop ble.scan

# —— 主动测试（必须带 --authorized，仅限授权网络）——
run wifi.deauth <bssid> <ch> <2.4g|5g> [secs] [client=<mac>] --authorized
run wifi.beacon [ch] [secs] [interval_ms] [mode 0|1] --authorized
run evilportal --authorized          # 开放热点 Free_WiFi + 钓鱼页，stop evilportal 停止
run ble.spam [mode 0-6] [secs] --authorized
run ble.ibeacon [secs] --authorized
run ble.eddystone [secs] --authorized
run ble.connectflood [secs] --authorized
run ble.drop [secs] --authorized
# —— 被动监听 / 检测（不开销射频发射，不需要 --authorized）——
run wifi.eapol <bssid> <ch> <2.4g|5g> [secs]
run detect.deauth [ch]
run wifi.monitor [ch]
status <tool> / stop <tool>       # 适用于以上所有工具
```

- 主动测试类工具（`wifi.deauth` / `wifi.beacon` / `evilportal` / `ble.spam` / `ble.ibeacon` / `ble.eddystone` / `ble.connectflood` / `wifi.probeflood` / `wifi.authflood`）必须加 `--authorized` 才会执行，否则打印拒绝提示；`wifi.scan` / `ble.scan` / `wifi.eapol` / `detect.deauth` / `wifi.monitor` 为被动接收，不需要。所有占用射频的任务共用 `chimera_radio` 锁，冲突时返回 `busy`。
- 输出事件（JSON 行）：

```
EVT:wifi.scan.band:{"band":"2.4g","count":12}
EVT:wifi.scan.ap:{"band":"2.4g","ch":6,"bssid":"aa:bb:cc:dd:ee:ff","ssid":"lab-ap","rssi":-58,"auth":"wpa2","wpa3":false,"owe":false}
EVT:wifi.scan.band:{"band":"5g","count":7}
EVT:wifi.scan.ap:{"band":"5g","ch":36,"bssid":"11:22:33:44:55:66","ssid":"lab-ap-5g","rssi":-63,"auth":"wpa3","wpa3":true,"owe":false}
EVT:task.state:{"tool":"wifi.scan","state":"done"}

EVT:ble.scan.dev:{"addr":"aa:bb:cc:dd:ee:ff","rssi":-52,"name":"MyBand"}
EVT:task.state:{"tool":"ble.scan","state":"done"}
```

- 扫描出错时输出 `EVT:wifi.scan.error:{"band":"...","err":"..."}`。
- 命令行在 `stdin` 上按行读取，一行最多 192 字节、最多 8 个 token；输入会回显，支持退格（Backspace/DEL）和 CRLF。USB Serial/JTAG 的 VFS 默认非阻塞读，固件用轮询方式读取（v0.9.0 实机修复：之前 `fgets()` 在开机瞬间返回 NULL 导致 CLI 直接退出）。
- **板载 LED（v0.6.0 新增，GPIO27）**：`led` 命令查看状态（`led: mode=auto rgb=0,0,0 owner=... type=ws2812 gpio=27`）；`led auto` 自动状态灯（默认，上电即启用）、`led off` 熄灭、`led on` 白色常亮、`led <r> <g> <b>` 固定颜色（0–255）。手动模式重启后恢复 `auto`。
  - 自动灯效（按当前射频占用者 `chimera_radio_owner()`）：空闲 = 蓝色呼吸（3s 周期）/ 单色灯每 2s 短心跳；`wifi.scan` = 蓝色 2Hz 闪；`ble.scan` = 绿色 2Hz 闪；`monitor`（全帧监听 / eapol / detect.deauth）= 青色呼吸 / 1Hz；主动测试（`wifi.deauth` / `wifi.beacon` / `evilportal` / `ble.spam`）= 红色 4Hz 急闪 / 5Hz。
  - 开发板适配：默认按 **ESP32-C5-DevKitC-1** 的 WS2812 RGB 灯（RMT 驱动）；若用 **Seeed XIAO ESP32-C5**（GPIO27 单色黄灯，**低电平点亮**），把 `sdkconfig.defaults` 里的 `CONFIG_CHIMERA_LED_WS2812=y` 换成 `CONFIG_CHIMERA_LED_GPIO_SINGLE=y` 重新编译即可（或 `idf.py menuconfig → ChimeraC5 LED`）。亮度用 `CONFIG_CHIMERA_LED_BRIGHTNESS`（默认 35，0–100）。
- `set` 合法键（与 WebUI `/api/settings` JSON 字段同名）：`ap_ssid`（≤31 ASCII，`-`=清空自动 SSID）、`ap_pass`（8–63 ASCII）、`ap_auth`（open|wpa2|wpa2_wpa3|wpa3）、`ap_channel`（1–13）、`ap_max_conn`（1–4）、`ap_hidden`（0/1）、`scan_active`（0/1）、`scan_show_hidden`（0/1）、`scan_min_ms`（20–500）、`scan_max_ms`（40–1000 且 ≥ min）、`ble_scan_sec`（2–60）、`ui_lang`（zh|en|ja）、`ui_refresh_ms`（500–5000）。非法值回 `refused: ...`。

### 4.4 v0.7.0 新增：分类与扩展攻击工具

- `tools` 输出按类别分组：`[Wi-Fi]` / `[BLE]` / `[DETECT]` ...，主动工具行尾标注 `ACTIVE`。
- `wifi.probeflood`（主动，需 `--authorized`）：Probe Request 泛洪，每帧随机源 MAC + 随机/预设 SSID。
  `run wifi.probeflood [ch 1-13] [secs] [interval_ms 1-1000] [mode 0|1] --authorized`（默认 6 30 10 0）；WebUI 攻击页同卡片。
- `wifi.authflood`（主动，需 `--authorized`）：向目标 AP 连发 Open System Authentication 帧（随机客户端 MAC）。
  `run wifi.authflood <bssid> <ch> <2.4g|5g> [secs] --authorized`；**v0.14.0 起每轮固定 1 帧**（实机 sweep 见 4.4.9；不再沿用 `deauth_burst`），间隔沿用 `deauth_interval_ms`。
- 新增 NVS 设置（WebUI 设置页 / `get` / `set` 同步更新，共 19 项）：
  | 键 | 范围 | 默认 | 作用 |
  |---|---|---|---|
| `deauth_burst` | 1–32 | 4 | Deauth 每轮帧数（Authflood v0.14.0 起固定 1 帧/轮，不受此项影响） |
  | `deauth_interval_ms` | 10–2000 | 20 | 每轮间隔 ms |
  | `deauth_reason` | 1–127 | 7 | Deauth reason code |
  | `beacon_interval_ms` | 10–1000 | 50 | CLI `run wifi.beacon <ch>` 未给间隔时的默认值 |
  | `ble_spam_ms` | 10–1000 | 100 | BLE 刷屏广播轮换间隔 |
  | `led_bright` | 0–100 | 35 | 板载 LED 亮度，保存后**立即生效** |
- **热点切换优化（v0.7.0）**：
  - `wifi.scan` 结束后改为调用 `radio_core_restore_default_ap()`，扫描不再把 SoftAP 留在信道 1，而是恢复到设置里的 `ap_channel`。
  - `radio_core_restore_default_ap()` 增加快速路径：AP 配置未被改动时只切 band/信道（不重设 AP 配置，客户端重连更快）；被 Evil Portal 改过配置时仍走完整重配。
  - WebUI 保存热点设置（SSID/密码/加密/信道/连接数/隐藏）时，若当前没有射频任务占用，**立即生效**（`/api/settings` 返回 `ap_applied:true`），无需重启；有任务占用时保存并在之后/重启生效。
- 性能默认项（`sdkconfig.defaults`）：`CONFIG_COMPILER_OPTIMIZATION_PERF=y`（-O2）、`CONFIG_FREERTOS_HZ=1000`、`CONFIG_ESP_WIFI_TX_BA_WIN=16`、`CONFIG_ESP_WIFI_RX_BA_WIN=16`、`CONFIG_ESP_WIFI_STATIC_RX_BUFFER_NUM=12`（RX BA 窗口 16 ≤ min(2×12, 动态 RX 32)，符合 ESP-IDF Wi-Fi 文档约束）。

### 4.4.1 v0.8.0 新增：BLE 扩展攻击包（仅授权环境）

> 仅限自有设备 / 明确授权的测试环境；BLE 广播弹窗类攻击在 iOS ≥ 17.2、较新 Android 上已被系统限速或修补，效果因设备型号和系统版本而异。

- `ble.spam` 新增模式：**5 = AirTag / FindMy 风格**（company 0x004C，type 0x12，随机 28 字节负载）、**6 = 随机设备名广播**（AirPods Pro / JBL Flip 6 / Mi Band 8 等 12 个预设名 + 随机 2 位十六进制后缀）；模式 0–6 在 WebUI 下拉与桌面软件均可选。
- 新增 3 个独立主动工具（全部带 `--authorized`，WebUI/桌面需勾选授权）：
  | 工具 | 作用 | CLI | WebUI 状态字段 | 桌面 |
  |---|---|---|---|---|
  | `ble.ibeacon` | iBeacon 泛洪：随机 UUID/major/minor，company 0x004C、type 0x02、tx -59dBm | `run ble.ibeacon [secs] --authorized` | `ibeacon` | iBeacon 泛洪卡片 |
  | `ble.eddystone` | Eddystone-URL 泛洪：UUID 0xFEAA，随机 scheme + 随机 5–10 位短域名 | `run ble.eddystone [secs] --authorized` | `eddystone` | Eddystone-URL 泛洪卡片 |
  | `ble.connectflood` | 可连接广播风暴：可连接广播 + 常见设备名轮换，连上即 `ble_gap_terminate` 断开 | `run ble.connectflood [secs] --authorized
run ble.drop [secs] --authorized` | `connectflood`（含 `events` 连接次数） | BLE 连接风暴卡片 |
| `ble.drop` | 蓝牙连接打断：被动扫描发现可连接设备（最多 8 个）→ 主动连接 → 约 150ms 后 `ble_gap_terminate` 断开 → 下一个目标循环 | `run ble.drop [secs] --authorized` | `drop`（`sent` 成功连接断开次数、`events` 同、`errors` 连接失败次数） | 蓝牙连接打断卡片 |
- `ble.drop` 说明：BLE 链路层没有类似 Wi-Fi Deauth 的"第三方断开"帧，ESP32 也无法注入 LL_TERMINATE_IND；本工具的做法是作为 Central 主动连接附近的**可连接**设备并立刻断开，对只支持单连接的耳机/手环会让它原连接掉线并频繁重连（对多连接设备多为抖动）。连接会切到 BLE 射频，WebUI 热点可能短暂受影响。
- **极简界面（v0.8.0）**：WebUI 攻击页所有卡片的参数行自动折叠进「高级选项」，默认值已填好，只需勾选授权后点「启动」即可；桌面软件各卡片同样默认填好秒数，点启动即用。
- 广播间隔沿用设置项 `ble_spam_ms`（默认 100ms）；三个工具共用组件 `components/mod_ble_extra/`，通过 `chimera_radio` 锁与其他射频任务互斥。
- `sdkconfig.defaults` 增加 `CONFIG_BT_NIMBLE_ROLE_PERIPHERAL=y`（连接风暴需要 Peripheral 角色；IDF 默认已开启，显式固定）。
- 桌面软件 1.4.0：`TOOL_LABEL` / 攻击页新增 3 张卡片（row 5–6），BLE 刷屏模式下拉扩展到 0–6。



### 4.4.2 v0.8.1 重连修复与 LED 设置分组

- **重连后不再卡在“热点切换中/重连中”**：所有前端请求改为带超时（AbortController，2.5–8 秒）并防并发堆积，热点切换/扫描 5G 断线时旧请求会及时中止，不会占满浏览器连接池；恢复后自动刷新当前页（Wi-Fi 扫描 / 蓝牙扫描 / 攻击状态 / 设置 / 关于）并显示「已重新连接，已刷新数据」，顶栏 CPU/内存同时刷新；监听浏览器 `online` 事件立即重拉数据。
- **蓝牙页同样受益**：断开期间显示「连接断开，正在重连…」，重连后恢复列表与状态。
- **板载 LED**：设置页新增独立「板载 LED 状态灯」分组，可调亮度 0–100%（保存后立即生效，NVS `led_bright`）。


### 4.4.3 v0.9.0 新增：对标 ESP32-DIV / nRFBox 的功能整合

- **`wifi.spectrum`（2.4GHz 频谱分析）**：WebUI 扫描页新增 13 信道柱状图卡片（`GET /api/spectrum`，每秒采样，`run wifi.spectrum [secs]`，被动接收），每信道驻留 120ms 计数并做指数平滑；不发送任何帧。
- **`ble.jammer`（BLE 广播阻塞）**：非连接广播、随机 26 字节厂商负载、20ms 最小间隔持续发送，占满 37/38/39 广播信道；仅授权环境；WebUI/CLI/桌面卡片均可一键启动。**注意：这是高频广播占空，不等同于 nRF24 硬件 jamming，效果有限且未上板实测。**
- **对比 ESP32-DIV / nRFBox 的硬件外设功能**（Sub-GHz / IR / RFID/NFC / GPS / nRF24 128 通道频谱 / Zigbee ProtoKill / nRF24 硬件干扰 / BLE HID Rubber Ducky / GATT Explorer / WPS·ARP·Karma 等）需要额外射频芯片或 STA 入网，ESP32-C5 单板无法实现，未移植。

### 4.4.4 v0.10.0 攻击实现优化（`0.10.0-attackopt`）

> 纯固件内部优化：命令、WebUI/API 参数与状态 JSON 字段全部保持不变；桌面软件仍为 1.6.0。仅改实现质量与攻击时序/状态机，不新增攻击类型。

- **固定节拍发送器（deauth / authflood / probeflood / beacon）**：从“发完一轮再 `vTaskDelay(interval)`”改为用 `esp_timer_get_time()` 计算下一轮绝对截止时间，只睡剩余时间。每轮发送耗时不再累积成节拍漂移；若本轮已经超时才睡醒，则从现在重新排下一轮，不追发积压帧（避免突发洪峰）。
- **统计计数批量化 + 加锁**：每帧计数先累加在任务本地，每秒（及退出前）一次性并入模块状态（`portMUX` 临界区）。`/api/attack/status` 的 `sent/failed/last_err` 字段与 `EVT:deauth.stat` / `EVT:authflood.stat` 格式不变。
- **修复 stop/start 生命周期竞争**：任务退出时先在锁内清 `running/done/cancel`、打印 `EVT:task.state`（使用退出前快照的 cancelled），再释放射频锁，最后才清 `s_busy`；旧任务在 `s_busy=false` 之后不再写任何共享变量。新启动在锁内二次检查 `s_busy`，同 owner 重复 `chimera_radio_claim()` 不会再误释放正在运行任务的射频锁。同一修复覆盖 deauth / authflood / probeflood / beacon / ble.spam / ble.ibeacon / eddystone / connectflood / drop / jammer。
- **Beacon 泛洪改为伪 AP 池**：旧实现每条 Beacon 都换随机 BSSID/SSID，同一伪 AP 只出现 1 帧，扫描端容易丢弃。现在 24 个槽位各自持有固定 BSSID/SSID，连续发 16 次后才换新身份（随机模式）；预设模式下 24 个预设各自固定 BSSID，换槽位后仍复用同一预设，持续可观测。总帧速仍由 `interval` 决定。
- **BLE connectflood 状态机**：收到连接后 `ble_gap_terminate()`，轮询等 DISCONNECT 回调清掉 `s_conn_active`（最长 500ms）再继续；不再 terminate 后固定睡 30ms 就 `ble_gap_adv_start()` 抢跑。
- **BLE drop 修复**：
  - 发起连接后等待 CONNECT 回调给出成功/失败结论（最长 3s，超时 `ble_gap_conn_cancel()`），不再 150ms 后就重复 `ble_gap_connect()` 刷出 already 错误。
  - 用 `s_drop_conn_active` 标志判断是否连上，不再用 `conn_handle != 0`；**`conn_handle = 0` 是合法句柄**，旧实现因此永远不断开第一个连接。
  - 断开后等 DISCONNECT 回调（最长 500ms）。`sent`/`events` 只在成功连上时自增，失败计入 `errors`。
- **Evil Portal 健壮性**：切 2.4G 后显式 `radio_core_set_channel()` 把射频设到 AP 信道（否则可能停在默认信道 1）；stop / 启动失败 / DNS 任务 socket/bind 失败统一走 `radio_core_restore_default_ap()`，DNS 任务起不来时不会再把 `Free_WiFi` 开放热点留在空中；`dns_queries` / `http_hits` / 凭据读取加锁；DNS 失败输出 `EVT:task.state:{"tool":"evilportal","state":"error"}`。
- **版本**：固件 `info` 的 `ver` 变为 `0.10.0-attackopt`，WebUI 静态资源缓存串更新为 `?v=0.10.0`。
- **构建验证**：GitHub Actions `firmware-builds` run `52786122295`（commit `b92896b`，ESP-IDF v5.5.4 / esp32c5）通过；`chimera-c5.bin` 1,583,360 B、`merged-chimera-c5.bin` 1,648,896 B。未上板实测。

### 4.4.5 v0.11.x 实机结果与 C5 原始帧 TX 补丁（`0.11.1-c5tx`）

> **先看结论**：ESP32-C5 官方 `libnet80211.a` 不放行 Deauth(0xC0) / Open Auth(0xB0) 的 `esp_wifi_80211_tx()` 原始帧。v0.11 起：
> - **未打补丁**：首个整轮全部被 `ESP_ERR_INVALID_ARG` 拒绝即快速失败（4 帧后停），输出 `EVT:deauth.unsupported` / `EVT:authflood.unsupported`，不再整段时长刷 `wifi:unsupport frame type` 日志；
> - **打过补丁的构建**（CI 自动）：Deauth 2.4G/5G 正常；Authflood 仅部分成功（见下）；Beacon/Probe/BLE 不受影响。

**构建补丁**（只改本机 SDK，仓库不存二进制）

```bash
. $IDF_PATH/export.sh
python tools/patch_c5_tx.py            # 默认改 $IDF_PATH/components/esp_wifi/lib/esp32c5/libnet80211.a
python tools/patch_c5_tx.py --check    # 检查：可打 / 已打 / 不支持
python tools/patch_c5_tx.py --revert   # 从 .orig 恢复
idf.py build
```

- `tools/patch_c5_tx.py` 把 `ieee80211_raw_frame_sanity_check()` 中的 `addi a3,zero,0xD0; beq a5,a3,allow`（只放行 Action）改成 `addi a3,zero,0xB0; bgeu a5,a3,allow`：放行管理子类型 `0xB0..0xF0`（Auth 0xB0 / Deauth 0xC0 / Action 0xD0 / Action-NoAck 0xE0），Beacon(0x80) 与 Probe Req/Resp(0x40/0x50) 分支不动。共改 2 字节，自动备份 `.orig`。
- 仅针对 ESP-IDF **v5.5.4** 的 `esp32c5/libnet80211.a`：用 12 字节唯一模式 `9306000d638cd702b7060000` 定位，`--check` 可先验证；升级 IDF 后布局未知时脚本会拒绝（不会误改）。
- GitHub Actions `.github/workflows/firmware.yml` 在 Build 前自动执行补丁；本地直接 `idf.py build` 不打补丁时，Deauth/Authflood 会走 fail-fast（`sent=0`，状态/事件会显示 unsupported），其余工具正常。
- 只允许用于自有或已获书面授权的网络；补丁改的是本机 SDK 构建产物，本仓库不分发打过补丁的库文件。

**新增串口统计事件**（累计值，用于上位机/脚本验证；字段名与 `/api/attack/status` 对应）

| 事件 | JSON 字段 | 说明 |
|---|---|---|
| `EVT:deauth.stat` / `EVT:authflood.stat` | `sent, failed` | 每秒一次 + 结束时一次（v0.11 起终值必打） |
| `EVT:beacon.stat` / `EVT:probeflood.stat` | `sent, failed` | v0.11 起每秒 + 结束（之前没有） |
| `EVT:ble.spam.stat` | `sent, errors` | 结束时一次 |
| `EVT:ble.ibeacon.stat` / `ble.eddystone.stat` / `ble.connectflood.stat` / `ble.drop.stat` / `ble.jammer.stat` | `sent, errors, events` | 结束时一次（drop 的 `sent` 只在成功连接时自增，失败计 `errors`） |
| `EVT:<tool>.unsupported` | `err` | 驱动拒绝原始帧时的快速失败提示（deauth/authflood/beacon/probeflood） |

**v0.11.1 实机结果（ESP32-C5 rev v1.2，COM5，已刷 CI 产物）**

- **Deauth**：2.4G 自有 SoftAP 目标 2s（burst=4，interval=20ms）→ 1s 时 `sent=204`，终值 `sent=400, failed=0`；5G 36 信道 1s → `sent=200, failed=0`（5G 仅验证驱动放行，未对真实 5G AP 测试）。
- **Authflood**：补丁后不再被帧类型拒绝，但 2s 仅 `sent=63, failed=337`（1s 时 47/153），失败码 `ESP_ERR_NO_MEM`；换 dummy BSSID 结果相同（49/155@1s、63/337 终值）。**现状：部分可用**；前 ~47 帧后驱动进入 NO_MEM，疑似 TX/状态资源限制，后续计划加 NO_MEM 退避或降低 burst。
- **Beacon**：2s@20ms → 51@1s / 100 终值，failed=0。**Probe**：2s@10ms → 101@1s / 200 终值，failed=0。
- **BLE**（2s）：`ble.spam` 20/0、`ble.ibeacon` 20/0、`ble.eddystone` 20/0、`ble.connectflood` 20/0、`ble.jammer` 91/0（sent/errors）；`ble.drop` 2s 运行 2.38s（sent=1/errors=0/events=1），3s 运行 3.38s（0/1/0）。修复了 v0.11.0 中 `ble.drop` 2s 被 connect 超时拖到 3.89s 的问题。
- **Evil Portal**（v0.10.0 实测，v0.11 未改该模块）：`run evilportal --authorized` → running，`stop evilportal` → done 且日志 `evil portal stopped, AP restored`。
- **桌面软件 1.6.1**：识别 `task.state:"error"`（BLE 初始化失败）并清除运行标记、显示「出错（驱动拒绝或初始化失败）」。CI `desktop-builds` run `52788431899`（commit `35f4362`）Windows/Linux 均构建成功。
- **CI 构建**：v0.11.0 run `52788431920`（commit `35f4362`，artifact `18257336603`；app 1,585,552 B / merged 1,651,088 B）与 v0.11.1 run `52789582507`（commit `146e068`，artifact `18257326637`；app 1,585,664 B / merged 1,651,200 B）均 success，无编译警告。

### 4.4.6 v0.12.0 按键与开机自动扫描（`0.12.0-buttons`）

**实机确认的按键（COM5 上板 GPIO 探测结果）**

- 可编程按键只有 **BOOT：GPIO28，低电平有效**（按下拉低；固件 40ms 消抖，按下沿触发一次）。
- 另一个实物按键是 **RESET（接 CHIP_EN）**：按下会让 USB 串口重新枚举并重启，**不能**作为普通按键，也不能用来开关信标。

**BOOT 按键：开/关不限时 Beacon 假 Wi-Fi**

- 按一下：若 `wifi.beacon` 没在运行 → 开**不限时**（`secs=0`）Beacon 泛洪（随机 SSID 模式，间隔取 `beacon_interval_ms`）；再按一下 → 停掉正在运行的 `wifi.beacon`（无论从哪里启动）。
- 信道：优先取「最近一次 Wi-Fi 扫描中信号最强的 2.4GHz AP」的信道（排除本机 SoftAP）；没有可用扫描结果时用设置 `ap_channel`。
- 若开机自动扫描还占着射频，按键会先停掉 `wifi.scan` / `ble.scan`，等射频释放后开信标（最多等 1.5s）；若被其他任务占用则启动失败并在串口报错（`EVT:button.beacon` 的 `err` 字段）。
- 串口事件：`EVT:buttons.ready`、`EVT:button.press:{"gpio":28}`、`EVT:button.beacon:{"state":"start|stopping","ch":N,"err":"ESP_OK"}`。
- 实测：按下 BOOT → `EVT:button.beacon:{"state":"start","ch":1,"err":"ESP_OK"}`，`beacon.stat sent=21/42`（1s/2s，failed=0）；约 6s 后再按 → `stopping` → `sent=123` → `EVT:task.state:{"tool":"wifi.beacon","state":"cancelled"}`。

**开机自动扫描 Wi-Fi + 蓝牙**

- 新设置 **`boot_scan`**（0/1，默认 **1**）：开机约 1.8s（等 WebUI/SoftAP 稳定）后自动先跑 `wifi.scan`（2.4G+5G），结束后再自动开始 `ble.scan`（时长取 `ble_scan_sec`）。两者由射频锁串行。
- 关闭方法：WebUI「设置 → 开机与按键」取消勾选并保存（**重启后生效**）；或串口 `set boot_scan 0` / `get boot_scan`；或 `POST /api/settings` 带 `boot_scan=0`。
- 串口事件：`EVT:bootscan:{"state":"start|wifi_done|ble_started|done|disabled|skip|wifi_err|wifi_timeout|aborted",...}`。
- 实测：默认值下自动扫到 57 个 Wi-Fi AP（`aps` 计数）并成功启动/完成 BLE 扫描；`set boot_scan 0` + `reboot` 后只打印 `EVT:bootscan:{"state":"disabled"}` 且不启动扫描；测试后已恢复 `get boot_scan` = 1。
- 注意：开机扫描会切 5GHz，WebUI 热点会短暂断开几秒（同手动扫描）；若重启后马上按 BOOT，会按上面的规则停掉扫描并开信标。

**设置/接口/文档**

- WebUI 设置页新增「开机与按键」分组（复选框 `boot_scan` + BOOT 按键说明；i18n zh/en/ja）；`/api/settings` JSON 新增 `"boot_scan":0|1`；CLI `get/set boot_scan`；设置存 NVS 键 `boot_scan`。
- 目前本板只有 1 个可编程按键，所以没有“第二个按钮”可选；BOOT 专用于信标开关，扫描改为开机自动执行（正符合本轮要求）。
- 未在浏览器里目检新的设置分组（需 PC/手机连热点后确认一次）；BOOT 在自动扫描进行中打断扫描再开信标的路径未专门实测（代码已处理）。

**同时包含的 v0.11.2/v0.11.3 结果**

- v0.11.2（commit `7b76a54`，CI run `52790842456` success）试验 Authflood 的随机客户端 MAC 池：`pool=1/4/8/16/32/64` 实测 2s 终值 `sent=77/71/78/76/72/76`、`failed=323/329/322/324/328/324`（默认 72/328）→ **与 SA 池大小无关，已回退**为每帧独立随机 MAC。
- v0.11.3（commit `4e59fed`，CI run `52791785439` success）Authflood `ESP_ERR_NO_MEM` 时停止本轮并按 20→40→80→160→200ms 指数退避：v0.12.0 实测 2s `sent=62, failed=57`（对比 v0.11.1 的 63/337），成功帧数不变、白失败尝试大幅减少。
- v0.11.4（commit `c49b78c`，CI run `52793104587` success）为临时 `btnprobe` 固件，完成 GPIO28 探测后已由 v0.12.0 的真实按键实现替换。
- v0.12.0（commit `57e0cae`，CI run `52795083244` success，artifact `18258833397`）：`chimera-c5.bin` 1,594,192 B（sha256 `02e0f3d74504546cb04d826881ba63b0b993cebe6261096092da6be2b5bc0351`）；`merged-chimera-c5.bin` 1,659,728 B（sha256 `b125727b265c9366f2f26ab7893587d437bb925114a2a8c6afbc368479940594`）。已刷入 COM5 实测通过。

### 4.4.7 v0.12.1/v0.12.2 Authflood NO_MEM 冷却与接口对比（`0.12.2-c5auth`，当前已刷）

- **v0.12.1 试验（commit `c50e7d0`，CI run `52800012837` success）**：把 `wifi.authflood` 改成 `WIFI_IF_STA` + 手动 802.11 序号（`en_sys_seq=false`，参考社区做法）。实机 2s Authflood 得到 `sent=69..76 / failed=62..63`，与 v0.12.0 的 AP 接口 `sent=53..70 / failed=62` 接近；**没有明确收益**。
- **新发现的副作用（两种接口都有）**：Authflood 触发 `ESP_ERR_NO_MEM` 结束后，**立刻**运行 Deauth（同一驱动 TX 资源）只能得到 `sent=21, failed=179`（错误码 `ESP_ERR_NO_MEM`，不是帧类型问题）；空闲等待约 3 秒后 Deauth 恢复 `sent=200, failed=0`。
- **v0.12.2 修复（commit `7976af5`，CI run `52801331896` success，artifact `18260474066`）**：
  - Authflood 回退到 `WIFI_IF_AP` + `en_sys_seq=true`（STA 变体无收益，不保留）。
  - Authflood 若发生过 `ESP_ERR_NO_MEM`，在释放射频锁前**最多冷却 3 秒**（100ms 步进、`stop` 可提前打断），让驱动回收 TX 资源；然后才恢复 AP 并释放锁。串口 `EVT:authflood.stat` 终值先打印，`EVT:task.state:"done"` 在冷却之后。
  - 实机验证：`run wifi.authflood ... 2` 实际耗时 **4.98s**（2s 发送 + 约 3s 冷却），`sent=72, failed=62`；**结束瞬间立刻**运行 Deauth 1s → `sent=200, failed=0`（修复前为 21/179）。不触发 NO_MEM 的正常结束（如被 cancel 或全程成功）不冷却。
- 仍为部分可用：Authflood 受驱动 TX 资源限制，2s 约 70 帧成功；NO_MEM 退避+冷却已避免“白失败堆积”和“连累下一个工具”。
- v0.12.2 产物：`chimera-c5.bin` 1,594,240 B（sha256 `32860f0175c963ef89a84dd7ee32174d5c3eab8dc657aa2e3769ba66518c2e8c`）；`merged-chimera-c5.bin` 1,659,776 B（sha256 `40f5824ab170c308dfba12294ca52cda54258569b560da792a652959659f6c17`）。

### 4.4.8 v0.13.0–v0.13.4 芯片温度显示与热保护（`0.13.4-thermal`，当前已刷）

> 参考网上同平台项目 [tamvt-dev/esp32-c5-wifi-toolkit](https://github.com/tamvt-dev/esp32-c5-wifi-toolkit)（ESP32-C5 双频攻击固件）：它的 `deauthperf [eco|normal|turbo]` 用芯片温度做降速（≥80°C 降档、≥90°C 强制 ECO），NO_MEM 时短暂让出 3–5ms；`patch_libnet80211.py` 则是「整个 sanity check 直接 return 0」的激进补丁。ChimeraC5 继续保留自己的 **2 字节最小补丁**（只放行 0xB0..0xF0 管理子类型），并吸收它的**热降频/过热中止**思路做了防御性实现。

- **芯片温度（sysmon）**：每秒读一次 ESP32-C5 内置温度传感器，`sysmon_info_t.temp_c_x10`（0.1°C 单位，`INT16_MIN` = 不可用）。`/api/sysinfo` 新增 `"temp_ok":true|false` 与 `"temp_c":"xx.x"`（字符串，0.1°C 精度，避免浮点格式问题）。
- **WebUI 顶栏**：新增「温度」pill（zh/en/ja，显示如 `36.3°C`；≥65°C 橙色、≥80°C 红色；不可用显示 `N/A`）。
- **热保护 `sysmon_thermal_guard()`**（deauth / authflood / beacon / probeflood 每个发送轮次调用；v0.13.2 起 `ble.spam` / `ble.ibeacon` / `ble.eddystone` / `ble.connectflood` / `ble.jammer` 的广播循环也调用；v0.13.4 起 `ble.drop` 也接入（见下）。传感器不可用时恒为 OK，不改变行为）：
  | 条件 | 动作 |
  |---|---|
  | ≥ 80°C（< 90°C） | **THROTTLE**：本轮间隔 ×4（默认 20ms → 80ms；beacon 20ms → 80ms），任务继续 |
  | ≥ 90°C | **STOP**：安全结束任务（恢复默认 AP/释放射频锁，`EVT:task.state` 为 `cancelled`，并打印 `EVT:<tool>.thermal:{"state":"stopped"}`） |
  | STOP 后 < 85°C | 解除 STOP 回到 THROTTLE/OK |
  | 正常状态 < 75°C | 回到 OK（不抖动） |
  - 状态变化时打印 `EVT:thermal:{"temp":xx.x,"state":"ok|throttle|stop"}`（每秒读一次，带滞回）。
- **实机验证（v0.13.1，COM5）**：`sysmon: temperature sensor ready (range 20~100C)`；Deauth 1s 时 `EVT:thermal:{"temp":32.1,"state":"ok"}`，`sent=200, failed=0`；**10s Deauth** 每秒约 200 帧（204/404/608/…/2000 终值，failed=0，耗时 10.03s，约 200 帧/秒），温度未达 80°C，未触发降速（室温条件）；10s Beacon 2.4G@20ms 终值 500 帧 failed=0，任务后 1s Deauth 仍 200/0。
- **热降速/中止路径未在实机上触发**（要把芯片烧到 80°C 以上，不适合自动测试）；仅编译通过 + 逻辑审查，阈值与滞回逻辑见 `components/sysmon/sysmon.c`。
- **v0.13.0 的坑**（已修）：初次用 `TEMPERATURE_SENSOR_CONFIG_DEFAULT(20, 110)` 实机报 `temperature sensor install failed: ESP_ERR_INVALID_ARG`；查 ESP-IDF v5.5.4 `components/soc/esp32c5/temperature_sensor_periph.c` 的换算表只有 5 档（50–125 / 20–100 / -10–80 / -30–50 / -40–20），配置必须完整落在某一档内，20~110 跨档被拒。v0.13.1 改为 **20~100** 后成功（`sensor ready`，读数 32.1°C）。
- 版本与 CI：v0.13.0（`1fa93ea`，run `52950005557`）success 但实机传感器安装失败 → v0.13.1（`d4c13e0`，run `52952484428` success，artifact `18323843934`）修复并已刷入 COM5。v0.13.1 产物：`chimera-c5.bin` 1,600,400 B（sha256 `c7e921f4403f1d7ff499ca930211e37f9c302ebc41c4759072f519cc72aab379`）；`merged-chimera-c5.bin` 1,665,936 B（sha256 `5d67540dce4ab1e830b36a2cde71d49cb2256eb096020dce786282c054cc7646`）。CI 构建前自动运行 `tools/patch_c5_tx.py`，产物已含 2 字节 Deauth/Auth TX 补丁。
- 依赖变化：`sysmon` 组件 `REQUIRES ... esp_driver_tsens esp_wifi`；`mod_deauth/authflood/beacon/probeflood` `PRIV_REQUIRES ... sysmon`。

**v0.13.2-thermal（commit `9ebb485`，CI run `52957848970` success，artifact `18327481586`，当前已刷 COM5）**

- 把热保护扩展到 BLE 广播任务：`ble.spam`、`ble.ibeacon`、`ble.eddystone`、`ble.connectflood`、`ble.jammer`（`mod_ble_spam` / `mod_ble_extra`，`PRIV_REQUIRES` 加 `sysmon`）。≥80°C 时每轮间隔 ×4（`ble.jammer` 20ms→80ms，其余 `ble_spam_ms` ×4）；≥90°C 停止任务，打印 `EVT:ble.<tool>.thermal:{"state":"stopped"}`，`EVT:task.state` 为 `cancelled`；正常退出仍 `done`。`ble.drop` 的 `drop_flood_loop` 未加（保持原样）。
- 构建插曲：v0.13.2 首次提交 `634a686` 的 CI run `52956992206` 失败：`mod_ble_extra.c:487: 'thermal_stop' may be used uninitialized [-Werror=maybe-uninitialized]`（`drop` 模式在变量声明之前就 `goto finish`）；把 `bool thermal_stop = false;` 移到函数前部后 `9ebb485` 构建通过。
- 实机验证（v0.13.2，COM5）：开机 `ChimeraC5 v0.13.2-thermal`，`sysmon: temperature sensor ready (range 20~100C)`，`boot_scan=1` 自动扫描完成；`EVT:thermal:{"temp":32.1,"state":"ok"}`；2s 各 BLE 工具：`ble.spam` 20/0、`ibeacon` 20/0、`eddystone` 20/0、`connectflood` 20/0、`jammer` 90/0（2.07s），`ble.drop` 2s 正常结束（该轮无目标 sent=0）；Deauth 1s 仍 200/0。均未触发 80/90°C 路径。
- 产物：`chimera-c5.bin` 1,600,912 B（sha256 `7878392ff6b6ed39e28172374277f69174854835d51ae14899ba914d36d2b84b`）；`merged-chimera-c5.bin` 1,666,448 B（sha256 `d807fd88183a4e5a4b7a9b3e94fa6db644a638b20424333e888ecc885e6f31a4`）。

**v0.13.3-thermal（commit `79037c2`，CI run `52960771478` success，artifact `18328925008`，当前已刷 COM5）**

- 串口新增 `temp` 命令：打印单行 `TEMP:{"ok":true,"temp_c":32.1,"state":"ok|throttle|stop"}`（传感器不可用时 `{"ok":false,"state":"..."}`）；`help` 同步列出。`chimera_core` 的 `PRIV_REQUIRES` 加 `sysmon`。
- WebUI 攻击页 `atk.note`（中文）补充热保护说明：≥80°C 时 Wi-Fi/BLE 主动工具自动间隔 ×4 降速，≥90°C 自动中止（EVT:thermal），顶栏显示当前温度。
- 实机验证（v0.13.3，COM5）：开机 `ChimeraC5 v0.13.3-thermal`，传感器 ready；连续 3 次 `temp` → `TEMP:{"ok":true,"temp_c":32.1,"state":"ok"}`；Deauth 1s → 200/0。
- **40 秒连续 Deauth 压测**（自有 SoftAP，2.4G ch6，burst4/20ms，期间每 ~5s 发一次 `temp`）：总耗时 40.0s，每 2s 左右统计一次；终值 **sent=8000, failed=0**（约 200 帧/秒）；温度仅从 32.1°C 升到 33.1°C，全程 `state:"ok"` 未触发降速；压测后立刻再 Deauth 1s 仍 200/0，任务正常结束。
- 产物：`chimera-c5.bin` 1,601,456 B（sha256 `b60313625b12f1c859fcaf275f13a3ed104fc046ba3a2e5fe6b8f73d4295c920`）；`merged-chimera-c5.bin` 1,666,992 B（sha256 `368437a594d75a8ef5965502989a176494e8d64317b582fe3f6fbaf9869c37d6`）。
- 说明：`EVT:thermal` 只在热状态变化时打印一条（通常首次进入 OK 时一条）；压测脚本日志里反复出现同一条是测试脚本对累积串口缓冲重复正则匹配所致，设备并未刷屏。

**v0.13.4-thermal（commit `e1cea75`，CI run `52964460885` success，artifact `18329064966`，当前已刷 COM5）**

- `ble.drop` 接入热保护：`drop_flood_loop()` 返回值表示是否因 ≥90°C 而停止；≥90°C 时取消扫描/断开连接并返回 `true` → 任务按 `cancelled` 结束并打印 `EVT:ble.drop.thermal:{"state":"stopped"}`；≥80°C 时只把「等待目标/空闲」的 100ms 延时拉长到 400ms，不改变扫描与连接流程。至此所有 Wi-Fi/BLE 主动工具都受热保护。
- 实机验证（v0.13.4，COM5）：开机 `ChimeraC5 v0.13.4-thermal`、传感器 ready、`TEMP:{"ok":true,"temp_c":32.1,"state":"ok"}`；`ble.drop 3` 3.01s 正常结束（sent=1, events=1, errors=0）；`ble.spam 2`、`ble.jammer 2` 各 2.07s 正常 done；Deauth 1s 仍 200/0。80/90°C 路径仍未实测。
- 产物：`chimera-c5.bin` 1,601,648 B（sha256 `e1c0cb2714f24c1810d05a2e214e1f26792700534d2bb1917152a59fd5b8b56a`）；`merged-chimera-c5.bin` 1,667,184 B（sha256 `60bf417db8e26e5bea9e4509e0ee7ceb49708142c351cfb45b6f9a35f52b4991`）。
- 补充压测（v0.13.4，COM5）：`ble.spam 0 15` → 15.05s，sent=146 errors=0；`ble.jammer 10` → 10.07s，sent=446 errors=0；`ble.connectflood 5` → 5.08s，sent=49 errors=0；**30s Deauth** → 30.0s，终值 sent=6000 failed=0，温度 32.1→33.1°C 全程 `state:"ok"`；**15s jammer** → sent=674 errors=0，温度 33.1°C 不变，未触发降速。
- 桌面软件 1.6.1 未改（不显示温度/不解析 `boot_scan`，多出的 JSON 字段不影响它）。

### 4.4.9 v0.14.0 Authflood 每轮帧数优化（`0.14.0-authopt`，当前已刷）

- **来源**：对 `deauth_burst` / `deauth_interval_ms` 做实机 sweep（COM5，v0.13.4，自有 SoftAP 目标，2s Authflood，每轮后等 3.5s 冷却；记录 `EVT:authflood.stat` 终值）：

  | burst | interval | sent | failed | 任务耗时（含 NO_MEM 冷却） |
  |---:|---:|---:|---:|---:|
  | 1 | 10 ms | 68 | 49 | 5.04 s |
  | **1** | **20 ms** | **70** | **15** | **4.98 s** |
  | 1 | 50 ms | 40 | 0 | 1.99 s（未触发 NO_MEM） |
  | 1 | 100 ms | 20 | 0 | 1.93 s |
  | 2 | 20 ms | 67 | 50 | 4.99 s |
  | 2 | 50 ms | 68 | 9 | 4.99 s |
  | 4 | 20 ms（旧默认） | 66 | 55 | 4.99 s |
  | 4 | 50 ms | 68 | 28 | 4.92 s |
  | 8 | 20 ms | 69 | 62 | 5.00 s |
  | 8 | 50 ms | 68 | 30 | 4.98 s |
  | 16 | 20 ms | 70 | 65 | 5.06 s |

- **结论**：2s 内成功帧数上限约 70（≈35/s，驱动 TX 资源上限）与 burst 基本无关；增大 burst 只会把更多帧撞在 `ESP_ERR_NO_MEM` 上（failed 15 → 65）。因此 v0.14.0 **Authflood 固定每轮 1 帧**，间隔仍取 `deauth_interval_ms`（默认 20ms）；`deauth_burst` 只影响 Deauth（默认仍 4 帧/20ms → 200 帧/s，不受本次改动影响）。
- **改动**：`components/mod_authflood/mod_authflood.c` 中 `int burst = 1;`（替换读取 `sc.deauth_burst` 的逻辑，保留注释与 sweep 数据）；版本 `0.14.0-authopt`，WebUI 缓存串 `?v=0.14.0`。
- **实机验证（v0.14.0，COM5）**：开机 `ChimeraC5 v0.14.0-authopt`，传感器 ready，`boot_scan=1` 自动扫描完成（Wi-Fi 约 50 AP + BLE done）；`deauth_burst=4, deauth_interval_ms=20` 未被改动；Deauth 1s → **200/0**；Authflood 2s → 1s 时 `sent=50, failed=1`，终值 **sent=67, failed=15**，耗时 5.04s（2s 发送 + 3s NO_MEM 冷却）；**刚结束立刻** Deauth 1s → **200/0**；`temp` 读数 34.1°C ok。
- **CI**：commit `cf5db8a`，firmware-builds run `52986773202` success，artifact `18338524148`（1,892,446 B）；`chimera-c5.bin` 1,601,488 B（sha256 `c1ada81042d8cd701311e2d7a66d5a0ef5753c8edbab4c29273f17b49d57d506`）；`merged-chimera-c5.bin` 1,667,024 B（sha256 `2240d428d4c21b98f6924cef03391c4ed772f6ecc469ed4b1e37ff864af81849`），已刷入 COM5。
- **v0.14.1-authopt（commit `4ac4ae1`，CI run `52987817260` success，artifact `18339806113`，当前已刷）**：Authflood 冷却可观测化。`/api/attack/status` 的 `authflood` 新增 `"cooling":true|false`；冷却开始/结束打印 `EVT:authflood.cooling:{"state":"start","ms":3000}` / `{"state":"done"}`；WebUI 攻击页在冷却期间显示「冷却中… N」（zh/en/ja，`atk.st.cooling`）。实机：`authflood 2s` → 1.06s `50/1`、1.98s `65/16` → `cooling start` → 4.98s `cooling done` + `task.state done`（3.0s 冷却）；随后 Deauth 1s → 200/0；`TEMP` 33.1°C ok。产物：`chimera-c5.bin` 1,601,840 B（sha256 `3425e593bca4395e9732acd4a7a72ac5d3b79ec185ce05d96496b95f394177ce`）；`merged-chimera-c5.bin` 1,667,376 B（sha256 `695dd849c8c7e2c81282c81a4fb8c138566a6e164f8968973c33d5ea7ec91985`）。

> **WebUI 验证备注**：v0.13.4 曾一次性抓取到 `/api/sysinfo` 返回 `"temp_ok":true,"temp_c":"32.1"`，`/api/settings` 有 `boot_scan=1`，`POST boot_scan=1` → `{"ok":true}`、`boot_scan=2` → 400 `invalid: boot_scan`，HTML 含 `boot_scan` 复选框/`temp-val`，`app.js` 含 `temp_ok`/`sys.temp`/`boot_scan`。**用户要求之后不要再连接设备热点**；WebUI 后续验证只做静态/API 代码检查或在用户明确同意下进行。

### 4.4.10 v0.15.0 可配置热保护阈值与阈值实测（`0.15.0-thermalcfg`，当前已刷）

- **背景**：v0.13.x 的 80°C/90°C 热阈值写死在 `sysmon_thermal_guard()`，室温压测无法验证降速/中止路径。v0.15.0 把阈值做成设置项，既能由用户按环境调节，也能用低阈值实机验证两条路径。
- **设置项（NVS + `/api/settings` JSON + CLI `get/set`，WebUI「设置 → 热保护（重启后生效）」分组）**：
  | 键 | 范围 | 默认 | 说明 |
  |---|---|---|---|
  | `thr_c` | 20–100 °C | 80 | ≥ 此温度进入 THROTTLE（Wi-Fi/BLE 主动工具轮间隔 ×4） |
  | `stp_c` | 21–110 °C | 90 | ≥ 此温度 STOP（安全结束任务，EVT:thermal + cancelled）；须 > `thr_c` |
  - 修改保存后 **重启生效**（sysmon 在 `sysmon_start()` 读取并缓存阈值）；`sysmon_thermal_guard()` 用变量阈值 + 原有滞回（STOP 解除 < stop−5°C；正常回 OK < throttle−5°C）。
  - CLI 同时增大两个值时请先 `set stp_c` 再 `set thr_c`（例如从 20/70 恢复到 80/90：先 `set stp_c 90`，再 `set thr_c 80`），否则会因 `stp_c must be > thr_c` 被拒绝。WebUI 表单一次性提交两个字段无此限制。
  - 非法输入实机验证：`set stp_c 70`（thr_c=80 时）→ `refused: stp_c must be > thr_c`；`set thr_c 101` → `refused: invalid thr_c (20-100)`；`set stp_c 10` → `refused: invalid stp_c (21-110)`。
- **降速路径实机验证（THROTTLE）**：设置 `thr_c=31, stp_c=110` 并重启（芯片约 32.1°C → ≥31 且 <110）→ `temp` 返回 `TEMP:{"ok":true,"temp_c":32.1,"state":"throttle"}`；Deauth 2s（burst4/20ms）→ `EVT:deauth.stat` 终值 **sent=100, failed=0**，耗时 1.94s（对比正常 2s 400 帧；步进变为 80ms → 约 50 帧/秒），证明间隔 ×4 生效。
- **中止路径实机验证（STOP）**：设置 `thr_c=20, stp_c=21` 并重启（温度 ≥21 → STOP）→ `temp` 返回 `state:"stop"`；立即 `run wifi.deauth ... 2 --authorized` → `EVT:deauth.stat:{"sent":0,"failed":0}`、`EVT:deauth.thermal:{"state":"stopped"}`、`EVT:task.state:{"tool":"wifi.deauth","state":"cancelled"}`（在首轮发送前即安全中止并恢复）。
- **恢复默认值**：测试后已执行 `set stp_c 90`、`set thr_c 80` → 重启 → `get` 得 `thr_c=80, stp_c=90, boot_scan=1`，`temp` 返回 `TEMP:{"ok":true,"temp_c":32.1,"state":"ok"}`。**当前板子阈值已恢复为默认 80/90**。
- **THROTTLE/STOP 扩展验证（同 v0.15.0，COM5）**：
  - THROTTLE（`thr_c=31, stp_c=110`）：`wifi.authflood` 2s → **25 sent / 0 failed**（1.94s；正常约 65–70）；`ble.spam 0 2` → **5 sent / 0 errors**（正常 20）；`ble.jammer 2` → **25 sent / 0 errors**（正常约 90）。全部约降至 1/4 速率，任务正常 done。
  - STOP（`thr_c=20, stp_c=21`，`temp` state=stop）：`wifi.authflood` → **0 sent / 0 failed**、`EVT:authflood.thermal:{"state":"stopped"}`、state=cancelled（0.06s）；`ble.spam 0 2` → **0 sent / 0 errors**、`EVT:ble.spam.thermal:{"state":"stopped"}`、state=cancelled（0.06s）。
  - 测试后已执行 `set stp_c 90`、`set thr_c 80` 并重启：`thr_c=80, stp_c=90, boot_scan=1`，`TEMP:{"temp_c":33.1,"state":"ok"}`。`ble.drop`、`ble.ibeacon/eddystone/connectflood` 的 THROTTLE/STOP 路径未单独实测（与已测任务共用同一 `sysmon_thermal_guard()`）。
  - **其余 BLE 工具扩展验证（同 v0.15.0，COM5）**：THROTTLE（31/110）：`ble.ibeacon 2`、`ble.eddystone 2`、`ble.connectflood 2` 均 **5 sent / 0 errors**（各 2.05s，正常 20）；`ble.drop 2` → sent=2 / events=2 / errors=0（2.11s，normal 完成；降速只拉长空闲等待，不改变连接流程）。STOP（20/21）：四个工具均 **0 sent / 0 errors**，`EVT:ble.<tool>.thermal:{"state":"stopped"}`，state=cancelled，约 0.06s 内结束。测试后已恢复 `thr_c=80, stp_c=90` 并重启，`TEMP:{"temp_c":33.1,"state":"ok"}`。至此 deauth / authflood / beacon / probeflood / ble.spam / ibeacon / eddystone / connectflood / drop / jammer 的 THROTTLE 与 STOP 路径均已在实机验证。
- **改动文件**：`chimera_settings.h/.c`（`thermal_throttle/thermal_stop`，NVS 键 `thr_c/stp_c`，默认 80/90，校验 stop>throttle）；`cmd_bus.c`（`get/set thr_c/stp_c` 与范围/交叉校验）；`sysmon.c`（启动读设置、guard 用变量阈值、CMake 加 `chimera_settings`）；`webui.c`（`/api/settings` 增 `thr_c/stp_c` 字段与 POST 校验 `stp_c<=thr_c`）；`index.html` + `app.js`（新分组与两个数字输入、三语 i18n、表单校验）；版本 `0.15.0-thermalcfg`，WebUI 缓存串 `?v=0.15.0`。
- **CI/产物**：commit `d0cbf3e`，firmware-builds run `52989050225` success，artifact `18338539110`；`chimera-c5.bin` 1,604,528 B（sha256 `c5f3e969c084eb2b10dd98b8e7cc39d807f840a02554749ced649ff9e687778a`）；`merged-chimera-c5.bin` 1,670,064 B（sha256 `75cc61304246ddd646d632e313d2d922d5d6639de2553e3cf78a34bb26228f0b`）。已刷 COM5 并实测。
- 未做：新 WebUI 热保护分组的浏览器目检；Authflood 真实第二台授权 AP 验证。

### 4.4.11 v0.15.1 WebUI 代码校验与修复（`0.15.1-webui`）

- **修复粘性校验阻塞设置提交**（`app.js`）：v0.15.0 的 `stp_c ≤ thr_c` 交叉校验会给 `form.stp_c` 设置 `customValidity(...)`，但输入变化时只清除了 `scan_max_ms` 的校验，`stp_c` 的旧错误一直保留；用户改正数值后点保存，`form.reportValidity()` 仍会被旧错误拦住，表单永远提交不了。修复：提交开始时先清 `scan_max_ms` / `stp_c` 的 customValidity 再 `reportValidity()`；`input` 事件同时清两者。
- **加宽设置表单请求体**（`webui.c`）：`settings_post` 的 `body[512]` → `body[1024]`。所有设置项经 `URLSearchParams` 提交，31 字符 SSID + 63 字符密码在含需转义可见字符时最坏约 600B，512 会返回 413；现在可容纳。
- **补全 i18n**：攻击页说明 `atk.note` 的英文/日文补上热保护说明，中文改为“默认 80/90°C 并可在设置 → 热保护调整”，三语一致。
- **静态校验结果**（`app.js`/`index.html`/`webui.c` 自动审计）：88 个 HTML id 无重复、标签闭合无错误、表单字段 22 个全部被 JS 引用；`$()` 引用的 58 个 id 全部存在；123 个 `data-i18n` key 在 zh/en/ja 字典中均存在；53 个 `t()` key 三语齐全；`app.js` 调用的全部 `/api/*` 端点在 `webui.c` 已注册；settings JSON 字段 ↔ `fillForm` 字段 ↔ `buildFormBody` 字段 ↔ 服务端 `settings_post` 接受字段四方一致；esprima 解析 `app.js` 通过；tree-sitter 解析 `webui.c` 通过。
- **构建**：commit `dacb4dc`，CI run `53000110608` success，artifact `18343827759`；`chimera-c5.bin` 1,605,440 B（sha256 `84b2991cb1fae904439fb08c88d7e365e9e5a88671b189e5ff0fed74bd6f953b`）；`merged-chimera-c5.bin` 1,670,976 B（sha256 `61eac01cd145e9d6e44a3aa345132f7154b81267484af084ce4395cf39b1e544`）。
- **未刷入**：v0.15.1 构建期间板子从 COM5 消失（系统只剩 COM4 CH340），无法刷写/串口复测；固件产物已下载到 `C:\ProgramData\ChimeraC5\ci_v151`，等 COM5 恢复后需刷入（当前板上仍是 v0.15.0-thermalcfg）。
- 未做：新修复的浏览器实测（受设备热点限制；用户明确要求不要连接设备热点）；建议下次串口恢复后做一次 `set stp_c 80` 被拒 → 改正 → 保存的 WebUI 实测。
- **v0.15.2-webui（commit `3ca1546`，CI run `53001309931` success，artifact `18344363378`）**：
  - 修复**信道参数 uint8 截断**：`webui.c` 的 deauth / authflood / eapol 三个处理函数先用 `(uint8_t)ch` 再校验，`ch=292` 在 5G 下会回绕成 36 被误接受；现在先以 long 判断 `ch < 1 || ch > 177` 再 cast。串口 CLI `mod_deauth` / `mod_authflood` 的 `long ch` 同样加范围保护。
  - 顶栏温度 pill 颜色改为跟随可配置阈值（`tempThrC/tempStpC` 由 `fillForm` 从 `thr_c/stp_c` 更新；≥ `stp_c` 红色、≥ `thr_c` 橙色），不再写死 80/65°C。
  - 静态审计重跑通过（esprima + tree-sitter + HTML/id/i18n/API 字段检查）。
  - 产物：`chimera-c5.bin` 1,605,424 B（sha256 `0c1072c4d1a8fb7557cdda0100191b0ba6193d3ffab0d6d92b30339df48d682e`）；`merged-chimera-c5.bin` 1,670,960 B（sha256 `358a51d901ca2dd82ea26b351140e03c466d1d64ec2c6bef50ae99cca4101c42`）；已下载到 `C:\ProgramData\ChimeraC5\ci_v152`。
  - **仍未刷入**：COM5 一直未恢复（系统只有 COM4），板上仍是 v0.15.0；恢复后应刷 v0.15.2 并补做 WebUI 实测。
- **Headless Edge 浏览器校验（本地 mock API，2027-01-01，不连接设备热点）**：本地 HTTP mock 提供 settings / sysinfo / results / attack status 等接口，Edge `--headless=new` + CDP 真实执行 app.js：
  - 初始 settings 渲染：`thr_c=80, stp_c=90, boot_scan=true`；mock sysinfo 温度 85.0 → 顶栏显示 `85.0°C`，颜色为 `rgb(255, 179, 71)`（≥thr_c 80 橙色、<stp_c 90，验证温度色跟随设置的阈值）。
  - **sticky customValidity 修复验证**：设 `thr_c=80, stp_c=70` 并派发 submit → `stp_c.validationMessage = 'stp_c must be > thr_c'`；把 stp_c 改为 85 并派发 input → `validationMessage=''`、`form.checkValidity()=true`；再次提交 → 真实发出 `POST /api/settings`，请求体含 `thr_c=80&stp_c=85`，状态显示“已保存…”（若有旧 v0.15.0 的粘性 bug，这里会卡在 `reportValidity()` 不发请求）。
  - **冷却显示验证**：切到 `#attack`（mock `authflood.running=true, cooling=true, sent=50, failed=1`）→ `st-authflood` 文本为 `冷却中… 50 / ✗1`，authflood 启动按钮 disabled、停止按钮可见。
  - 全程 `Runtime.exceptionThrown` / console error = **0**；说明新 WebUI JS 在真实 Chromium 引擎中无运行时异常。

### 4.4.12 v0.15.2 刷入验证与 v0.16.0 Deauth reason 轮换（`0.16.0-deauthrot`，当前已刷）

**v0.15.2-webui 刷入验证（COM5 重新出现后）**

- 板子 USB 恢复后（`USB\VID_303A&PID_1001` 三个接口均 OK）刷入 `ci_v152\merged-chimera-c5.bin`（1,670,960 B，sha256 `358a51d9…4101c42`，刷写校验通过）。
- 启动：`ChimeraC5 v0.15.2-webui`，温度传感器 ready，`boot_scan=1` 自动扫描完成（2.4G 52 + 5G 13 个 AP，BLE done）；`thr_c=80, stp_c=90, boot_scan=1`；`TEMP:{"ok":true,"temp_c":30.1,"state":"ok"}`；heap ≈ 87 KB。
- **v0.15.2 的信道截断修复实机生效**：`run wifi.deauth ac:a2:6a:24:1e:e5 292 5g 1 --authorized` → `err: invalid channel 292 for band 5g`（v0.15.1 及以前会因 `(uint8_t)292 == 36` 被误接受）。
- Deauth 1s 回归：`sent=200, failed=0`。

**v0.16.0 新增：Deauth reason 轮换（可选，默认关）**

- 新增设置 `deauth_rot`（0/1，默认 0）：为 1 时 Deauth 每一帧轮换 reason `1/3/6/7/8`，而不是整段只用 `deauth_reason`。参考同类 C5 固件（esp32-c5-wifi-toolkit）的做法——部分客户端/AP 只对特定 reason code 响应，单 reason 重复发送时个别设备会忽略并保持连接。默认关闭，保持旧行为兼容。
- 生效方式：`set deauth_rot 1`（重启后仍保留，NVS 键 `d_rot`）或 WebUI「设置 → 主动测试参数」勾选「Deauth 每帧轮换 reason」；`/api/settings` JSON 新增 `deauth_rot`。
- 实机验证（v0.16.0，COM5）：`deauth_rot=0` 时 Deauth 1s → 200/0；`set deauth_rot 1` 后 Deauth 2s → `204@1s / 400 终值, failed=0`（帧速不变，证明轮换不影响节拍）；`set deauth_rot 2` → `refused: invalid deauth_rot (0|1)`；随后恢复 `deauth_rot=0`；`TEMP` 33.1°C ok。
- Headless Edge + 本地 mock 验证新增字段：mock `deauth_rot=1` 时设置页复选框为勾选；取消勾选后提交实际发出 `POST /api/settings`，body 含 `deauth_rot=0&deauth_reason=7`；JS 异常 0。
- 静态审计：设置表单 23 个字段、`buildFormBody`、`settings_post` 三方字段集合完全一致（无多余/缺失）；i18n 124 个 `data-i18n` key 三语齐全；`webui_audit.py` / `webui_fields_audit.py` / esprima / tree-sitter 全部通过。
- CI/产物：commit `97c67ce`，firmware-builds run `53093762804` success，artifact `18383112245`；`chimera-c5.bin` 1,606,752 B（sha256 `c9963ed34be15b0c7884d5213fef3d2d108072cd368461dd31a2b303afc4b5a8`）；`merged-chimera-c5.bin` 1,672,288 B（sha256 `60b9b4e051a58afea5d2627e94ff942ff4ddecd65a5dc3c69aa0ffc62966306d`）。已刷入 COM5 并实测。
- 未做：reason 轮换对真实客户端断开效果的对比（需要第二台授权 AP + 客户端）；`deauth_rot` 在 WebUI 设备端（实际固件页面）的目检仍受“不连设备热点”限制。

### 4.4.13 v0.16.1 厂商风格随机 SSID + Beacon 端到端验证（`0.16.1-vendorssid`，当前已刷）

**改动**：`wifi.beacon` 的随机模式（mode 0）不再生成纯随机字母串，而是按真实路由器命名习惯生成 SSID：内置 24 个厂商模板（`ChinaNet-`、`CMCC-`、`TP-LINK_`、`HUAWEI-`、`Xiaomi_`、`Redmi_`、`HONOR_`、`ZTE-`、`MERCURY_`、`Ruijie-`、`Tenda_`、`FAST_`、`DIRECT-`、`H3C-`、`asus-`、`AndroidAP_`、`iPhone`、`HiWiFi_`、`Switch_` 等），80% 概率套模板 + 4 位随机后缀（大小写十六进制或 base36），20% 概率保留纯随机串，避免整片列表过于整齐反而可疑。预设模式（mode 1）不变。

**端到端验证（PC 侧被动扫描空口，未连接设备热点）**：
- 方法：设备运行 `run wifi.beacon 6 40 20 0 --authorized`（ch6，20ms 间隔，厂商风格随机 SSID），PC 用 `wlanapi.dll!WlanScan` 强制触发 WLAN 扫描后读 `netsh wlan show networks mode=bssid`（Windows 连接状态下 `netsh` 只返回缓存，不强制扫描会看不到新 AP）。
- 结果：基线可见 **43** 个真实 AP；beacon 开启后可见 **46** 个，其中新增 15 个，明确包含本次伪造的样式：
  - `DIRECT-5n8b`（DIRECT- 模板 + 4 位 base36）
  - `CMCC-y9Q7`（CMCC- 模板）
  - 以及 `bRLX-zpukrVRkh`、`q0YR8bOrrommzsZ` 等纯随机分支样本
- 设备侧统计：`EVT:beacon.stat:{"sent":2000,"failed":0}`（40s，50 帧/秒，与 20ms 间隔一致）。
- **结论**：这是 Beacon 泛洪首次拿到“其他设备确实看到伪 AP”的端到端证据；此前只有发送计数。厂商风格 SSID 生成逻辑也一并在真实扫描结果中确认生效。

**回归**：mode 0 与 mode 1 各 2s 均 `sent=100, failed=0`；Deauth 1s 正常；`TEMP` 33.1°C；`deauth_rot=0`。

**CI/产物**：commit `721d995`，firmware-builds run `53094508612` success，artifact `18383931544`；`chimera-c5.bin` 1,607,440 B（sha256 `47566c093bf8e18a2f4483d629db931af5c776c6350fc00247932e04772e89a2`）；`merged-chimera-c5.bin` 1,672,976 B（sha256 `c2196ad21e10c84c61389392fab9395094810a9a5500d0e4004dfcdd14ac38d3`）。已刷入 COM5 并实测。

**注意**：PC 端扫描只能看到强信号伪 AP；本次新增 15 个说明设备距离与信号强度足以被邻机识别。未对第三方网络做任何主动测试（Beacon 是广播帧，目标为其自身空口，非干扰任何特定 AP）。

### 4.4.14 v0.16.2 Beacon 伪装 WPA2（RSN IE）+ 对照验证（`0.16.2-rsn`，当前已刷）

**改动**：`wifi.beacon` 发出的 Beacon 帧默认带 **RSN IE**（id 0x30，len 20：version 1 + group CCMP + pairwise CCMP + AKM PSK + caps 0），并把 capability 的 **Privacy 位置 1**。真实环境里开放 AP 占比很低，纯开放伪 AP 一眼可疑、现代手机会告警；现在伪 AP 在扫描列表里显示为 **WPA2-Personal**，与周围真实路由器混在一起。

- 新设置 `beacon_rsn`（0/1，**默认 1**，NVS 键 `b_rsn`）：1 = 伪装 WPA2（带 RSN IE + Privacy），0 = 开放网络。CLI `get/set beacon_rsn`、`/api/settings` 字段、WebUI「主动测试参数」复选框均已接线（zh/en/ja）。
- 帧长仍远小于 `BEACON_MAX_FRAME=160`（原 ~87B + 22B RSN）。

**端到端对照验证（PC 侧 `WlanScan` 强制扫描 + `netsh wlan show networks mode=bssid` 读 Authentication 字段）**

| 设置 | 基线可见 SSID | beacon 期间新增 | 新增项 Authentication |
|---|---:|---:|---|
| `beacon_rsn=1`（默认） | 39 | **25** | 全部 **WPA2-Personal**（如 `ChinaNet-TWda`、`TP-LINK_7E38`、`HiWiFi_07ax`、`ChinaNet-ECD1`） |
| `beacon_rsn=0`（对照） | 38 | **17** | 伪 AP 中 `CMCC-29E1`、`DIRECT-y19w`、`ZTE-D93A` 显示 **Open** |

- 设备侧统计：30s → `EVT:beacon.stat:{"sent":1500,"failed":0}`（50 帧/秒）；25s → 1250/0。
- **结论**：RSN IE 被 Windows WLAN 服务正确解析，伪 AP 以 WPA2 身份出现；关闭开关后同一批 SSID 变回 Open，开关有效。这是继 v0.16.1 之后第二次拿到“其他设备视角”的证据（这次还带加密属性）。
- 测试后已把 `beacon_rsn` 恢复为 1。

**CI/产物**：commit `a713ab9`，firmware-builds run `53101807132` success，artifact `18387330193`；`chimera-c5.bin` 1,608,688 B（sha256 `064655a7e063bf6daf8ea799bdd287b004a257f0e2a537d122a9ba146fd6aebf`）；`merged-chimera-c5.bin` 1,674,224 B（sha256 `f1c7df15d887bef26b50690fc716a1a1017b76fcc3db74076f36bb48a843326f`）。已刷入 COM5 并实测。

### 4.4.15 v0.16.3–v0.16.5 Beacon 支持 5GHz + 错误上报修复（`0.16.5-beacon5g`，当前已刷）

**功能：Beacon 支持 5GHz（v0.16.3）**

- `mod_beacon_configure()` 现在按信道推断频段（`<= 14` → 2.4G，`>= 32` → 5G），任务启动时调 `radio_core_set_band()` 切到对应频段；CLI 用法变为 `run wifi.beacon [ch 1-14|32-177] ...`，WebUI 信道输入放宽到 1–177 并在提示里标注“1–14 = 2.4G，32–177 = 5G”，`/api/attack/start` 的 beacon 校验也改用 `radio_core_channel_valid()`。
- 实机：`wifi.beacon 36 …`（5G）与 `wifi.beacon 6 …`（2.4G）都是 100 帧/2s、failed=0。

**5G 信道实测可用性（重要）**

| 信道 | 结果 |
|---|---|
| 36（UNII-1）、44（UNII-1） | ✅ 正常发出（100 帧/2s，failed=0） |
| 149（UNII-3）、157（UNII-3） | ❌ `radio_core_set_channel` 返回 `ESP_ERR_INVALID_ARG`（band 切换本身 OK）——本板/当前地区配置下 UNII-3 不可用 |

**错误上报修复（v0.16.4 + v0.16.5）**

- v0.16.4：切换频段/信道失败时不再静默“done + sent=0”，改为打印 `EVT:beacon.error:{"ch":…,"band":…,"err":"…"}`，`EVT:task.state` 记为 **`error`**（WebUI/桌面 1.6.1 均可显示）。
- v0.16.5：修复上一版错误事件里 `err` 恒为 `ESP_OK` 的问题（`set_channel` 的返回值被丢弃），并把 band 与 channel 的错误码分开输出。现在 ch149 显示 `"err":"ESP_ERR_INVALID_ARG","err_band":"ESP_OK"`，能直接判断是信道而不是频段被拒。
- 期间 v0.16.5 首次提交（`f260cb2`）CI 构建失败：`mod_beacon.c:347: 'err' undeclared`（重构时把共享的 `err` 变量挪进了 else 作用域），已由 `c7efef9` 修复并通过。

**5G Beacon 端到端验证（用预设 SSID 做标识）**

- 方法：`run wifi.beacon 36 25 20 1 --authorized`（5G ch36，预设 SSID 模式），PC 侧 `WlanScan` 强制扫描后读 `netsh wlan show networks mode=bssid`。
- 结果：基线 46 个 SSID（不含这些预设名）→ beacon 期间可见 50 个，新增 17 个，其中明确出现本次伪造的预设名：
  - `Test-AP` → **WPA2-Personal**
  - `CCTV_CAM` → **WPA2-Personal**
  - `IoT_Device` → **WPA2-Personal**
- 设备侧 `EVT:beacon.stat:{"sent":1250,"failed":0}`（25s → 50 帧/秒）。
- **结论**：5GHz Beacon 泛洪确实被其他设备收到并显示为 WPA2 伪 AP；这是 5G 双频能力的直接证据（2.4G 版见 4.4.13 / 4.4.14）。

**CI/产物**：v0.16.3 `c7390d7`（run 53108485271，sha256 merged `8c9e046c…d64658`）；v0.16.4 `392ed34`（run 53109145093，sha256 `aa2c50c7…36c8cfa9`）；v0.16.5 `c7efef9`（run 53110382071 success，artifact `18389559401`，`chimera-c5.bin` 1,609,040 B sha256 `484b26030ac370c845caefe0384ec9a6a42b8ebde2c4cf08b0d233f0e6933f19`，`merged` 1,674,576 B sha256 `13629ceef3853e8b30034338ad15b0e9527ca52c5e1dad62ececedadc5fc3f7b`）。当前板上为 v0.16.5。

### 4.4.16 v0.16.6 Beacon 不可用信道自动回退（`0.16.6-beaconfb`，当前已刷）

**问题**：v0.16.5 在 5G ch149/ch157 上会直接报 `EVT:beacon.error`（本板 UNII-3 不可用），用户选中这些信道就只能失败。

**改动**：目标信道被拒绝时（且频段切换成功），自动在同频段的常用信道里找一个可用的继续发 Beacon：

- 2.4G 回退顺序：1 → 6 → 11 → 3 → 9
- 5G 回退顺序：36 → 40 → 44 → 48
- 成功则打印 `EVT:beacon.fallback:{"want":149,"use":36}`，任务正常 `done`；DS Parameter 里的信道也同步为实际使用的信道，避免帧内信道与实际发射信道不一致。
- 全部回退都失败时才报 `EVT:beacon.error` + `state=error`。

**实机验证（v0.16.6，COM5）**

| 请求信道 | 结果 |
|---|---|
| 5G 149 | `EVT:beacon.fallback:{"want":149,"use":36}` → `sent=150`（3s），failed=0，done |
| 5G 157 | `EVT:beacon.fallback:{"want":157,"use":36}` → `sent=150`，failed=0，done |
| 5G 36 | 无 fallback，直接 `sent=150`，done |
| 2.4G 14 | 无 fallback（本板接受），`sent=100`（2s） |
| 2.4G 6 | 无 fallback，`sent=100` |

**回退后可见性验证**：`run wifi.beacon 149 20 20 1`（请求 149 → 实际回退 36，预设模式）→ PC 强制扫描：基线 39 个 SSID → beacon 期间 46 个、新增 17 个，其中出现 `Get Free WiFi`、`Test-AP`、`IoT_Device` 三个预设伪 AP；设备 `sent=1000`（20s，50/s）。说明回退后的 Beacon 确实被其他设备收到。

**CI/产物**：commit `17559dd`，run `53114923205` success，artifact `18391808385`；`chimera-c5.bin` 1,609,184 B（sha256 `d970b2ed450ea8327e99d19e40a5a8931f54653727a722ba5c4054851e125b74`）；`merged-chimera-c5.bin` 1,674,720 B（sha256 `e5fd5b19b90ba8be0020e15f1a06ce3a658fef9798a94f2764af323ac54345e9`）。已刷入 COM5 并实测。

### 4.4.17 v0.16.7 Beacon 增加 HT 能力（802.11n）（`0.16.7-beaconht`，当前已刷）

**改动**：Beacon 帧在 RSN IE 之后追加 **HT Capabilities（IE 45，26B）** 与 **HT Operation（IE 61，22B）**：

- HT Capabilities：`HT Cap Info 0x096C`（20/40MHz、SGI20/40、A-MPDU）、A-MPDU params `0x1B`、Supported MCS Set `MCS0-7`（1 空间流）、HT ext/TXBF/ASEL 置零。
- HT Operation：primary channel 跟随实际发射信道（含频道回退后的信道），其余置零。
- 原因：现代路由器几乎都带 HT IE；只宣告 legacy rates（1/2/5.5/11/6/9/…）的 AP 在扫描端显得老旧，容易被判断为异常。
- 帧长：32 字节 SSID + RSN 时最长 **163B**，缓冲 `BEACON_MAX_FRAME` 由 160 提到 **220**；顺手把 `build_beacon()` 的 `memset` 从固定 116B 改为按缓冲大小清零（旧写法虽不影响结果，但不严谨）。

**实机验证（v0.16.7，COM5）**

- 2.4G ch6：`sent=100`（2s），failed=0；5G ch36：`sent=100`，failed=0；5G ch149（触发回退）：`sent=100`，failed=0（回退到 36 后正常）。
- 加了 HT IE 后伪 AP 仍能被 PC 看到：`run wifi.beacon 6 20 20 1`（预设模式）→ 基线 31 个 SSID → beacon 期间 36/38 个，新增 10–11 个，出现 `Get Free WiFi`、`NETGEAR`、`Linksys` 预设伪 AP；设备 `sent=1000`（20s，50/s）。
- 局限：Windows `netsh wlan show networks` 不显示 802.11n 标识，无法直接从扫描结果确认 HT IE 被解析；本机也没有抓包工具，因此“HT IE 生效”仅有帧构造与发送成功的证据，未做比特级 dump 校验。

**CI/产物**：commit `b801a2b`（含 `a1c3e4c`），run `53125120912` success，artifact `18395986652`；`chimera-c5.bin` 1,609,360 B（sha256 `39a1f3d891cf5dd1ee289dd84a0be6f8e96a4257f1d381159b176c8bca18c096`）；`merged-chimera-c5.bin` 1,674,896 B（sha256 `05efb331621f985c674c080011e79e401c92e7ac526c339805e65c88941c8a49`）。已刷入 COM5 并实测。

## 4.5 桌面串口控制软件（Windows / Linux / macOS，v0.4.0 新增）

> 设备插上电脑**不会**出现“只读 U 盘”：ESP32-C5 片上只有 USB Serial/JTAG 控制器（无 USB OTG，ESP-IDF `soc_caps.h` 里没有 `SOC_USB_OTG_SUPPORTED`，也没有 TinyUSB Device 栈），硬件上无法枚举为 USB 大容量存储（MSC）。替代方案：**USB 串口本身就是控制通道**，控制软件由设备 WebUI 的 `/download` 提供下载，也可直接从仓库 `tools/desktop/` 获取。

**获取**
- 设备热点（`ChimeraC5-XXXX`）→ 浏览器打开 `http://192.168.4.1/download` → 下载 `chimera_ctl.py` / `README.txt`
- 或仓库：`tools/desktop/`（`chimera_ctl.py`、`build_windows.bat`、`build_linux.sh`、`README.txt`）
- 已打包好的二进制（**[Release v0.4.0-desktop](https://github.com/KotobaWakusei/ChimeraC5/releases/tag/v0.4.0-desktop)** 附件）：Windows `ChimeraC5-Control.exe`（PE32+ GUI，11.6MB，GitHub Actions `windows-latest` 构建，双击即用）、Linux `chimera-ctl-linux-x86_64`（ELF x86-64，13.7MB）；也可以自己跑 `build_windows.bat` / `build_linux.sh`

**运行**
| 平台 | 直接运行源码 | 已打包二进制 |
|---|---|---|
| Windows | 安装 Python 3（自带 tkinter）后 `python chimera_ctl.py` | 双击 `ChimeraC5-Control.exe`（`--onefile --windowed`） |
| Linux | `sudo apt install python3-tk && python3 chimera_ctl.py` | `./chimera-ctl`（串口权限：加入 `dialout` 组） |
| macOS | `python3 chimera_ctl.py`（建议 `brew install python-tk`） | — |

只依赖 Python 标准库：GUI 用 tkinter，串口层自带（Linux/macOS 用 `termios` + `select`，Windows 用 `ctypes` 调 `CreateFileW/DCB/ReadFile/WriteFile`），**不需要 pyserial**。

**界面**
1. 顶栏：串口下拉（刷新 / 自动检测 → 逐个串口发 `info` 探测）/ 连接·断开 / 已连接状态 / 设备名+版本
2. **概览**：名称、固件版本、芯片、核心数、空闲堆、历史最低堆、运行时间（每 5 秒自动 `info`）；快捷按钮 `info` / `tools` / `help` / 板载 LED（自动·灭·红·绿·蓝）/ 开始扫描
2.5 **设置（v0.5.0 / APP 1.1.0 新增）**：连接后自动 `get` 填充 13 项设置（热点 AP 6 项 + 扫描 5 项 + BLE 时长 + 界面语言/刷新）；「应用设置」逐条发 `set`（约 120ms 间隔），「恢复默认」发 `reset` 后自动重读，「重启设备」发 `reboot`（带确认框）；数值范围本地预校验
3. **Wi-Fi 扫描**：结果表格（SSID/BSSID/信道/频段/信号/加密，含 WPA3·OWE 标记）、统计（2.4G/5G/合计/最强）、筛选框；点选一行自动填入攻击目标
4. **BLE 扫描**：名称/MAC/类型/信号
5. **攻击 / 监听（需授权）**：顶部授权勾选框（未勾选时主动工具按钮禁用）+ 目标下拉（取扫描结果）+ 可手改 BSSID/信道/频段；7 张卡片：Deauth、Beacon 泛洪（含模式 0/1）、Evil Portal（捕获记录实时显示）、EAPOL（M1–M4 点亮 + 握手完整提示）、Deauth 检测（事件列表）、全帧监听（每 2 秒 `EVT:monitor.stat` 计数）、BLE 广播刷屏
6. **终端 / 日志**：全部原始输出（含 `>>>` 命令回显）、任意 CLI 命令输入、快捷命令、清空/保存日志

**串口协议**（`esp_console` USB Serial/JTAG，115200 8N1，`\r\n` 结尾）
- 命令：`help` / `tools` / `info` / `run <tool> ...` / `stop <tool>` / `status <tool>`；一行最多 8 个参数 / 192 字节
- `info`（v0.4.0 新增）返回单行：`INFO:{"name":"ChimeraC5","ver":"0.4.0-desktop","chip":"esp32c5","rev":1,"cores":1,"heap":123456,"min_heap":100000,"up":42}`
- 事件：`EVT:task.state`、`EVT:wifi.scan.ap/band/error`、`EVT:ble.scan.dev`、`EVT:deauth.stat`、`EVT:eapol.stat`、`EVT:detect.deauth`、`EVT:monitor.stat`（v0.4.0 新增，每 2 秒）、`EVT:evilportal.state`、`EVT:evilportal.cred`
- 主动工具（`wifi.deauth` / `wifi.beacon` / `evilportal` / `ble.spam`）必须带 `--authorized`，GUI 勾选授权后自动追加
- 调试：`python3 chimera_ctl.py --probe`（列出并探测串口）、`python3 chimera_ctl.py --info /dev/ttyACM0`

**WebUI 下载接口（v0.4.0 新增）**
| 方法 | 路径 | 说明 |
|---|---|---|
| GET | `/download` | 下载页（说明 + 链接） |
| GET | `/download/chimera_ctl.py` | 桌面控制软件源码（`Content-Disposition: attachment`） |
| GET | `/download/README.txt` | 运行/打包说明 |

所有这三条由固件内嵌的同一份文件提供（`components/webui/www/chimera_ctl.py` 与 `tools/desktop/chimera_ctl.py` 保持一致，修改后两边同步）。

---

## 5. 数据与持久化

| 类型 | 位置 | 现状 |
|---|---|---|
| WebUI 设置（AP 名称/密码/加密/信道/最大连接数/隐藏、扫描主动被动/驻留/隐藏 SSID、BLE 时长、语言、刷新间隔） | NVS 命名空间 `chimera` | ✅ 已实现（设置页） |
| Wi-Fi 驱动配置 | `WIFI_STORAGE_RAM` | 目前存内存（重启丢失），后续按需改 |
| 扫描结果缓存 | RAM（Wi-Fi 128 条 / BLE 64 条） | 重启清空，M2 接流式存储写 SD/Flash |
| 大文件（PCAP / WiGLE CSV / 字典） | `storage` SPIFFS 分区 1.9MB 或 XIAO 板载 microSD | M2 实现 |

NVS 键名（≤15 字符）：`ap_ssid` `ap_pass` `ap_auth` `ap_ch` `ap_maxconn` `ap_hidden` `sc_active` `sc_hidden` `sc_min` `sc_max` `ble_sec` `ui_lang` `ui_refresh`。旧固件留下的旧键（少数字段）缺失时自动回退默认值。

---

## 6. 常见问题

- USB 当无线网卡？USB 当键盘？持久化？→ 见 [`FAQ.md`](FAQ.md)（Q1/Q2/Q3）。
- 想改默认 AP 密码/名称且不想每次重新烧录 → 用 WebUI 设置页保存（NVS），或改 `components/chimera_settings/chimera_settings.c` 里的默认值后重新编译。
- 烧录后串口无输出 → 确认插的是板子的原生 USB 口（USB Serial/JTAG），波特率 115200；确认 `sdkconfig` 里 `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y`。
- 扫描 5G 时 WebUI 打不开 → 正常现象（单射频切 band），等 2–3 秒自动恢复。
- 顶部 CPU 一直是 0%？→ 检查 `sdkconfig` 是否包含 `CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS=y`（`sdkconfig.defaults` 已默认写入；改过 `sdkconfig` 的话删掉重新 `idf.py set-target esp32c5` 生成）。idle 占比 100% 的瞬间显示 0% 属正常。
- 改了语言但部分文字没变？→ 动态表格和状态文字会随语言切换立即重绘；若仍有个别旧文案，刷新页面即可。

---

## 7. 合规声明

本项目是无线安全**研究与测试**工具。`wifi.scan` / `ble.scan` 只被动接收广播帧，但后续主动测试工具只能用于你拥有或已获书面授权的网络与设备。未经授权对他人网络进行解除认证、干扰或伪造接入点，在中国违反《网络安全法》《无线电管理条例》，情节严重可追究刑事责任。
