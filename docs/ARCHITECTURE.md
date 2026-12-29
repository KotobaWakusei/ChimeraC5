# ChimeraC5 架构设计（v0.1）

> 信息截至：2026-12-29。状态：设计稿 + M0 工程骨架（代码未编译验证）。

## 1. 目标

用一套 ESP-IDF 原生固件把六个上游项目的长处集中到 ESP32-C5 上：

| 上游项目 | 我们想留下的东西 |
|---|---|
| ESP32 Marauder | 广泛的板型/硬件矩阵、Web Flasher、成熟发布流程 |
| GhostESP | ESP-IDF 原生底座、统一命令集、PCAP/hc22000/WiGLE 抓包与设备端分析、GhostLink 双机、原生 App 生态 |
| nRFBox PRO | 手持离线体验、多射频外设、Deauth Detect / Packet Monitor 等检测能力 |
| Biscuit | 无屏 Dongle + 手机 BLE App、CMD/RSP/STATUS/DATA 命令协议、双 MCU 分工与 Node 卫星组网 |
| Bruce | 全协议工具箱（SubGHz / NFC / IR / BadUSB）、WebUI、脚本化 |
| Warwalker | 极省内存的流式 Wardrive（WiGLE CSV）、GPS、Fox Hunt 寻源 |

**非目标**：不追求"把全部功能塞进同一份 ESP32-C5 固件"。受 384 KB SRAM 限制，**按板裁剪编译**是硬约束。

## 2. 必须先承认的五个冲突

### 2.1 框架冲突：Arduino vs ESP-IDF

- Marauder、Bruce 基于 Arduino；GhostESP 基于 ESP-IDF 原生 C。
- ESP32-C5 的新特性（双频 5 GHz、802.15.4、`esp_wifi_set_protocols()` 等）在 ESP-IDF 上最先可用。
- **结论**：底座选 **ESP-IDF ≥ 5.5**（示例板与 `sdkconfig.defaults` 按 v5.5.4 写）。Marauder / Bruce 的功能逻辑按设计重写，不直接搬代码。

### 2.2 许可证冲突

| 项目 | 许可 |
|---|---|
| ESP32 Marauder | MIT |
| GhostESP | GPL-3.0 |
| Bruce | AGPL-3.0 |
| nRFBox | MIT |
| Warwalker | 0BSD |
| Biscuit | 固件闭源，仅公开文档与命令协议 |

- 同时借鉴 GhostESP（GPL-3.0）与 Bruce（AGPL-3.0）的代码 → 整体必须以 **AGPL-3.0** 发布。
- 想保留 MIT 就必须 clean-room 重写、不复制 GPL/AGPL 代码，成本高，不推荐。
- Biscuit 只能借鉴协议设计（CMD/RSP/STATUS/DATA），不能复制代码。

### 2.3 单射频冲突

- ESP32-C5：**单核** HP RISC-V（≤240 MHz）+ LP 核；**1T1R 单 Wi-Fi 射频**；Wi-Fi / BLE / 802.15.4 **分时共存**。
- 同一时刻只能在一根信道做一件事：单机做不到"Deauth 的同时抓包"（Biscuit Pro 靠双 MCU 实现）。
- **结论**：单机做时分调度；需要真并发 → 双机 Link（§4.4）。

### 2.4 资源冲突

- HP SRAM 384 KB + LP SRAM 16 KB，ROM 320 KB；PSRAM 仅部分模组/板子带。
- LVGL 全图形 UI、抓包缓冲、多协议栈都很吃内存。
- **结论**：模块按板编译裁剪；抓包 / wardrive 数据流式落 SD，RAM 不随结果数量增长。

### 2.5 前端形态冲突

- 屏幕菜单（Marauder / nRFBox）、LVGL + CLI + WebUI（GhostESP）、无屏 BLE App（Biscuit）、终端 TUI（M5SHARK）。
- **结论**：核心只暴露统一命令总线；前端全部做薄层适配器，可按板多选。

## 3. 总体架构

