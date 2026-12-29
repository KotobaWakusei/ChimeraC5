# ChimeraC5 使用说明（全能 WebUI + 系统监控 + BLE 扫描）

> 适用版本：`0.2.0-webui`（commit 见仓库 main 分支）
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

ChimeraC5 v0.2.0-webui (ESP32-C5)
Legal: 仅限你拥有或已获书面授权的网络/设备；输入 help 查看命令。
```

- `ChimeraC5-XXXX`：`XXXX` 是 STA MAC 的后两字节；如果之前在 WebUI 设置过 AP 名称就用你设置的。
- 默认 AP 密码 `chimera1234`、**WPA2/WPA3 过渡模式（SAE，PMF 可选）**、信道 6、最大 2 个客户端；可在设置页切换为仅 WPA3-Personal（强制 PMF）、仅 WPA2 或开放网络，并可隐藏 SSID。

---

## 3. 全能 WebUI（布局参考 Deauther Web Interface）

1. 手机/电脑连接 Wi-Fi：`ChimeraC5-XXXX`，密码 `chimera1234`（如果改过设置，以设置为准）。
2. 浏览器打开 **http://192.168.4.1/**（多数手机会自动弹出登录页）。
3. **每个页面顶端**固定显示状态栏：`CPU 占用率`（带进度条）、`内存占用率`（带进度条）、`运行时间`，每 2 秒刷新一次（`/api/sysinfo`）。
4. 四个标签：**扫描 / 蓝牙 / 设置 / 关于**。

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

### 3.4 设置（NVS 持久化，仿 Deauther 的 Settings 页，全部详细设置项）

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

### 3.5 关于

- 显示版本、芯片型号与版本/核心数、ESP-IDF 版本、STA/AP MAC、当前热点 SSID 与加密方式、空闲堆 / 历史最低空闲堆 / 最大连续块、任务数、运行时间，以及已注册工具列表（`/api/info`）。
- API 列表和合规提示。

### 3.6 其他设备/工具直接调 API 示例

```bash
curl http://192.168.4.1/api/sysinfo           # CPU / 内存 / 运行时间
curl -X POST http://192.168.4.1/api/scan      # 开始 Wi-Fi 双频扫描
curl http://192.168.4.1/api/results           # 取结果
curl -X POST http://192.168.4.1/api/scan/stop # 停止扫描
curl -X POST http://192.168.4.1/api/ble/scan  # 开始 BLE 扫描
curl http://192.168.4.1/api/ble/results       # 取 BLE 结果
curl -X POST http://192.168.4.1/api/ble/stop  # 停止 BLE 扫描
curl http://192.168.4.1/api/info              # 设备信息 + 工具列表
```

### 3.7 性能与实现要点

- 后端：结果 JSON 用聚合缓冲（768B 一次 flush）替代逐行 chunk，减少 HTTP 分块发送次数；CSS/JS 设置 `Cache-Control: public, max-age=3600`，HTML 引用带 `?v=0.2.0` 版本号做缓存失效；`/favicon.ico` 直接 204。
- 前端：仅在当前标签页 + 页面可见（`visibilitychange`）时轮询；JSON 与上次完全一致时不重建 DOM；表格行只拼一次 `innerHTML`；所有动态文本经 `esc()` 转义。
- 固件：`sysmon` 采样任务优先级 1、栈 3072B，每秒一次快照，HTTP 处理函数只读缓存，不阻塞 Web 服务。

---

## 4. 串口 CLI

串口监视器里直接输入命令（回车执行）：

```
help                       显示帮助
tools                      列出已注册工具（wifi.scan / ble.scan）
run wifi.scan              启动双频 Wi-Fi 扫描（非阻塞，结果边扫边打印；参数取设置）
status wifi.scan           查看状态：idle / running / stopping
stop wifi.scan             停止扫描
run ble.scan               启动 BLE 被动扫描（时长取设置里的 ble_scan_sec）
status ble.scan
stop ble.scan
```

- 主动测试类工具（如 `wifi.deauth` 等，M3 才实现）必须加 `--authorized` 才会执行，否则打印拒绝提示；`wifi.scan` / `ble.scan` 是被动接收，不需要。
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
- 命令行在 `stdin` 上按行读取，一行最多 192 字节、最多 8 个 token。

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