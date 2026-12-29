# ChimeraC5（奇美拉 C5）

> 面向 ESP32-C5 的模块化无线安全研究固件 —— 把 ESP32 Marauder、GhostESP、nRFBox PRO、Biscuit、Bruce、Warwalker 的长处整合进**同一套架构**。
>
> **当前状态：M0 骨架 + M1 核心（2026-12-29）**。已实现：命令总线、Tool 注册表、双频 `radio_core`（ESP-IDF 原生 `esp_wifi` 初始化 + 2.4G/5G band 切换）、`wifi.scan`（2.4G / 5G 分两轮扫描，输出 `EVT:wifi.scan.ap` 事件）。5 个源文件已用 ESP-IDF v5.5.4（esp32c5 工具链）交叉编译通过。

## 设计一句话

不拼源码，拼设计：**ESP-IDF 原生底座**（学 GhostESP）+ **可裁剪 Tool 插件**（学 Bruce / Marauder）+ **统一命令总线与多前端**（学 GhostESP / Biscuit）+ **离线手持与检测优先**（学 nRFBox PRO）+ **流式低内存 Wardrive / Fox Hunt**（学 Warwalker）。

- 架构设计：[`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md)
- 里程碑计划：[`docs/ROADMAP.md`](docs/ROADMAP.md)
- 常见问题：[`docs/FAQ.md`](docs/FAQ.md)（含"能否当 USB 无线网卡"）
- 示例板级配置：[`boards/xiao_esp32c5.json`](boards/xiao_esp32c5.json)

## 目录结构

```
chimera-c5/
├── CMakeLists.txt
├── sdkconfig.defaults
├── partitions.csv
├── boards/
│   └── xiao_esp32c5.json          # 板级 Profile 示例（Seeed XIAO ESP32-C5）
├── docs/
│   ├── ARCHITECTURE.md            # 架构设计（含上游项目优点对照）
│   ├── ROADMAP.md                 # M0–M5 路线图
│   └── FAQ.md                     # 常见问题（USB 网卡可行性等）
├── components/
│   ├── chimera_core/              # 命令总线 + Tool 注册表（核心）
│   │   ├── cmd_bus.c
│   │   ├── tool_registry.c
│   │   └── include/
│   │       ├── chimera_cmd.h
│   │       └── chimera_tool.h
│   ├── radio_core/                # 双频射频核心（esp_wifi 初始化 + band 切换）
│   └── mod_scan/                  # wifi.scan 双频扫描（2.4G / 5G 两轮）
└── main/
    └── chimera_main.c             # 入口：初始化 NVS → 注册工具 → 串口命令循环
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

启动后串口应出现 `ChimeraC5 command bus ready.`，可输入：

```
help
tools
run wifi.scan
```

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