```
┌──────────────────────────────────────────────────────────────────────────┐
│ 前端层 Frontends（按板裁剪，可多选）                                        │
│  串口 CLI │ 终端 TUI │ 屏幕菜单(LCD/按键) │ WebUI │ 手机 BLE App │          │
│  Flipper App │ 串口 JSON-RPC │ MCP(AI 控制) │ 双机 Link 对端               │
├──────────────────────────────────────────────────────────────────────────┤
│ 统一命令总线 CmdBus（纯文本命令 + 事件流）                                  │
│   cmd <tool> <action> [k=v ...]   →  RSP:OK / RSP:ERR                     │
│   EVT:<topic>:<json>              ←  异步事件（扫描结果、任务状态…）         │
├──────────────────────────────────────────────────────────────────────────┤
│ 核心服务 Core                                                              │
│  Tool 注册表 │ 任务调度器 + 射频占用锁 │ 事件总线 │ 流式存储 │ NVS 配置     │
│  板级 Profile 加载 │ 合规闸门(CHIMERA_CAP_ACTIVE → --authorized)            │
├──────────────────────────────────────────────────────────────────────────┤
│ 模块层 Tools（统一 struct chimera_tool，Kconfig 选择编入）                  │
│  wifi.scan │ wifi.deauth │ wifi.beacon │ evilportal │ pcap │ eapol         │
│  ble.scan / spoof │ rf.nrf24 │ rf.cc1101 │ nfc │ ir │ badusb               │
│  wardrive(GPS) │ foxhunt │ detect.deauth │ detect.rogue │ packet-monitor   │
├──────────────────────────────────────────────────────────────────────────┤
│ 射频核心 Radio Core                                                        │
│  802.11 帧引擎 │ 双频信道调度器(2.4G/5G 时隙, DFS 规避) │ NimBLE            │
│  802.15.4 │ 外设总线(I2C/SPI 自动探测: NRF24/CC1101/PN532/IR/GPS)          │
├──────────────────────────────────────────────────────────────────────────┤
│ 平台层 ESP-IDF ≥ 5.5（esp32c5：Wi-Fi 6 双频 1T1R、BLE 5、802.15.4）        │
└──────────────────────────────────────────────────────────────────────────┘
```

## 4. 核心机制

### 4.1 命令总线 CmdBus

所有前端只做"把输入变成一行命令、把输出/事件画到界面上"：

```
> tools
wifi.scan         cat=0  caps=0x03  双频 AP 扫描（2.4GHz + 5GHz）

> run wifi.scan
EVT:wifi.scan.ap:{"band":"2.4g","ch":6,"bssid":"aa:bb:cc:dd:ee:ff","ssid":"lab-ap","rssi":-58}
EVT:wifi.scan.ap:{"band":"5g","ch":36,"bssid":"11:22:33:44:55:66","ssid":"lab-ap-5g","rssi":-63}
EVT:task.state:{"tool":"wifi.scan","state":"done"}

> run wifi.deauth bssid=aa:bb:cc:dd:ee:ff ch=36 band=5g
refused: 'wifi.deauth' 属于主动测试类工具，仅可用于你拥有或已获书面授权的网络。
```

- 命令：`cmd <tool> <action> [k=v ...]`，兼容 Biscuit 的 `CMD:attack:type=...` 风格（M4 加 BLE 时做一层转义即可）。
- 应答：`RSP:<id>:OK` / `RSP:<id>:ERR:<reason>`（只有"已受理"，真实状态看事件）。
- 事件：`EVT:<topic>:<json>`，所有前端订阅同一份事件流。
- 代码落地：`components/chimera_core/cmd_bus.c` 已实现 `help / tools / run / stop / status` 与授权闸门。

### 4.2 Tool 插件 ABI

```c
typedef struct chimera_tool {
    const char *name;          // "wifi.scan"
    const char *summary;
    chimera_cat_t category;
    uint32_t caps;             // CHIMERA_CAP_*，含 ACTIVE
    esp_err_t (*init)(void);
    esp_err_t (*run)(int argc, char **argv);   // 非阻塞启动
    esp_err_t (*stop)(void);
    esp_err_t (*status)(char *out, size_t out_len);
    void (*deinit)(void);
} chimera_tool_t;
```

- 工具通过 `chimera_tool_register()` 注册（`components/chimera_core/tool_registry.c`）。
- `CHIMERA_CAP_ACTIVE` 的工具自动被授权闸门拦截。
- 编译裁剪：M1 起每个模块对应一个 Kconfig 开关；`boards/*.json` 的 `modules` 列表只是声明，最终以编译进去的为准。
- 外设模块（NRF24 / CC1101 / NFC / IR）在 `init()` 里探测外设是否在线，不在线就返回 `ESP_ERR_NOT_FOUND`，不阻塞启动。

### 4.3 双频信道调度器

- C5 只有一根射频：维护一个"当前射频占用任务"锁。`wifi.scan` 这类扫描任务按 `band → channel 列表 → dwell 时间` 轮转；`wifi.deauth` 这类主动任务锁定目标信道，期间拒绝其他射频任务并打印原因。
- 5 GHz 信道表按地区法规裁剪，DFS 信道默认标记并在扫描里跳过（M1 实现）。
- ESP-IDF 5.5 的实际限制：`WIFI_BAND_MODE_AUTO`（2.4G + 5G）下 `esp_wifi_scan_get_ap_records()` 返回 `ESP_ERR_NOT_SUPPORTED`。因此 `mod_scan` 按 **2.4G-only 扫描 → 5G-only 扫描** 分两轮执行（`esp_wifi_set_band_mode()` 切换）。
- 需要"一边主动测试一边抓包"→ 用双机 Link，而非在单机上硬挤。

### 4.4 双机 Link（manager / node）

借鉴 GhostESP GhostLink 与 Biscuit Manager/Node：

