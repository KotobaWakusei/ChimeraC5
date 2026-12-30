ChimeraC5 Control —— 桌面串口控制工具（Windows / Linux / macOS）
================================================================

一、这是什么
  chimera_ctl.py 是给 ChimeraC5（ESP32-C5 固件）用的串口 GUI 上位机：
  - 自动检测串口（USB Serial/JTAG，115200 8N1），发 `info` 验证设备
  - 设备概览（名称 / 版本 / 芯片 / 空闲堆 / 运行时间，每 5s 刷新）
  - Wi-Fi 2.4G/5G 扫描结果表格、BLE 扫描结果表格
  - 攻击 / 监听面板：Deauth、Beacon 泛洪、Evil Portal、EAPOL 抓包、
    Deauth 检测、全帧监听、BLE 广播刷屏（模式 0–6：含 AirTag/FindMy、随机设备名）、
    iBeacon 泛洪、Eddystone-URL 泛洪、BLE 连接风暴、蓝牙连接打断、Probe 泛洪、Auth 泛洪
  - 设置：串口 get/set/reset/reboot 读写 NVS 设置（热点 / 扫描 / BLE / 界面），与 WebUI 设置页同字段
  - 终端日志 + 任意 CLI 命令（help / tools / info / get / set / reset / reboot / run / stop / status）
  - 只依赖 Python 标准库（tkinter + 自带串口层），不需要 pyserial

  仅限你拥有或已获书面授权的网络与设备；主动工具必须勾选“授权确认”，
  命令会自动追加 --authorized。

二、怎么运行
  Windows：
    - 双击 ChimeraC5-Control.exe（已打包好的单文件程序，无需安装 Python）
    - 或者：安装 Python 3（官方安装包自带 tkinter）后运行  python chimera_ctl.py
  Linux：
    - ./chimera-ctl（已打包好的单文件程序）
    - 或者：sudo apt install python3-tk && python3 chimera_ctl.py
    - 串口权限：把用户加入 dialout 组（sudo usermod -aG dialout $USER 后重新登录）
  macOS：
    - python3 chimera_ctl.py（系统自带 Python 可能没有 tkinter，建议 brew install python-tk）

  使用步骤：
    1) USB 线连设备（USB Serial/JTAG 口），打开程序，点“自动检测”或手动选串口
    2) 点“连接”（程序自动发 info，可看到设备版本）
    3) 「Wi-Fi 扫描」开始扫描；「攻击 / 监听」选目标、勾选授权、启动工具
    4) 「设置」页可读取/修改/恢复默认/重启设备（热点项重启后生效）
    5) 所有原始输出都在「终端 / 日志」里
  WebUI 的「攻击」页全帧监听卡片新增「下载 PCAP（Wireshark）」：GET /api/pcap 返回最近 64 帧
  （每帧最多 240 字节，链路类型 105 IEEE 802.11），可直接用 Wireshark 打开。

三、命令行辅助
  python3 chimera_ctl.py --probe          列出串口并探测哪些是 ChimeraC5
  python3 chimera_ctl.py --info /dev/ttyACM0    只发 info 并打印返回（调试用）

四、自己打包 exe / Linux 可执行文件
  Windows：
    build_windows.bat   （需要 Windows + Python 3 + 能联网装 PyInstaller）
    产物：dist\ChimeraC5-Control.exe
  Linux：
    ./build_linux.sh    （需要 python3 + python3-tk + pip）
    产物：dist/chimera-ctl
  也可以推送到 GitHub 后，在 Actions 里下载 “desktop-builds” 里的
  ChimeraC5-Control-windows.zip / chimera-ctl-linux.zip。

五、为什么插上电脑不显示“只读存储设备”
  ESP32-C5 片上只有 USB Serial/JTAG 控制器（固定功能：USB 串口 + JTAG），
  没有 USB OTG、没有 TinyUSB Device 协议栈，硬件上无法枚举成 USB 大容量存储（U 盘/MSC）。
  ESP-IDF v5.5.4 的 soc_caps 里 ESP32-C5 只有 SOC_USB_SERIAL_JTAG_SUPPORTED，
  没有 SOC_USB_OTG_SUPPORTED。因此“插上显示只读 U 盘并内含控制软件”在 C5 上做不到。

  替代方案（已实现）：
    * 设备 WebUI 自带控制软件下载：连接设备热点 ChimeraC5-XXXX 后访问
      http://192.168.4.1/download  （或 /download/chimera_ctl.py）
    * 串口就是控制通道：本程序通过 USB Serial/JTAG 直接控制设备，即插即用。

六、许可
  AGPL-3.0（与 ChimeraC5 仓库一致）。
