# ChimeraC5（奇美拉 C5）

> 面向 ESP32-C5 的模块化无线安全研究固件 —— 把 ESP32 Marauder、GhostESP、nRFBox PRO、Biscuit、Bruce、Warwalker 的长处整合进**同一套架构**。
>
> **当前状态：M0 骨架 + M1 核心 + 全能 WebUI + 攻击/监听工具集 + 桌面串口控制软件 + 设置 CLI + PCAP 抓包下载 + 系统监控 + WPA3 支持 + 板载 LED + 扩展攻击包 + 攻击实现优化（2027-01-01，v0.15.2-webui）**。已实现：命令总线、Tool 注册表、双频 `radio_core`（ESP-IDF 原生 `esp_wifi` 初始化 + 2.4G/5G band 切换；SoftAP 支持 WPA2 / WPA2+WPA3 过渡 / WPA3-Personal SAE + PMF，可配置最大连接数与隐藏 SSID）、`wifi.scan`（2.4G / 5G 分两轮扫描，支持主动/被动与驻留时间设置，识别 WPA3 / OWE / WPA3-Enterprise 并输出 `EVT:wifi.scan.ap` 事件）、`ble.scan`（NimBLE 被动扫描，输出 `EVT:ble.scan.dev` 事件）、**全能 WebUI**（顶部状态栏实时显示 CPU / 内存 / 运行时间；扫描 / 蓝牙 / 设置 / 关于 四个标签；表格搜索/频段筛选/排序、可停止扫描；详细设置项；中/英/日三语言默认中文）、`sysmon` 系统监控（FreeRTOS idle 计数器算 CPU%、内部 RAM 快照，1s 采样）NVS 持久化设置（13 个键），以及 **v0.3.0 攻击/监听工具集（仅授权网络）**：`wifi.deauth` 去认证、`wifi.beacon` Beacon 泛洪、`evilportal` 钓鱼门户（DNS 劫持 + 登录页捕获）、`wifi.eapol` 握手抓包（M1–M4 识别）、`detect.deauth` 去认证检测、`wifi.monitor` 全帧计数、`ble.spam` BLE 广播刷屏；WebUI 新增「攻击」标签（授权勾选 + 目标下拉 + 7 张紧凑卡片）；默认最大性能（Wi-Fi 关闭省电、发射功率 20 dBm、CPU 240 MHz）；**v0.4.0 新增桌面串口控制软件**（`tools/desktop/chimera_ctl.py`，Windows/Linux/macOS 通用 Tkinter GUI，单文件零第三方依赖；串口 CLI 新增 `info` / `monitor.stat` 事件；设备 WebUI 自带 `/download` 下发该工具，因 ESP32-C5 只有 USB Serial/JTAG、无 USB OTG，无法枚举成只读 U 盘）；**v0.5.0 新增**：串口 CLI `get / set / reset / reboot` 设置管理 + 桌面软件「设置」页、全帧监听 PCAP 环形抓包（WebUI `/api/pcap` + 下载按钮，Wireshark 直接打开）；**v0.6.0 新增**：板载 LED 状态指示（GPIO27，DevKitC-1 WS2812 RGB / XIAO 单色灯可切换）+ 串口 `led auto|off|on|r g b` 命令 + 桌面软件快捷 LED 按钮；**v0.7.0 新增**：`wifi.probeflood`（Probe 泛洪）、`wifi.authflood`（Auth 帧泛洪）两个主动工具，攻击页按「Wi-Fi 主动攻击 / Wi-Fi 监听与检测 / 蓝牙（BLE）攻击」三类分组（CLI `tools` 也按类别分组），新增 6 项 NVS 设置（`deauth_burst/deauth_interval_ms/deauth_reason/beacon_interval_ms/ble_spam_ms/led_bright`，共 19 项），优化热点切换逻辑（AP 配置未变时只切回 band/信道，扫描结束恢复 AP 设置信道；WebUI 保存 AP 设置后空闲时立即生效），性能默认调到 -O2 + 1000Hz tick + 加大 AMPDU BA 窗口。**v0.8.0 新增 BLE 扩展攻击包**：`ble.spam` 模式扩展到 0–6（新增 5 AirTag/FindMy 风格、6 随机设备名广播），新增 `ble.ibeacon`（iBeacon 泛洪）、`ble.eddystone`（Eddystone-URL 泛洪）、`ble.connectflood`（可连接广播风暴，连接即断开）；WebUI 攻击页 BLE 分类下新增 3 张卡片（含连接事件计数），桌面软件 1.4.0 同步新增卡片，`sdkconfig.defaults` 固定 `CONFIG_BT_NIMBLE_ROLE_PERIPHERAL=y`。**v0.9.0 新增**：`wifi.spectrum` 2.4GHz 13 信道频谱分析 + WebUI 频谱柱状图、`ble.jammer`、桌面软件 1.6.0；实机上板修复 boot loop（工具表 16→32）、串口 CLI 的 VFS 非阻塞退出、扫描后 SoftAP 丢失、结果 JSON 数组未闭合四个问题。**v0.10.0 攻击实现优化**：Wi-Fi 洪泛工具改用绝对时间固定节拍发送（无累积漂移/不追发积压帧）、本地批量统计 + 临界区提交、修复 stop/start 生命周期竞争与同 owner 重复 claim 误释放射频锁；Beacon 改用 24 槽位伪 AP 池（每个 BSSID/SSID 连发 16 帧再换身份）；BLE connectflood 等 DISCONNECT 回调后再播、BLE drop 等待 CONNECT 回调并用 active 标志判断连接（修复 conn_handle=0 不断开的 bug）；Evil Portal 显式设置 AP 信道、失败时恢复热点并回收射频锁。详见 `docs/USAGE.md` 4.4.4。**v0.11.0/v0.11.1 实机迭代**：上板实测确认 C5 官方驱动拒绝原始 Deauth/Auth 帧（新增快速失败与 `EVT:*.stat` 统计事件）；CI 构建前用 `tools/patch_c5_tx.py` 对 SDK 的 `libnet80211.a` 打 2 字节补丁后，Deauth 2.4G 2s 发送 400/0 失败、5G 1s 200/0；Authflood 部分可用（2s 63 成功/337 失败，`ESP_ERR_NO_MEM`）；Beacon 2s@20ms 100、Probe 2s@10ms 200；BLE 全部计数正常；修复 `ble.drop` 超时（2s 任务 2.38s）；桌面 1.6.1 处理 `error` 状态。详见 `docs/USAGE.md` 4.4.5。**v0.12.0 按键/开机扫描**：实机探测确认本板可编程按键只有 BOOT（GPIO28，低电平有效；另一个是 RESET/CHIP_EN 只能重启）。按 BOOT 一次开/关不限时 Beacon 假 Wi-Fi（随机 SSID，信道优先取上次扫描最强 2.4GHz AP 的信道，否则 ap_channel）；`boot_scan` 设置（默认开，可在 WebUI「设置 → 开机与按键」或 `set boot_scan 0/1` 关闭）让开机约 1.8s 后自动依次扫描 Wi-Fi(2.4G+5G) 与 BLE。v0.12.0 已刷 COM5 实测：自动扫描 57/65 个 AP + BLE 完成；BOOT 按下→beacon started（1s 21 帧/2s 42 帧），6s 后再按→123 帧后 cancelled；`boot_scan 0` + 重启不扫描。Authflood NO_MEM 退避实测 2s 62 成功/57 失败（原 63/337）。详见 `docs/USAGE.md` 4.4.6。**v0.12.2-c5auth**：Authflood 的 STA 接口试验无收益已回退；新发现 Authflood 触发 NO_MEM 后会让紧接的 Deauth 变成 21/179（等 3s 恢复 200/0），v0.12.2 在释放射频前加最多 3s NO_MEM 冷却，实测 Authflood 2s（耗时 4.98s）结束后立刻 Deauth 1s = 200 sent / 0 failed。详见 `docs/USAGE.md` 4.4.7。**v0.13.0/v0.13.1 热保护**：新增芯片内置温度传感器（sysmon 每秒采样，`/api/sysinfo` 含 `temp_ok/temp_c`，WebUI 顶栏温度 pill）；deauth/authflood/beacon/probeflood 轮次中调用 `sysmon_thermal_guard()`：≥80°C 间隔 ×4 降速、≥90°C 安全中止（`EVT:<tool>.thermal`，state=cancelled），带滞回；实机 v0.13.1 传感器 ready、读数 32.1°C、10s Deauth 2000 帧 0 失败（室温未触发降速）。参考 [tamvt-dev/esp32-c5-wifi-toolkit](https://github.com/tamvt-dev/esp32-c5-wifi-toolkit) 的热降频思路，仍保留 2 字节最小补丁不采用其全放行补丁。**v0.13.2**：热保护扩展到 BLE 广播（spam/ibeacon/eddystone/connectflood/jammer；`ble.drop` 未接入），实机已刷 v0.13.3-thermal、传感器 ready（32.1°C）；v0.13.3 新增串口 `temp` 命令（`TEMP:{ok,temp_c,state}`）；40s 连续 Deauth 压测 8000 帧 0 失败（约 200 帧/秒），温度 32.1→33.1°C 全程未触发降速；v0.13.4 起 `ble.drop` 也接入热保护（全部主动工具覆盖）。详见 `docs/USAGE.md` 4.4.8。**v0.14.0-authopt**：Authflood burst/interval 实机 sweep（2s 成功上限约 70 与 burst 无关；burst=4 失败 55 → burst=1 失败 15），Authflood 固定每轮 1 帧（`deauth_burst` 只影响 Deauth）；实机 Authflood 2s `67/15`、任务 5.04s（含冷却），前后 Deauth 1s 均 200/0；v0.14.1 把冷却状态暴露到 `/api/attack/status`（`cooling`）、`EVT:authflood.cooling` 与 WebUI 状态（冷却中…），实机验证 3.0s 冷却后 Deauth 仍 200/0。详见 `docs/USAGE.md` 4.4.9。**v0.15.0-thermalcfg**：热保护阈值可配置（`thr_c` 20–100 默认 80、`stp_c` 21–110 默认 90；CLI/`/api/settings`/WebUI），用低阈值实机验证 THROTTLE（31/110 → Deauth 2s 仅 100 帧、约 50 帧/秒）与 STOP（20/21 → 0 帧、`EVT:deauth.thermal`、cancelled）；已恢复默认 80/90；扩展验证 THROTTLE 下 authflood 2s 25 帧（正常 65–70）、ble.spam 5（正常 20）、ble.jammer 25（正常约 90），STOP 下 authflood/ble.spam 0 帧并 cancelled；其余 BLE 工具（iBeacon/Eddystone/connectflood/drop）也在 THROTTLE（5 帧/2s 等）与 STOP（0 帧 cancelled）下实机验证，10 个主动工具的热降速/中止路径已全部覆盖。详见 `docs/USAGE.md` 4.4.10。**v0.15.1-webui**：修复 stp_c 粘性 customValidity 导致设置表单改正数值后仍无法提交；settings POST body 512→1024；补全 EN/JA 热保护说明；WebUI 静态审计全过（CI run `53000110608` success；因 COM5 消失尚未刷入，板上仍 v0.15.0）。v0.15.2 另修复 WebUI/CLI 信道参数 uint8 截断（292→36 被误接受）与温度 pill 颜色跟随可配置阈值；CI run `53001309931` success；因 COM5 未恢复，v0.15.1/v0.15.2 尚未刷入（板上仍 v0.15.0）。已用 Headless Edge + 本地 mock API 真实浏览器校验：字段回填、85°C 温度色、stp_c 校验消息→改正清空→POST、Authflood 冷却显示均通过，JS 异常 0。详见 `docs/USAGE.md` 4.4.11。

## 设计一句话

不拼源码，拼设计：**ESP-IDF 原生底座**（学 GhostESP）+ **可裁剪 Tool 插件**（学 Bruce / Marauder）+ **统一命令总线与多前端**（学 GhostESP / Biscuit）+ **离线手持与检测优先**（学 nRFBox PRO）+ **流式低内存 Wardrive / Fox Hunt**（学 Warwalker）。

- 架构设计：[`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md)
- 使用说明：[`docs/USAGE.md`](docs/USAGE.md)（编译烧录、WebUI、串口 CLI、API）
- 里程碑计划：[`docs/ROADMAP.md`](docs/ROADMAP.md)
- 接手/交接说明：[`docs/HANDOFF.md`](docs/HANDOFF.md)（本地 AI Agent 从这里开始）
- 常见问题：[`docs/FAQ.md`](docs/FAQ.md)（USB 网卡 / USB 键盘 / 持久化存储）
- 示例板级配置：[`boards/xiao_esp32c5.json`](boards/xiao_esp32c5.json)

## 目录结构

```
chimera-c5/
├── CMakeLists.txt
├── sdkconfig.defaults
├── partitions.csv
├── boards/
│   └── xiao_esp32c5.json          # 板级 Profile 示例（Seeed XIAO ESP32-C5）
├── tools/
│   └── desktop/                   # 桌面串口控制软件（Windows .exe / Linux ELF，Tkinter GUI）
│       ├── chimera_ctl.py         # 单文件 GUI（仅标准库，自带串口层）
│       ├── build_windows.bat      # Windows 一键 PyInstaller 打包 exe
│       ├── build_linux.sh         # Linux 一键 PyInstaller 打包 ELF
│       └── README.txt             # 使用 / 打包 / 为什么 C5 不能当 U 盘
├── docs/
│   ├── ARCHITECTURE.md            # 架构设计（含上游项目优点对照）
│   ├── USAGE.md                   # 使用说明（WebUI / 串口 CLI / API）
│   ├── ROADMAP.md                 # M0–M5 路线图
│   └── FAQ.md                     # 常见问题（USB 网卡 / 键盘 / 持久化）
├── components/
│   ├── chimera_core/              # 命令总线 + Tool 注册表（核心）
│   │   ├── cmd_bus.c
│   │   ├── tool_registry.c
│   │   └── include/
│   │       ├── chimera_cmd.h
│   │       └── chimera_tool.h
│   ├── chimera_settings/          # NVS 持久化设置（AP / 扫描 / BLE / 界面语言与刷新，13 个键）
│   ├── radio_core/                # 双频射频核心（esp_wifi 初始化 + band 切换 + SoftAP）
│   ├── mod_scan/                  # wifi.scan 双频扫描（2.4G / 5G 两轮 + 结果缓存）
│   ├── mod_ble_scan/              # ble.scan BLE 被动扫描（NimBLE）
│   ├── mod_deauth/                # wifi.deauth 去认证（主动，需 --authorized）
│   ├── mod_beacon/                # wifi.beacon Beacon 泛洪（主动）
│   ├── mod_evilportal/            # evilportal 钓鱼门户（开放 AP + DNS 劫持 + 凭据捕获）
│   ├── mod_monitor/               # wifi.eapol / detect.deauth / wifi.monitor 被动监听三件套
│   ├── mod_ble_spam/              # ble.spam BLE 广播刷屏（Apple/Android/Samsung/Windows/AirTag/随机名，mode 0-6）
│   ├── mod_ble_extra/             # ble.ibeacon / ble.eddystone / ble.connectflood（v0.8.0）
│   ├── sysmon/                    # CPU / 内存 / 运行时间监控（1s 采样，供 WebUI 顶栏）
│   └── webui/                     # 全能 WebUI（SoftAP + esp_http_server + 内嵌页面 + i18n zh/en/ja）
└── main/
    └── chimera_main.c             # 入口：初始化 NVS → 注册工具 → 启动 WebUI → 串口命令循环
```

## 快速开始（Linux / macOS）

```bash
# 1. 安装 ESP-IDF v5.5.4（含 ESP32-C5 支持）
mkdir -p ~/esp && cd ~/esp
git clone -b v5.5.4 --recursive https://github.com/espressif/esp-idf.git
cd esp-idf && ./install.sh esp32c5
. ./export.sh

# 2. 构建
cd /path/to/chimera-c5
idf.py set-target esp32c5
idf.py build

# 3. 烧录并打开串口
idf.py -p /dev/ttyACM0 flash monitor
```

> 不想本地装 ESP-IDF：推送到 `main` 后 GitHub Actions `firmware-builds`（`.github/workflows/firmware.yml`）会自动用 `espressif/idf:v5.5.4` 构建并上传 artifact `chimera-c5-firmware`（`chimera-c5.bin` / `merged-chimera-c5.bin` / `sha256sums.txt`）。`merged-chimera-c5.bin` 已含 bootloader + 分区表 + app，可一键刷：`python -m esptool --chip esp32c5 -p <PORT> write_flash 0x0 merged-chimera-c5.bin`。

启动后串口（USB Serial/JTAG，115200）应出现 `ChimeraC5 command bus ready.`，可输入：

```
help
tools
run wifi.scan
run ble.scan
```

同时设备会开一个 WebUI 热点 `ChimeraC5-XXXX`（默认密码 `chimera1234`），手机/电脑连上后打开 `http://192.168.4.1/` 即可在网页里扫描 Wi-Fi（2.4G+5G）和 BLE 设备、搜索筛选排序、查看顶部实时 CPU/内存占用、在「攻击」标签使用全部测试/监听工具（需勾选授权确认）、修改并持久化全部设置、切换中文/English/日本語。完整说明见 [`docs/USAGE.md`](docs/USAGE.md)。

桌面端也可以不连 Wi-Fi 热点，直接用 USB 线（串口 115200）控制：**直接下载现成的 [GitHub Release v0.4.0-desktop](https://github.com/KotobaWakusei/ChimeraC5/releases/tag/v0.4.0-desktop) 附件**——Windows 双击 `ChimeraC5-Control.exe`（无需 Python），Linux `chmod +x chimera-ctl-linux-x86_64 && ./chimera-ctl-linux-x86_64`；也可连设备热点后打开 `http://192.168.4.1/download` 下载 `chimera_ctl.py` 源码（Windows 还可用 `tools/desktop/build_windows.bat` 自行打包）。详见 [`docs/USAGE.md`](docs/USAGE.md) 第 4.5 节。

`run wifi.scan` 会依次扫描 2.4G 与 5G（各 1~3 秒），输出形如：

```
EVT:wifi.scan.band:{"band":"2.4g","count":12}
EVT:wifi.scan.ap:{"band":"2.4g","ch":6,"bssid":"aa:bb:cc:dd:ee:ff","ssid":"lab-ap","rssi":-58,"auth":"wpa2"}
...
EVT:wifi.scan.band:{"band":"5g","count":7}
EVT:wifi.scan.ap:{"band":"5g","ch":36,"bssid":"11:22:33:44:55:66","ssid":"lab-ap-5g","rssi":-63,"auth":"wpa3"}
EVT:task.state:{"tool":"wifi.scan","state":"done"}
```

## 合规声明

本项目是无线安全**研究与测试**工具，只能用于你拥有或已获书面授权的网络与设备。未经授权对他人网络进行解除认证、干扰或伪造接入点，在中国违反《网络安全法》《无线电管理条例》，情节严重可追究刑事责任。主动测试类工具在代码里被 `CHIMERA_CAP_ACTIVE` 标记，必须显式传入 `--authorized` 才会执行。

## 许可证

AGPL-3.0（与上游 GhostESP 的 GPL-3.0、Bruce 的 AGPL-3.0 兼容；Marauder/nRFBox 的 MIT、Warwalker 的 0BSD 可并入）。完整条款见 <https://www.gnu.org/licenses/agpl-3.0.txt>。