- 物理层：UART（115200）或 ESP-NOW；上层复用 CmdBus 文本协议。
- `role=manager`：拥有前端，可没有射频；`role=node`：只编译 `radio_core` + 工具，无 UI，上报事件。
- 帧格式：

```
REQ id=7 tool=wifi.scan action=start args=band=5g,ch=36
RSP id=7 status=OK
EVT id=7 topic=wifi.scan.ap payload={"band":"5g","ch":36,...}
```

- 典型用途：split-channel wardriving（一机扫 2.4G、一机扫 5G）；一边抓包一边做主动测试。
- 一个 manager 最多挂 6 个 node（先到先得，M4 实现）。

### 4.5 流式存储（恒定 RAM）

- 格式：PCAP（DLT 127 + radiotap：每帧 RSSI / 信道 / 速率）、hc22000（WPA 握手，hashcat 可直接读）、WiGLE CSV（Wi-Fi / BLE 两种行）、GPX（轨迹 / POI）。
- 去重：定长哈希表（放进 PSRAM 或 SD 上的固定大小文件），不全部放在 RAM 里；每条记录写一条、flush 一条，内存占用与发现网络数量无关（Warwalker 思路）。
- 文件名：`/sdcard/chimera/wd_<yyyymmdd>_<hhmmss>.csv` 等。

### 4.6 板级 Profile 与构建矩阵

- `boards/*.json` 描述：芯片、Flash/PSRAM、频段能力、屏幕、存储、GPS、按键、蜂鸣器、预置模块。
- 现有示例：`boards/xiao_esp32c5.json`（Seeed XIAO ESP32-C5 + SSD1306 + ATGM336H + microSD + 蜂鸣器，对应 Warwalker 的硬件组合）。
- CI（M5）：GitHub Actions 按 board profile 矩阵 `idf.py build`，产物 `chimera-c5-<board>.bin` + `merged.bin`，配 Web Flasher。

### 4.7 合规闸门

- 首次启动打印法律提示（仅限自有或书面授权网络）。
- 主动类工具（`CHIMERA_CAP_ACTIVE`）必须带 `--authorized` 才会运行；后续可加 NVS 白名单（SSID/BSSID 匹配）。
- 所有主动操作写本地日志（SD `/sdcard/chimera/audit.log`，M3 实现）。

## 5. 决策记录

| 编号 | 决策 | 理由 |
|---|---|---|
| A1 | 底座 ESP-IDF ≥ 5.5，以 C 为主 | C5 新特性最先落地；GhostESP 已验证路线 |
| A2 | 整体许可证 AGPL-3.0 | 兼容 Bruce AGPL / GhostESP GPL；MIT、0BSD 可并入 |
| A3 | 命令总线为内核唯一接口 | 多前端一致（GhostESP / Biscuit 路线） |
| A4 | 模块编译裁剪（Kconfig + board profile） | 384 KB SRAM 硬约束 |
| A5 | 双机 Link 解决并发，而非改硬件 | 复刻 Biscuit Pro 双 MCU / GhostLink 的成熟思路 |
| A6 | 脚本化延后到 M5 再定 Lua 或 JS | GhostESP 用 Lua、Bruce 用 JS，现阶段不引入 |
| A7 | 前端优先级：CLI → TUI → LCD → WebUI → BLE App | 开发调试成本最低优先 |

## 6. 目录结构

```
chimera-c5/
├── CMakeLists.txt / sdkconfig.defaults / partitions.csv
├── boards/xiao_esp32c5.json
├── docs/{ARCHITECTURE.md, ROADMAP.md}
├── components/
│   ├── chimera_core/     # CmdBus + Tool 注册表（已写）
│   ├── radio_core/       # 双频射频核心（桩）
│   └── mod_scan/         # wifi.scan 工具（桩）
└── main/chimera_main.c   # 入口
```

## 7. 参考链接（信息截至 2026-12-29）

- ESP32 Marauder：<https://github.com/justcallmekoko/ESP32Marauder>（MIT；C5 机型含 C5 Wardriver、C5 LowKey）
- GhostESP：<https://github.com/GhostESP-Revival/GhostESP>（GPL-3.0；ESP-IDF 原生；文档 <https://docs.ghostesp.net>）
- Bruce：<https://github.com/BruceDevices/firmware>（AGPL-3.0；<https://bruce.computer>）
- nRFBox：<https://github.com/cifertech/nRFBox>（MIT）
- Biscuit：<https://codehedge.github.io/Biscuit-Wiki/>（固件闭源，协议文档公开）
- Warwalker：<https://gitlab.com/acidvegas/warwalker>（0BSD）
- ESP32-C5 规格书：<https://documentation.espressif.com/esp32-c5_datasheet_cn.pdf>
- ESP-IDF ESP32-C5 Wi-Fi 指南：<https://docs.espressif.com/projects/esp-idf/en/release-v6.0/esp32c5/api-guides/wifi-driver/overview.html>
