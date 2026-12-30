#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""ChimeraC5 Control — 桌面端串口控制工具（Windows / Linux / macOS 通用 GUI）

- 自动检测 / 手动选择 ESP32-C5 的 USB Serial/JTAG 串口（115200 8N1）
- 概览：`info` 返回的固件信息
- Wi-Fi 扫描表格（解析 EVT:wifi.scan.ap）、BLE 扫描表格（解析 EVT:ble.scan.dev）
- 攻击 / 监听面板：Deauth、Beacon 泛洪、Evil Portal、EAPOL 抓包、Deauth 检测、全帧监听、BLE 广播刷屏
  主动工具必须勾选“授权确认”才会启用启动按钮，命令自动追加 --authorized
- 终端日志 + 任意 CLI 命令

只依赖 Python 标准库（tkinter + 自带串口层：POSIX termios / Windows ctypes），不需要 pyserial。

仅限你拥有或已获书面授权的网络与设备；请遵守当地法律。
"""

import glob
import json
import os
import queue
import re
import sys
import threading
import time

APP_NAME = "ChimeraC5 Control"
APP_VER = "1.6.1"
BAUD = 115200

TOOL_LABEL = {
    "wifi.scan": "Wi-Fi 扫描",
    "ble.scan": "BLE 扫描",
    "wifi.deauth": "Deauth",
    "wifi.beacon": "Beacon 泛洪",
    "evilportal": "Evil Portal",
    "wifi.eapol": "EAPOL 抓包",
    "detect.deauth": "Deauth 检测",
    "wifi.monitor": "全帧监听",
    "ble.spam": "BLE 广播刷屏",
    "ble.ibeacon": "iBeacon 泛洪",
    "ble.eddystone": "Eddystone-URL 泛洪",
    "ble.connectflood": "BLE 连接风暴",
    "ble.drop": "蓝牙连接打断",
    "ble.jammer": "BLE 广播阻塞",
    "wifi.spectrum": "2.4GHz 频谱分析",
    "wifi.probeflood": "Probe 泛洪",
    "wifi.authflood": "Auth 泛洪",
}

ACTIVE_TOOLS = {"wifi.deauth", "wifi.beacon", "evilportal", "ble.spam",
                "ble.ibeacon", "ble.eddystone", "ble.connectflood", "ble.drop", "ble.jammer", "wifi.spectrum",
                "wifi.probeflood", "wifi.authflood"}

SETTING_KEYS = ("ap_ssid", "ap_pass", "ap_auth", "ap_channel", "ap_max_conn", "ap_hidden",
                "scan_active", "scan_show_hidden", "scan_min_ms", "scan_max_ms",
                "ble_scan_sec", "ui_lang", "ui_refresh_ms",
                "deauth_burst", "deauth_interval_ms", "deauth_reason",
                "beacon_interval_ms", "ble_spam_ms", "led_bright")
MAC_RE = re.compile(r"^[0-9a-f]{2}(:[0-9a-f]{2}){5}$")


# ======================================================================
# 串口层（无第三方依赖）
# ======================================================================

class SerialError(Exception):
    pass


def list_ports():
    """返回 [(device, desc), ...]"""
    ports = []
    if os.name == "nt":
        try:
            import winreg
            key = winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r"HARDWARE\DEVICEMAP\SERIALCOMM")
            vals = []
            i = 0
            while True:
                try:
                    name, value, _typ = winreg.EnumValue(key, i)
                except OSError:
                    break
                vals.append((value, name))
                i += 1
            winreg.CloseKey(key)

            def _com_num(item):
                m = re.search(r"(\d+)$", item[0])
                return int(m.group(1)) if m else 9999

            vals.sort(key=_com_num)
            ports.extend(vals)
        except OSError:
            pass
    else:
        for pat in ("/dev/ttyACM*", "/dev/ttyUSB*", "/dev/cu.usbmodem*", "/dev/cu.usbserial*"):
            for p in sorted(glob.glob(pat)):
                ports.append((p, os.path.basename(p)))
    return ports


if os.name == "nt":
    import ctypes
    from ctypes import wintypes

    _GENERIC_READ = 0x80000000
    _GENERIC_WRITE = 0x40000000
    _OPEN_EXISTING = 3
    _MAXDWORD = 0xFFFFFFFF
    _INVALID_HANDLE = wintypes.HANDLE(-1).value

    class _DCB(ctypes.Structure):
        _fields_ = [
            ("DCBlength", wintypes.DWORD),
            ("BaudRate", wintypes.DWORD),
            ("flags", wintypes.DWORD),
            ("wReserved", wintypes.WORD),
            ("XonLim", wintypes.WORD),
            ("XoffLim", wintypes.WORD),
            ("ByteSize", wintypes.BYTE),
            ("Parity", wintypes.BYTE),
            ("StopBits", wintypes.BYTE),
            ("XonChar", ctypes.c_char),
            ("XoffChar", ctypes.c_char),
            ("ErrorChar", ctypes.c_char),
            ("EofChar", ctypes.c_char),
            ("EvtChar", ctypes.c_char),
            ("wReserved1", wintypes.WORD),
        ]

    class _COMMTIMEOUTS(ctypes.Structure):
        _fields_ = [
            ("ReadIntervalTimeout", wintypes.DWORD),
            ("ReadTotalTimeoutMultiplier", wintypes.DWORD),
            ("ReadTotalTimeoutConstant", wintypes.DWORD),
            ("WriteTotalTimeoutMultiplier", wintypes.DWORD),
            ("WriteTotalTimeoutConstant", wintypes.DWORD),
        ]

    class WinSerial:
        """Windows 串口：kernel32 CreateFileW/DCB/ReadFile/WriteFile（ctypes，无 pyserial）。"""

        def __init__(self, port, baud=BAUD):
            self.k32 = ctypes.WinDLL("kernel32", use_last_error=True)
            k = self.k32
            k.CreateFileW.restype = wintypes.HANDLE
            k.CreateFileW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD,
                                      ctypes.c_void_p, wintypes.DWORD, wintypes.DWORD, wintypes.HANDLE]
            k.GetCommState.argtypes = [wintypes.HANDLE, ctypes.POINTER(_DCB)]
            k.GetCommState.restype = wintypes.BOOL
            k.SetCommState.argtypes = [wintypes.HANDLE, ctypes.POINTER(_DCB)]
            k.SetCommState.restype = wintypes.BOOL
            k.SetupComm.argtypes = [wintypes.HANDLE, wintypes.DWORD, wintypes.DWORD]
            k.SetupComm.restype = wintypes.BOOL
            k.SetCommTimeouts.argtypes = [wintypes.HANDLE, ctypes.POINTER(_COMMTIMEOUTS)]
            k.SetCommTimeouts.restype = wintypes.BOOL
            k.ReadFile.argtypes = [wintypes.HANDLE, ctypes.c_void_p, wintypes.HANDLE,
                                   ctypes.POINTER(wintypes.DWORD), ctypes.c_void_p]
            k.ReadFile.restype = wintypes.BOOL
            k.WriteFile.argtypes = [wintypes.HANDLE, ctypes.c_void_p, wintypes.DWORD,
                                    ctypes.POINTER(wintypes.DWORD), ctypes.c_void_p]
            k.WriteFile.restype = wintypes.BOOL
            k.CloseHandle.argtypes = [wintypes.HANDLE]
            k.PurgeComm.argtypes = [wintypes.HANDLE, wintypes.DWORD]

            h = k.CreateFileW("\\\\.\\" + port, _GENERIC_READ | _GENERIC_WRITE, 0, None,
                              _OPEN_EXISTING, 0, None)
            if not h or h == _INVALID_HANDLE:
                raise SerialError("无法打开 %s（WinError %d）" % (port, ctypes.get_last_error()))
            self.h = h
            try:
                dcb = _DCB()
                dcb.DCBlength = ctypes.sizeof(_DCB)
                if not k.GetCommState(h, ctypes.byref(dcb)):
                    raise SerialError("GetCommState 失败（WinError %d）" % ctypes.get_last_error())
                dcb.BaudRate = baud
                # fBinary=1 | fDtrControl=ENABLE(1<<4) | fRtsControl=ENABLE(1<<12)
                dcb.flags = 0x1011
                dcb.ByteSize = 8
                dcb.Parity = 0       # NOPARITY
                dcb.StopBits = 0     # ONESTOPBIT
                if not k.SetCommState(h, ctypes.byref(dcb)):
                    raise SerialError("SetCommState 失败（WinError %d）" % ctypes.get_last_error())
                k.SetupComm(h, 4096, 4096)
                to = _COMMTIMEOUTS(_MAXDWORD, 0, 50, 0, 500)
                if not k.SetCommTimeouts(h, ctypes.byref(to)):
                    raise SerialError("SetCommTimeouts 失败（WinError %d）" % ctypes.get_last_error())
                k.PurgeComm(h, 0x0008 | 0x0004)  # PURGE_TXCLEAR | PURGE_RXCLEAR
            except Exception:
                self.close()
                raise

        def read(self, n=4096, timeout=0.05):
            buf = ctypes.create_string_buffer(n)
            got = wintypes.DWORD(0)
            ok = self.k32.ReadFile(self.h, buf, n, ctypes.byref(got), None)
            if not ok:
                raise SerialError("ReadFile 失败（WinError %d）" % ctypes.get_last_error())
            if got.value == 0:
                return b""
            return buf.raw[:got.value]

        def write(self, data):
            total = 0
            while total < len(data):
                chunk = data[total:]
                buf = ctypes.create_string_buffer(chunk, len(chunk))
                sent = wintypes.DWORD(0)
                ok = self.k32.WriteFile(self.h, buf, len(chunk), ctypes.byref(sent), None)
                if not ok or sent.value == 0:
                    raise SerialError("WriteFile 失败（WinError %d）" % ctypes.get_last_error())
                total += sent.value
            return total

        def close(self):
            h = getattr(self, "h", None)
            if h and h != _INVALID_HANDLE:
                try:
                    self.k32.CloseHandle(h)
                except Exception:
                    pass
            self.h = None

    def open_serial(dev, baud=BAUD):
        return WinSerial(dev, baud)

else:
    import select
    import termios

    class PosixSerial:
        """Linux / macOS 串口：os.open + termios 原始模式 + select。"""

        def __init__(self, path, baud=BAUD):
            try:
                fd = os.open(path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
            except OSError as e:
                raise SerialError("无法打开 %s：%s" % (path, e))
            self.fd = fd
            try:
                attrs = termios.tcgetattr(fd)
                iflag, oflag, cflag, lflag, _ispeed, _ospeed, cc = attrs
                iflag &= ~(termios.IXON | termios.IXOFF | termios.IXANY | termios.INLCR |
                           termios.IGNCR | termios.ICRNL | termios.BRKINT | termios.PARMRK |
                           termios.ISTRIP | termios.INPCK)
                oflag &= ~termios.OPOST
                lflag &= ~(termios.ECHO | termios.ECHONL | termios.ICANON | termios.ISIG | termios.IEXTEN)
                cflag &= ~(termios.CSIZE | termios.PARENB | termios.CSTOPB | termios.CRTSCTS | termios.HUPCL)
                cflag |= termios.CS8 | termios.CREAD | termios.CLOCAL
                cc[termios.VMIN] = 0
                cc[termios.VTIME] = 0
                speed = getattr(termios, "B%d" % baud, termios.B115200)
                termios.tcsetattr(fd, termios.TCSANOW,
                                  [iflag, oflag, cflag, lflag, speed, speed, cc])
            except Exception:
                os.close(fd)
                raise
            self.path = path

        def read(self, n=4096, timeout=0.05):
            try:
                r, _, _ = select.select([self.fd], [], [], timeout)
            except (OSError, ValueError):
                return b""
            if not r:
                return b""
            try:
                return os.read(self.fd, n)
            except BlockingIOError:
                return b""
            except OSError:
                return b""

        def write(self, data):
            total = 0
            while total < len(data):
                try:
                    total += os.write(self.fd, data[total:])
                except BlockingIOError:
                    select.select([], [self.fd], [], 0.2)
                except OSError as e:
                    raise SerialError("串口写入失败：%s" % e)
            return total

        def close(self):
            fd = getattr(self, "fd", None)
            if fd is not None:
                try:
                    os.close(fd)
                except OSError:
                    pass
            self.fd = None

    def open_serial(dev, baud=BAUD):
        return PosixSerial(dev, baud)


def probe_device(dev, timeout=1.5):
    """打开串口发 `info`，返回 (是否 ChimeraC5, 收到的文本)。"""
    try:
        port = open_serial(dev)
    except SerialError:
        return False, ""
    buf = b""
    try:
        port.write(b"\r\ninfo\r\n")
        t0 = time.time()
        while time.time() - t0 < timeout:
            chunk = port.read(4096, 0.1)
            if chunk:
                buf += chunk
                if b"INFO:" in buf:
                    break
    except Exception:
        pass
    finally:
        try:
            port.close()
        except Exception:
            pass
    text = buf.decode("utf-8", "replace")
    return ("INFO:" in text or "ChimeraC5" in text), text


def autodetect():
    """遍历串口，找到第一个能应答 ChimeraC5 `info` 的端口。"""
    for dev, _desc in list_ports():
        ok, text = probe_device(dev)
        if ok:
            return dev, text
    return None, ""


class Device:
    """后台读线程，把串口字节切成行放入队列。"""

    def __init__(self, port, initial=b""):
        self.port = port
        self.q = queue.Queue()
        self._stop = False
        self._wlock = threading.Lock()
        self._buf = bytes(initial)
        if self._buf:
            self._emit_lines()
        self._t = threading.Thread(target=self._reader, name="serial-reader", daemon=True)
        self._t.start()

    def _emit_lines(self):
        while b"\n" in self._buf:
            line, self._buf = self._buf.split(b"\n", 1)
            text = line.replace(b"\r", b"").decode("utf-8", "replace")
            if text.strip():
                self.q.put(("line", text))

    def _reader(self):
        while not self._stop:
            try:
                chunk = self.port.read(4096, 0.05)
            except Exception as e:
                if not self._stop:
                    self.q.put(("error", str(e)))
                return
            if chunk:
                self._buf += chunk
                self._emit_lines()
            else:
                time.sleep(0.02)
        self.q.put(("closed", None))

    def send(self, line):
        if "\n" in line or "\r" in line:
            raise ValueError("command must be a single line")
        data = (line + "\r\n").encode("utf-8")
        with self._wlock:
            self.port.write(data)

    def close(self):
        self._stop = True
        try:
            self.port.close()
        except Exception:
            pass


# ======================================================================
# GUI
# ======================================================================

try:
    import tkinter as tk
    from tkinter import filedialog, messagebox, ttk
except Exception as _e:  # pragma: no cover
    sys.stderr.write("无法加载 tkinter：%s\nWindows/macOS 请用官方 Python 安装包（自带 tkinter）；"
                     "Linux 请安装 python3-tk。\n" % _e)
    sys.exit(1)


class App:
    C = {
        "bg": "#101216", "panel": "#181b22", "panel2": "#1f232c", "line": "#2c323d",
        "fg": "#e6e9ef", "dim": "#8b93a3", "acc": "#3cc8ff", "good": "#4ade80",
        "warn": "#f59e0b", "bad": "#f87171",
    }

    def __init__(self, root):
        self.root = root
        self.C = dict(App.C)
        self.device = None
        self.port_name = None
        self.device_info = {}
        self.aps = {}
        self.ble = {}
        self.scan_dirty = False
        self.ble_dirty = False
        self.tools_running = set()
        self.tool_ui = {}
        self._target_map = {}
        self._last_status_poll = 0.0
        self._last_info_poll = 0.0
        self.info_vars = {}
        self.m_labels = {}
        self.scan_sum = {}
        self.set_vars = {}
        self._set_buf = {}
        self._set_queue = []

        self.mono = ("Consolas", 10) if os.name == "nt" else ("DejaVu Sans Mono", 10)
        self.root.title("%s %s — ChimeraC5 串口控制台（仅限授权网络）" % (APP_NAME, APP_VER))
        self.root.geometry("1000x700")
        self.root.minsize(880, 600)
        self._init_style()
        self._build_ui()
        self.root.protocol("WM_DELETE_WINDOW", self.on_close)
        self.refresh_ports()
        self.log("欢迎使用 %s %s" % (APP_NAME, APP_VER), "ok")
        self.log("1) 选择串口（或点“自动检测”）→ 2) 连接 → 3) 开始扫描 / 使用工具", "ok")
        self.log("本工具仅用于你拥有或已获书面授权的网络与设备。", "warn")
        self.root.after(60, self._poll)

    # ---------------- 样式 ----------------
    def _init_style(self):
        c = self.C
        st = ttk.Style(self.root)
        try:
            st.theme_use("clam")
        except tk.TclError:
            pass
        self.root.configure(bg=c["bg"])
        self.root.option_add("*TCombobox*Listbox.background", c["panel2"])
        self.root.option_add("*TCombobox*Listbox.foreground", c["fg"])
        self.root.option_add("*TCombobox*Listbox.selectBackground", "#0b6e99")
        st.configure(".", background=c["panel"], foreground=c["fg"], fieldbackground=c["panel2"],
                     bordercolor=c["line"], focuscolor=c["acc"], darkcolor=c["panel"], lightcolor=c["panel"])
        st.configure("TFrame", background=c["panel"])
        st.configure("TLabel", background=c["panel"], foreground=c["fg"])
        st.configure("Dim.TLabel", background=c["panel"], foreground=c["dim"])
        st.configure("TButton", background=c["panel2"], foreground=c["fg"], padding=(8, 3), borderwidth=1)
        st.map("TButton", background=[("active", "#2a303c"), ("disabled", "#15181e")],
               foreground=[("disabled", "#555c6a")])
        st.configure("Accent.TButton", background="#0b6e99", foreground="#ffffff")
        st.map("Accent.TButton", background=[("active", "#0e8cc2"), ("disabled", "#15181e")],
               foreground=[("disabled", "#555c6a")])
        st.configure("Danger.TButton", background="#6b1f1f", foreground="#ffffff")
        st.map("Danger.TButton", background=[("active", "#8f2a2a"), ("disabled", "#15181e")],
               foreground=[("disabled", "#555c6a")])
        st.configure("TCheckbutton", background=c["panel"], foreground=c["fg"])
        st.map("TCheckbutton", background=[("active", c["panel"])])
        st.configure("TNotebook", background=c["bg"], borderwidth=0, tabmargins=(6, 4, 6, 0))
        st.configure("TNotebook.Tab", background=c["panel2"], foreground=c["dim"], padding=(14, 6))
        st.map("TNotebook.Tab", background=[("selected", c["panel"])], foreground=[("selected", c["acc"])])
        st.configure("Treeview", background="#14171d", fieldbackground="#14171d", foreground=c["fg"],
                     rowheight=22, borderwidth=0)
        st.configure("Treeview.Heading", background=c["panel2"], foreground=c["dim"])
        st.map("Treeview", background=[("selected", "#0b6e99")])
        st.configure("TEntry", fieldbackground=c["panel2"], foreground=c["fg"], insertcolor=c["fg"])
        st.configure("TCombobox", fieldbackground=c["panel2"], foreground=c["fg"], background=c["panel2"],
                     arrowcolor=c["fg"], selectbackground=c["panel2"], selectforeground=c["fg"],
                     bordercolor=c["line"], lightcolor=c["panel2"], darkcolor=c["panel2"])
        st.map("TCombobox",
               fieldbackground=[("readonly", c["panel2"]), ("disabled", "#15181e")],
               foreground=[("readonly", c["fg"])],
               selectbackground=[("readonly", c["panel2"])],
               selectforeground=[("readonly", c["fg"])],
               background=[("active", "#2a303c"), ("readonly", c["panel2"])])
        st.configure("TSpinbox", fieldbackground=c["panel2"], foreground=c["fg"], arrowcolor=c["fg"])
        st.configure("TLabelframe", background=c["panel"], bordercolor=c["line"], relief="solid")
        st.configure("TLabelframe.Label", background=c["panel"], foreground=c["acc"])
        st.configure("Horizontal.TProgressbar", background=c["acc"], troughcolor=c["panel2"])

    # ---------------- 构建界面 ----------------
    def _build_ui(self):
        c = self.C
        # 顶部连接栏
        top = ttk.Frame(self.root, padding=(10, 8, 10, 4))
        top.pack(fill="x", side="top")
        ttk.Label(top, text="串口").pack(side="left")
        self.port_var = tk.StringVar()
        self.port_cb = ttk.Combobox(top, textvariable=self.port_var, width=24, state="readonly")
        self.port_cb.pack(side="left", padx=(6, 4))
        ttk.Button(top, text="刷新", width=6, command=self.refresh_ports).pack(side="left", padx=2)
        ttk.Button(top, text="自动检测", width=9, command=self.auto_detect).pack(side="left", padx=2)
        self.conn_btn = ttk.Button(top, text="连接", width=8, style="Accent.TButton", command=self.toggle_connect)
        self.conn_btn.pack(side="left", padx=(8, 6))
        self.conn_lbl = ttk.Label(top, text="未连接", style="Dim.TLabel")
        self.conn_lbl.pack(side="left", padx=4)
        self.dev_lbl = ttk.Label(top, text="", style="Dim.TLabel")
        self.dev_lbl.pack(side="right")

        # 底部状态栏
        sb = ttk.Frame(self.root, padding=(10, 4))
        sb.pack(fill="x", side="bottom")
        self.status_var = tk.StringVar(value="就绪")
        ttk.Label(sb, textvariable=self.status_var, style="Dim.TLabel").pack(side="left")

        # 标签页
        self.tabs = ttk.Notebook(self.root)
        self.tabs.pack(fill="both", expand=True, padx=8, pady=(4, 4))

        tab_over = ttk.Frame(self.tabs, padding=10)
        tab_scan = ttk.Frame(self.tabs, padding=0)
        tab_ble = ttk.Frame(self.tabs, padding=0)
        tab_atk = ttk.Frame(self.tabs, padding=8)
        tab_set = ttk.Frame(self.tabs, padding=10)
        tab_log = ttk.Frame(self.tabs, padding=0)
        self.tabs.add(tab_over, text=" 概览 ")
        self.tabs.add(tab_scan, text=" Wi-Fi 扫描 ")
        self.tabs.add(tab_ble, text=" BLE 扫描 ")
        self.tabs.add(tab_atk, text=" 攻击 / 监听（需授权） ")
        self.tabs.add(tab_set, text=" 设置 ")
        self.tabs.add(tab_log, text=" 终端 / 日志 ")

        self._build_overview(tab_over)
        self._build_scan(tab_scan)
        self._build_ble(tab_ble)
        self._build_attack(tab_atk)
        self._build_settings(tab_set)
        self._build_log(tab_log)

    def _build_overview(self, tab):
        c = self.C
        ttk.Label(tab, text="设备信息", style="Dim.TLabel").grid(row=0, column=0, sticky="w")
        keys = ["名称", "固件版本", "芯片", "核心数", "空闲堆", "历史最低堆", "运行时间"]
        for i, k in enumerate(keys):
            ttk.Label(tab, text=k + "：").grid(row=i + 1, column=0, sticky="e", padx=(0, 8), pady=2)
            v = tk.StringVar(value="–")
            self.info_vars[k] = v
            ttk.Label(tab, textvariable=v).grid(row=i + 1, column=1, sticky="w", pady=2)

        box = ttk.LabelFrame(tab, text="快捷操作", padding=10)
        box.grid(row=0, column=2, rowspan=8, sticky="nw", padx=(30, 0))
        ttk.Button(box, text="查询设备信息 (info)", command=lambda: self.send_cmd("info")).pack(anchor="w", pady=2)
        ttk.Button(box, text="列出工具 (tools)", command=lambda: self.send_cmd("tools")).pack(anchor="w", pady=2)
        ttk.Button(box, text="帮助 (help)", command=lambda: self.send_cmd("help")).pack(anchor="w", pady=2)
        ttk.Separator(box, orient="horizontal").pack(fill="x", pady=6)
        ttk.Label(box, text="板载 LED（GPIO27）：").pack(anchor="w")
        led_row = ttk.Frame(box)
        led_row.pack(anchor="w", pady=2)
        for label, cmd in (("自动", "led auto"), ("灭", "led off"), ("红", "led 255 0 0"),
                           ("绿", "led 0 255 0"), ("蓝", "led 0 0 255")):
            ttk.Button(led_row, text=label, width=4,
                       command=lambda c=cmd: self.send_cmd(c)).pack(side="left", padx=1)
        ttk.Separator(box, orient="horizontal").pack(fill="x", pady=6)
        ttk.Button(box, text="开始 Wi-Fi 扫描", style="Accent.TButton",
                   command=lambda: self._start_tool("wifi.scan", "run wifi.scan", "扫描中…")).pack(anchor="w", pady=2)
        ttk.Button(box, text="开始 BLE 扫描",
                   command=lambda: self._start_tool("ble.scan", "run ble.scan", "扫描中…")).pack(anchor="w", pady=2)

        tips = ("使用步骤：\n"
                "1. USB 线连接设备（USB Serial/JTAG 口），上方选串口或点“自动检测”。\n"
                "2. 点“连接”，成功后自动发 info / tools。\n"
                "3. 去「Wi-Fi 扫描」扫描 AP，然后在「攻击 / 监听」页选目标、勾选授权后启动工具。\n"
                "4. 所有原始输出都在「终端 / 日志」页，也可以直接敲任意 CLI 命令。\n\n"
                "提示：ESP32-C5 只有 USB Serial/JTAG，没有 USB OTG，无法枚举成 U 盘；\n"
                "控制软件由设备 WebUI 的 /download 提供，本程序也可直接从仓库 tools/desktop 运行。")
        ttk.Label(tab, text=tips, style="Dim.TLabel", justify="left").grid(
            row=9, column=0, columnspan=3, sticky="w", pady=(18, 0))
        tab.columnconfigure(2, weight=1)

    def _build_scan(self, tab):
        c = self.C
        bar = ttk.Frame(tab, padding=(8, 8, 8, 4))
        bar.pack(fill="x")
        b = ttk.Button(bar, text="开始 Wi-Fi 扫描", style="Accent.TButton",
                       command=lambda: self._start_tool("wifi.scan", "run wifi.scan", "扫描中…"))
        b.pack(side="left")
        s = ttk.Button(bar, text="停止", style="Danger.TButton", command=lambda: self._stop_tool("wifi.scan"))
        s.pack(side="left", padx=4)
        st = ttk.Label(bar, text="待机", style="Dim.TLabel")
        st.pack(side="left", padx=6)
        self._reg_tool("wifi.scan", b, s, st, active=False)

        bar2 = ttk.Frame(tab, padding=(8, 0, 8, 4))
        bar2.pack(fill="x")
        for k in ("2.4 GHz", "5 GHz", "合计", "最强信号"):
            v = tk.StringVar(value="–")
            self.scan_sum[k] = v
            ttk.Label(bar2, text=k + "：", style="Dim.TLabel").pack(side="left")
            ttk.Label(bar2, textvariable=v).pack(side="left", padx=(0, 14))
        ttk.Label(bar2, text="筛选", style="Dim.TLabel").pack(side="left")
        self.scan_q = tk.StringVar()
        ttk.Entry(bar2, textvariable=self.scan_q, width=24).pack(side="left", padx=4)
        self.scan_q.trace_add("write", lambda *_: self.render_scan())

        wrap = ttk.Frame(tab, padding=(8, 0, 8, 8))
        wrap.pack(fill="both", expand=True)
        cols = ("ssid", "bssid", "ch", "band", "rssi", "auth")
        self.scan_tree = ttk.Treeview(wrap, columns=cols, show="headings", height=14)
        heads = (("ssid", "SSID", 220), ("bssid", "BSSID", 150), ("ch", "信道", 50),
                 ("band", "频段", 60), ("rssi", "信号", 80), ("auth", "加密", 160))
        for col, txt, w in heads:
            self.scan_tree.heading(col, text=txt)
            self.scan_tree.column(col, width=w, anchor="w" if col in ("ssid", "bssid", "auth") else "center")
        vsb = ttk.Scrollbar(wrap, orient="vertical", command=self.scan_tree.yview)
        self.scan_tree.configure(yscrollcommand=vsb.set)
        self.scan_tree.pack(side="left", fill="both", expand=True)
        vsb.pack(side="right", fill="y")
        self.scan_tree.bind("<<TreeviewSelect>>", self._on_scan_select)

    def _build_ble(self, tab):
        bar = ttk.Frame(tab, padding=(8, 8, 8, 4))
        bar.pack(fill="x")
        b = ttk.Button(bar, text="开始 BLE 扫描", style="Accent.TButton",
                       command=lambda: self._start_tool("ble.scan", "run ble.scan", "扫描中…"))
        b.pack(side="left")
        s = ttk.Button(bar, text="停止", style="Danger.TButton", command=lambda: self._stop_tool("ble.scan"))
        s.pack(side="left", padx=4)
        st = ttk.Label(bar, text="待机", style="Dim.TLabel")
        st.pack(side="left", padx=6)
        self._reg_tool("ble.scan", b, s, st, active=False)
        self.ble_cnt = tk.StringVar(value="发现设备：0")
        ttk.Label(bar, textvariable=self.ble_cnt, style="Dim.TLabel").pack(side="left", padx=14)

        wrap = ttk.Frame(tab, padding=(8, 0, 8, 8))
        wrap.pack(fill="both", expand=True)
        cols = ("name", "addr", "type", "rssi")
        self.ble_tree = ttk.Treeview(wrap, columns=cols, show="headings", height=14)
        for col, txt, w in (("name", "名称", 240), ("addr", "MAC 地址", 170), ("type", "地址类型", 90), ("rssi", "信号", 90)):
            self.ble_tree.heading(col, text=txt)
            self.ble_tree.column(col, width=w, anchor="w" if col == "name" else "center")
        vsb = ttk.Scrollbar(wrap, orient="vertical", command=self.ble_tree.yview)
        self.ble_tree.configure(yscrollcommand=vsb.set)
        self.ble_tree.pack(side="left", fill="both", expand=True)
        vsb.pack(side="right", fill="y")

    def _build_attack(self, tab):
        c = self.C
        top = ttk.Frame(tab)
        top.pack(fill="x")
        self.auth_var = tk.BooleanVar(value=False)
        ttk.Checkbutton(top, text="我确认仅对自有或已获书面授权的网络/设备执行测试，并自行承担全部责任",
                        variable=self.auth_var, command=self._refresh_all_buttons).pack(side="left")
        ttk.Label(top, text="（未勾选时主动工具不可启动）", style="Dim.TLabel").pack(side="left", padx=8)

        tgt = ttk.Frame(tab)
        tgt.pack(fill="x", pady=(6, 2))
        ttk.Label(tgt, text="目标（来自扫描）").pack(side="left")
        self.target_var = tk.StringVar()
        self.target_cb = ttk.Combobox(tgt, textvariable=self.target_var, width=52, state="readonly")
        self.target_cb.pack(side="left", padx=4)
        self.target_cb.bind("<<ComboboxSelected>>", self._on_target_selected)
        ttk.Button(tgt, text="刷新目标", width=9, command=self._fill_targets).pack(side="left", padx=2)

        tgt2 = ttk.Frame(tab)
        tgt2.pack(fill="x", pady=(2, 6))
        ttk.Label(tgt2, text="BSSID").pack(side="left")
        self.tgt_bssid = ttk.Entry(tgt2, width=20)
        self.tgt_bssid.pack(side="left", padx=(4, 10))
        ttk.Label(tgt2, text="信道").pack(side="left")
        self.tgt_ch = ttk.Entry(tgt2, width=5)
        self.tgt_ch.insert(0, "6")
        self.tgt_ch.pack(side="left", padx=(4, 10))
        ttk.Label(tgt2, text="频段").pack(side="left")
        self.tgt_band = ttk.Combobox(tgt2, values=["2.4g", "5g"], width=6, state="readonly")
        self.tgt_band.set("2.4g")
        self.tgt_band.pack(side="left", padx=4)
        ttk.Label(tgt2, text="（可在扫描页点选一行自动填入，也可手动填写）", style="Dim.TLabel").pack(side="left", padx=6)

        grid = ttk.Frame(tab)
        grid.pack(fill="both", expand=True)
        grid.columnconfigure(0, weight=1, uniform="c")
        grid.columnconfigure(1, weight=1, uniform="c")
        grid.rowconfigure(0, weight=1)
        grid.rowconfigure(1, weight=1)
        grid.rowconfigure(2, weight=1)
        grid.rowconfigure(3, weight=1)
        grid.rowconfigure(4, weight=1)

        self._card_deauth(grid, 0, 0)
        self._card_beacon(grid, 0, 1)
        self._card_portal(grid, 1, 0)
        self._card_eapol(grid, 1, 1)
        self._card_detect(grid, 2, 0)
        self._card_monitor(grid, 2, 1)
        self._card_blespam(grid, 3, 0)
        self._card_probeflood(grid, 4, 0)
        self._card_authflood(grid, 4, 1)
        self._card_bleextra(grid, 5, 0, "ble.ibeacon", "iBeacon 泛洪（主动）", "启动泛洪")
        self._card_bleextra(grid, 5, 1, "ble.eddystone", "Eddystone-URL 泛洪（主动）", "启动泛洪")
        self._card_bleextra(grid, 6, 0, "ble.connectflood", "BLE 连接风暴（主动）", "启动风暴")
        self._card_bleextra(grid, 6, 1, "ble.drop", "蓝牙连接打断（主动）", "启动打断")
        self._card_bleextra(grid, 7, 0, "ble.jammer", "BLE 广播阻塞（主动）", "启动阻塞")
        ttk.Label(grid, text="提示：同一时间只能运行一个占用射频的任务（扫描 / 攻击 / 监听）。\n"
                             "主动工具会切换信道或热点，Wi-Fi / WebUI 会短暂断开；结束后自动恢复 AP 信道。",
                  style="Dim.TLabel", justify="left").grid(row=8, column=0, columnspan=2, sticky="w", padx=8, pady=6)

    def _frame(self, parent, r, c, title):
        f = ttk.LabelFrame(parent, text=title, padding=8)
        f.grid(row=r, column=c, sticky="nsew", padx=4, pady=4)
        return f

    def _reg_tool(self, tool, start_btn, stop_btn, st_lbl, active):
        self.tool_ui[tool] = {"start": start_btn, "stop": stop_btn, "st": st_lbl, "active": active}
        start_btn.state(["disabled"])
        stop_btn.state(["disabled"])

    def _card_deauth(self, parent, r, c):
        f = self._frame(parent, r, c, "Deauth 去认证（主动）")
        row = ttk.Frame(f)
        row.pack(fill="x")
        ttk.Label(row, text="Client MAC").pack(side="left")
        self.deauth_client = ttk.Entry(row, width=18)
        self.deauth_client.pack(side="left", padx=4)
        ttk.Label(row, text="秒").pack(side="left", padx=(6, 0))
        self.deauth_secs = ttk.Spinbox(row, from_=0, to=3600, width=6)
        self.deauth_secs.set("30")
        self.deauth_secs.pack(side="left", padx=4)
        row2 = ttk.Frame(f)
        row2.pack(fill="x", pady=(6, 0))
        b = ttk.Button(row2, text="启动 Deauth", style="Accent.TButton", command=self.deauth_start)
        b.pack(side="left")
        s = ttk.Button(row2, text="停止", style="Danger.TButton", command=lambda: self._stop_tool("wifi.deauth"))
        s.pack(side="left", padx=4)
        st = ttk.Label(row2, text="待机", style="Dim.TLabel")
        st.pack(side="left", padx=6)
        self._reg_tool("wifi.deauth", b, s, st, active=True)
        ttk.Label(f, text="留空 Client = 广播；每 20ms 发 4 帧，结束自动恢复 AP。",
                  style="Dim.TLabel").pack(anchor="w", pady=(4, 0))

    def _card_beacon(self, parent, r, c):
        f = self._frame(parent, r, c, "Beacon 泛洪（主动）")
        row = ttk.Frame(f)
        row.pack(fill="x")
        ttk.Label(row, text="信道").pack(side="left")
        self.beacon_ch = ttk.Spinbox(row, from_=1, to=13, width=4)
        self.beacon_ch.set("6")
        self.beacon_ch.pack(side="left", padx=(3, 6))
        ttk.Label(row, text="模式").pack(side="left")
        self.beacon_mode = ttk.Combobox(row, values=["0 随机 SSID", "1 预设 SSID 列表"], width=16, state="readonly")
        self.beacon_mode.current(0)
        self.beacon_mode.pack(side="left", padx=(3, 6))
        ttk.Label(row, text="间隔ms").pack(side="left")
        self.beacon_int = ttk.Spinbox(row, from_=10, to=1000, width=5)
        self.beacon_int.set("50")
        self.beacon_int.pack(side="left", padx=(3, 6))
        ttk.Label(row, text="秒").pack(side="left")
        self.beacon_secs = ttk.Spinbox(row, from_=0, to=3600, width=5)
        self.beacon_secs.set("30")
        self.beacon_secs.pack(side="left", padx=3)
        row2 = ttk.Frame(f)
        row2.pack(fill="x", pady=(6, 0))
        b = ttk.Button(row2, text="启动 Beacon", style="Accent.TButton", command=self.beacon_start)
        b.pack(side="left")
        s = ttk.Button(row2, text="停止", style="Danger.TButton", command=lambda: self._stop_tool("wifi.beacon"))
        s.pack(side="left", padx=4)
        st = ttk.Label(row2, text="待机", style="Dim.TLabel")
        st.pack(side="left", padx=6)
        self._reg_tool("wifi.beacon", b, s, st, active=True)

    def _card_probeflood(self, parent, r, c):
        f = self._frame(parent, r, c, "Probe 泛洪（主动 v0.7.0）")
        row = ttk.Frame(f)
        row.pack(fill="x")
        ttk.Label(row, text="信道").pack(side="left")
        self.pf_ch = ttk.Spinbox(row, from_=1, to=13, width=4)
        self.pf_ch.set("6")
        self.pf_ch.pack(side="left", padx=(3, 6))
        ttk.Label(row, text="模式").pack(side="left")
        self.pf_mode = ttk.Combobox(row, values=["0 随机 SSID", "1 预设 SSID 列表"], width=16, state="readonly")
        self.pf_mode.current(0)
        self.pf_mode.pack(side="left", padx=(3, 6))
        ttk.Label(row, text="间隔ms").pack(side="left")
        self.pf_int = ttk.Spinbox(row, from_=1, to=1000, width=5)
        self.pf_int.set("10")
        self.pf_int.pack(side="left", padx=(3, 6))
        ttk.Label(row, text="秒").pack(side="left")
        self.pf_secs = ttk.Spinbox(row, from_=0, to=3600, width=5)
        self.pf_secs.set("30")
        self.pf_secs.pack(side="left", padx=3)
        row2 = ttk.Frame(f)
        row2.pack(fill="x", pady=(6, 0))
        b = ttk.Button(row2, text="启动 Probe 泛洪", style="Accent.TButton", command=self.probeflood_start)
        b.pack(side="left")
        s = ttk.Button(row2, text="停止", style="Danger.TButton", command=lambda: self._stop_tool("wifi.probeflood"))
        s.pack(side="left", padx=4)
        st = ttk.Label(row2, text="待机", style="Dim.TLabel")
        st.pack(side="left", padx=6)
        self._reg_tool("wifi.probeflood", b, s, st, active=True)
        ttk.Label(f, text="参数顺序：信道 秒 间隔ms 模式（每帧随机源 MAC）", style="Dim.TLabel").pack(anchor="w", pady=(4, 0))

    def _card_authflood(self, parent, r, c):
        f = self._frame(parent, r, c, "Auth 泛洪（主动 v0.7.0）")
        row = ttk.Frame(f)
        row.pack(fill="x")
        ttk.Label(row, text="针对上方目标 BSSID / 信道 / 频段；秒").pack(side="left")
        self.af_secs = ttk.Spinbox(row, from_=0, to=3600, width=6)
        self.af_secs.set("30")
        self.af_secs.pack(side="left", padx=4)
        row2 = ttk.Frame(f)
        row2.pack(fill="x", pady=(6, 0))
        b = ttk.Button(row2, text="启动 Auth 泛洪", style="Accent.TButton", command=self.authflood_start)
        b.pack(side="left")
        s = ttk.Button(row2, text="停止", style="Danger.TButton", command=lambda: self._stop_tool("wifi.authflood"))
        s.pack(side="left", padx=4)
        st = ttk.Label(row2, text="待机", style="Dim.TLabel")
        st.pack(side="left", padx=6)
        self._reg_tool("wifi.authflood", b, s, st, active=True)
        ttk.Label(f, text="用随机客户端 MAC 连发 Open System 认证帧（每轮帧数/间隔见设置页）",
                  style="Dim.TLabel").pack(anchor="w", pady=(4, 0))

    def _card_portal(self, parent, r, c):
        c0 = self.C
        f = self._frame(parent, r, c, "Evil Portal 钓鱼门户（主动）")
        row = ttk.Frame(f)
        row.pack(fill="x")
        b = ttk.Button(row, text="启动 Portal", style="Accent.TButton",
                       command=lambda: self._start_tool("evilportal", "run evilportal --authorized", "启动中…"))
        b.pack(side="left")
        s = ttk.Button(row, text="停止", style="Danger.TButton", command=lambda: self._stop_tool("evilportal"))
        s.pack(side="left", padx=4)
        st = ttk.Label(row, text="待机", style="Dim.TLabel")
        st.pack(side="left", padx=6)
        self._reg_tool("evilportal", b, s, st, active=True)
        ttk.Label(f, text="开放热点 Free_WiFi，DNS 劫持到登录页；连接该热点后访问任意网址即可。捕获记录：",
                  style="Dim.TLabel", wraplength=440).pack(anchor="w", pady=(4, 0))
        self.portal_text = tk.Text(f, height=2, bg="#14171d", fg=c0["fg"], relief="flat",
                                   font=self.mono, state="disabled")
        self.portal_text.pack(fill="x", pady=(2, 0))

    def _card_eapol(self, parent, r, c):
        f = self._frame(parent, r, c, "EAPOL 握手抓包（被动，只收不发）")
        row = ttk.Frame(f)
        row.pack(fill="x")
        ttk.Label(row, text="秒").pack(side="left")
        self.eapol_secs = ttk.Spinbox(row, from_=1, to=3600, width=6)
        self.eapol_secs.set("60")
        self.eapol_secs.pack(side="left", padx=(3, 8))
        b = ttk.Button(row, text="启动抓包", style="Accent.TButton", command=self.eapol_start)
        b.pack(side="left")
        s = ttk.Button(row, text="停止", style="Danger.TButton", command=lambda: self._stop_tool("wifi.eapol"))
        s.pack(side="left", padx=4)
        for k in ("m1", "m2", "m3", "m4"):
            l = tk.Label(row, text=k.upper(), bg=self.C["panel2"], fg=self.C["dim"],
                         font=(self.mono[0], 9, "bold"), padx=5, pady=1)
            l.pack(side="left", padx=2)
            self.m_labels[k] = l
        st = ttk.Label(f, text="待机", style="Dim.TLabel")
        st.pack(anchor="w", pady=(6, 0))
        self._reg_tool("wifi.eapol", b, s, st, active=False)

    def _card_detect(self, parent, r, c):
        f = self._frame(parent, r, c, "Deauth 检测（被动监听）")
        row = ttk.Frame(f)
        row.pack(fill="x")
        ttk.Label(row, text="信道").pack(side="left")
        self.detect_ch = ttk.Spinbox(row, from_=0, to=13, width=4)
        self.detect_ch.set("0")
        self.detect_ch.pack(side="left", padx=(3, 8))
        b = ttk.Button(row, text="启动检测", style="Accent.TButton", command=self.detect_start)
        b.pack(side="left")
        s = ttk.Button(row, text="停止", style="Danger.TButton", command=lambda: self._stop_tool("detect.deauth"))
        s.pack(side="left", padx=4)
        st = ttk.Label(row, text="待机", style="Dim.TLabel")
        st.pack(side="left", padx=6)
        self._reg_tool("detect.deauth", b, s, st, active=False)
        self.detect_text = tk.Text(f, height=3, bg="#14171d", fg=self.C["fg"], relief="flat",
                                   font=self.mono, state="disabled")
        self.detect_text.pack(fill="x", pady=(4, 0))

    def _card_monitor(self, parent, r, c):
        f = self._frame(parent, r, c, "全帧监听（被动监听）")
        row = ttk.Frame(f)
        row.pack(fill="x")
        ttk.Label(row, text="信道").pack(side="left")
        self.monitor_ch = ttk.Spinbox(row, from_=0, to=13, width=4)
        self.monitor_ch.set("0")
        self.monitor_ch.pack(side="left", padx=(3, 8))
        b = ttk.Button(row, text="启动监听", style="Accent.TButton", command=self.monitor_start)
        b.pack(side="left")
        s = ttk.Button(row, text="停止", style="Danger.TButton", command=lambda: self._stop_tool("wifi.monitor"))
        s.pack(side="left", padx=4)
        st = ttk.Label(row, text="待机", style="Dim.TLabel")
        st.pack(side="left", padx=6)
        self._reg_tool("wifi.monitor", b, s, st, active=False)
        ttk.Label(f, text="信道 0 = 当前 AP 信道；每 2 秒输出一次 EVT:monitor.stat 计数。",
                  style="Dim.TLabel").pack(anchor="w", pady=(4, 0))

    def _card_blespam(self, parent, r, c):
        f = self._frame(parent, r, c, "BLE 广播刷屏（主动）")
        row = ttk.Frame(f)
        row.pack(fill="x")
        ttk.Label(row, text="模式").pack(side="left")
        self.blespam_mode = ttk.Combobox(row, state="readonly", width=22, values=[
            "0 混合轮换", "1 Apple", "2 Android/Google", "3 Samsung", "4 Windows Swift Pair",
            "5 AirTag/FindMy", "6 随机设备名"])
        self.blespam_mode.current(0)
        self.blespam_mode.pack(side="left", padx=(3, 6))
        ttk.Label(row, text="秒").pack(side="left")
        self.blespam_secs = ttk.Spinbox(row, from_=0, to=3600, width=5)
        self.blespam_secs.set("30")
        self.blespam_secs.pack(side="left", padx=3)
        row2 = ttk.Frame(f)
        row2.pack(fill="x", pady=(6, 0))
        b = ttk.Button(row2, text="启动刷屏", style="Accent.TButton", command=self.blespam_start)
        b.pack(side="left")
        s = ttk.Button(row2, text="停止", style="Danger.TButton", command=lambda: self._stop_tool("ble.spam"))
        s.pack(side="left", padx=4)
        st = ttk.Label(row2, text="待机", style="Dim.TLabel")
        st.pack(side="left", padx=6)
        self._reg_tool("ble.spam", b, s, st, active=True)

    def _card_bleextra(self, parent, r, c, tool, title, btn_text):
        f = self._frame(parent, r, c, title)
        row = ttk.Frame(f)
        row.pack(fill="x")
        ttk.Label(row, text="秒").pack(side="left")
        spin = ttk.Spinbox(row, from_=0, to=3600, width=5)
        spin.set("30")
        spin.pack(side="left", padx=3)
        row2 = ttk.Frame(f)
        row2.pack(fill="x", pady=(6, 0))
        b = ttk.Button(row2, text=btn_text, style="Accent.TButton",
                       command=lambda: self._start_tool(tool, ("run %s %s --authorized" % (tool, spin.get().strip()))))
        b.pack(side="left")
        s = ttk.Button(row2, text="停止", style="Danger.TButton", command=lambda: self._stop_tool(tool))
        s.pack(side="left", padx=4)
        st = ttk.Label(row2, text="待机", style="Dim.TLabel")
        st.pack(side="left", padx=6)
        self._reg_tool(tool, b, s, st, active=True)


    # ---------------- 设置 ----------------
    def _set_field(self, parent, row, label, key, kind, values=None):
        ttk.Label(parent, text=label).grid(row=row, column=0, sticky="w", pady=3, padx=(0, 8))
        if kind == "bool":
            var = tk.BooleanVar(value=False)
            w = ttk.Checkbutton(parent, variable=var)
        elif kind == "combo":
            var = tk.StringVar()
            w = ttk.Combobox(parent, textvariable=var, values=list(values), state="readonly", width=18)
        elif kind == "pass":
            var = tk.StringVar()
            w = ttk.Entry(parent, textvariable=var, width=30, show="*")
        else:
            var = tk.StringVar()
            w = ttk.Entry(parent, textvariable=var, width=30)
        w.grid(row=row, column=1, sticky="w", pady=3)
        self.set_vars[key] = var
        return w

    def _build_settings(self, tab):
        c = self.C
        tab.columnconfigure(0, weight=1, uniform="s")
        tab.columnconfigure(1, weight=1, uniform="s")
        tab.rowconfigure(0, weight=1)
        tab.rowconfigure(1, weight=1)

        ap = ttk.LabelFrame(tab, text=" 热点 AP（重启后生效） ", padding=10)
        ap.grid(row=0, column=0, sticky="nsew", padx=4, pady=4)
        self._set_field(ap, 0, "热点名称 ap_ssid（留空=自动 ChimeraC5-XXXX）", "ap_ssid", "entry")
        self._set_field(ap, 1, "热点密码 ap_pass（8–63 位 ASCII）", "ap_pass", "pass")
        self._set_field(ap, 2, "加密方式 ap_auth", "ap_auth", "combo", ("open", "wpa2", "wpa2_wpa3", "wpa3"))
        self._set_field(ap, 3, "信道 ap_channel（1–13）", "ap_channel", "combo", tuple(str(i) for i in range(1, 14)))
        self._set_field(ap, 4, "最大连接数 ap_max_conn（1–4）", "ap_max_conn", "combo", ("1", "2", "3", "4"))
        self._set_field(ap, 5, "隐藏 SSID ap_hidden", "ap_hidden", "bool")

        sc = ttk.LabelFrame(tab, text=" Wi-Fi 扫描 ", padding=10)
        sc.grid(row=0, column=1, sticky="nsew", padx=4, pady=4)
        self._set_field(sc, 0, "主动扫描（发 Probe Request） scan_active", "scan_active", "bool")
        self._set_field(sc, 1, "报告隐藏 SSID  scan_show_hidden", "scan_show_hidden", "bool")
        self._set_field(sc, 2, "每信道最短驻留 ms（20–500） scan_min_ms", "scan_min_ms", "entry")
        self._set_field(sc, 3, "每信道最长驻留 ms（40–1000） scan_max_ms", "scan_max_ms", "entry")
        self._set_field(sc, 4, "BLE 扫描时长 s（2–60） ble_scan_sec", "ble_scan_sec", "entry")
        self._set_field(sc, 5, "WebUI 语言 ui_lang", "ui_lang", "combo", ("zh", "en", "ja"))
        self._set_field(sc, 6, "WebUI 刷新间隔 ms（500–5000） ui_refresh_ms", "ui_refresh_ms", "entry")

        atk = ttk.LabelFrame(tab, text=" 主动测试参数 / LED（仅授权网络） ", padding=10)
        atk.grid(row=1, column=0, sticky="nsew", padx=4, pady=4)
        self._set_field(atk, 0, "Deauth 每轮帧数（1–32） deauth_burst", "deauth_burst", "entry")
        self._set_field(atk, 1, "Deauth 每轮间隔 ms（10–2000） deauth_interval_ms", "deauth_interval_ms", "entry")
        self._set_field(atk, 2, "Deauth reason code（1–127） deauth_reason", "deauth_reason", "entry")
        atk2 = ttk.LabelFrame(tab, text=" Beacon / BLE / LED ", padding=10)
        atk2.grid(row=1, column=1, sticky="nsew", padx=4, pady=4)
        self._set_field(atk2, 0, "Beacon 默认间隔 ms（10–1000） beacon_interval_ms", "beacon_interval_ms", "entry")
        self._set_field(atk2, 1, "BLE 刷屏间隔 ms（10–1000） ble_spam_ms", "ble_spam_ms", "entry")
        self._set_field(atk2, 2, "板载 LED 亮度 %（0–100，立即生效） led_bright", "led_bright", "entry")

        bar = ttk.Frame(tab)
        bar.grid(row=2, column=0, columnspan=2, sticky="ew", padx=4, pady=(10, 2))
        ttk.Button(bar, text="读取设置 (get)", command=self.settings_read).pack(side="left", padx=2)
        ttk.Button(bar, text="应用设置 (set…)", style="Accent.TButton", command=self.settings_apply).pack(side="left", padx=2)
        ttk.Button(bar, text="恢复默认 (reset)", command=self.settings_defaults).pack(side="left", padx=2)
        ttk.Button(bar, text="重启设备 (reboot)", style="Danger.TButton", command=self.reboot_device).pack(side="left", padx=2)
        ttk.Label(bar, text="连接后自动读取；热点项需重启后生效", style="Dim.TLabel").pack(side="left", padx=8)

    def settings_read(self):
        if self.device is None:
            self.set_status("未连接设备")
            return
        self._set_buf = {}
        self.send_cmd("get")
        self.set_status("读取设置中…")

    def _settings_fill(self, data):
        v = self.set_vars
        if "ap_ssid" in data: v["ap_ssid"].set(data["ap_ssid"])
        if "ap_pass" in data: v["ap_pass"].set(data["ap_pass"])
        if "ap_auth" in data: v["ap_auth"].set(data["ap_auth"])
        if "ap_channel" in data: v["ap_channel"].set(data["ap_channel"])
        if "ap_max_conn" in data: v["ap_max_conn"].set(data["ap_max_conn"])
        if "ap_hidden" in data: v["ap_hidden"].set(data["ap_hidden"] == "1")
        if "scan_active" in data: v["scan_active"].set(data["scan_active"] == "1")
        if "scan_show_hidden" in data: v["scan_show_hidden"].set(data["scan_show_hidden"] == "1")
        if "scan_min_ms" in data: v["scan_min_ms"].set(data["scan_min_ms"])
        if "scan_max_ms" in data: v["scan_max_ms"].set(data["scan_max_ms"])
        if "ble_scan_sec" in data: v["ble_scan_sec"].set(data["ble_scan_sec"])
        if "ui_lang" in data: v["ui_lang"].set(data["ui_lang"])
        if "ui_refresh_ms" in data: v["ui_refresh_ms"].set(data["ui_refresh_ms"])
        for k in ("deauth_burst", "deauth_interval_ms", "deauth_reason",
                  "beacon_interval_ms", "ble_spam_ms", "led_bright"):
            if k in data: v[k].set(data[k])

    def settings_apply(self):
        if self.device is None:
            self.set_status("未连接设备")
            return
        v = self.set_vars
        try:
            smin = int(v["scan_min_ms"].get())
            smax = int(v["scan_max_ms"].get())
            ble = int(v["ble_scan_sec"].get())
            ref = int(v["ui_refresh_ms"].get())
            db = int(v["deauth_burst"].get())
            di = int(v["deauth_interval_ms"].get())
            dr = int(v["deauth_reason"].get())
            bi = int(v["beacon_interval_ms"].get())
            sm = int(v["ble_spam_ms"].get())
            lb = int(v["led_bright"].get())
        except (ValueError, KeyError):
            self.set_status("数值字段格式不对（扫描/测试参数需为整数）")
            return
        if not (20 <= smin <= 500 and 40 <= smax <= 1000 and smax >= smin):
            self.set_status("扫描驻留时间非法：min 20–500，max 40–1000，且 max ≥ min")
            return
        if not (2 <= ble <= 60):
            self.set_status("ble_scan_sec 需在 2–60")
            return
        if not (500 <= ref <= 5000):
            self.set_status("ui_refresh_ms 需在 500–5000")
            return
        if not (1 <= db <= 32 and 10 <= di <= 2000 and 1 <= dr <= 127):
            self.set_status("deauth_burst 1–32 / deauth_interval_ms 10–2000 / deauth_reason 1–127")
            return
        if not (10 <= bi <= 1000 and 10 <= sm <= 1000 and 0 <= lb <= 100):
            self.set_status("beacon_interval_ms / ble_spam_ms 需 10–1000，led_bright 需 0–100")
            return
        ssid = v["ap_ssid"].get().strip()
        ap_pass = v["ap_pass"].get().strip()
        cmds = ["set ap_ssid %s" % (ssid if ssid else "-")]
        if ap_pass:
            cmds.append("set ap_pass %s" % ap_pass)
        cmds += [
            "set ap_auth %s" % v["ap_auth"].get(),
            "set ap_channel %s" % v["ap_channel"].get(),
            "set ap_max_conn %s" % v["ap_max_conn"].get(),
            "set ap_hidden %d" % (1 if v["ap_hidden"].get() else 0),
            "set scan_active %d" % (1 if v["scan_active"].get() else 0),
            "set scan_show_hidden %d" % (1 if v["scan_show_hidden"].get() else 0),
            "set scan_min_ms %d" % smin,
            "set scan_max_ms %d" % smax,
            "set ble_scan_sec %d" % ble,
            "set ui_lang %s" % v["ui_lang"].get(),
            "set ui_refresh_ms %d" % ref,
            "set deauth_burst %d" % db,
            "set deauth_interval_ms %d" % di,
            "set deauth_reason %d" % dr,
            "set beacon_interval_ms %d" % bi,
            "set ble_spam_ms %d" % sm,
            "set led_bright %d" % lb,
        ]
        self._set_queue = list(cmds)
        self.set_status("正在写入设置…")
        self._settings_drain()

    def _settings_drain(self):
        if self.device is None:
            self._set_queue = []
            return
        if not self._set_queue:
            self.set_status("设置已写入（热点项在射频空闲时立即生效）")
            self.root.after(250, self.settings_read)
            return
        cmd = self._set_queue.pop(0)
        self.send_cmd(cmd)
        self.root.after(120, self._settings_drain)

    def settings_defaults(self):
        if self.device is None:
            self.set_status("未连接设备")
            return
        self.send_cmd("reset")
        self.root.after(400, self.settings_read)

    def reboot_device(self):
        if self.device is None:
            self.set_status("未连接设备")
            return
        if not messagebox.askyesno("重启设备", "确定重启 ChimeraC5 吗？WebUI 热点与串口会短暂断开。"):
            return
        self.send_cmd("reboot")

    def _build_log(self, tab):
        c = self.C
        wrap = ttk.Frame(tab, padding=(8, 8, 8, 4))
        wrap.pack(fill="both", expand=True)
        self.log_text = tk.Text(wrap, bg="#0c0e12", fg="#d6dae2", insertbackground="#d6dae2",
                                relief="flat", wrap="none", font=self.mono, state="disabled")
        sb = ttk.Scrollbar(wrap, orient="vertical", command=self.log_text.yview)
        self.log_text.configure(yscrollcommand=sb.set)
        self.log_text.pack(side="left", fill="both", expand=True)
        sb.pack(side="right", fill="y")
        for tag, col in (("tx", c["acc"]), ("err", c["bad"]), ("ok", c["good"]), ("warn", c["warn"])):
            self.log_text.tag_configure(tag, foreground=col)

        row = ttk.Frame(tab, padding=(8, 0, 8, 4))
        row.pack(fill="x")
        self.cmd_entry = ttk.Entry(row)
        self.cmd_entry.pack(side="left", fill="x", expand=True)
        self.cmd_entry.bind("<Return>", lambda _e: self._send_entry())
        ttk.Button(row, text="发送", style="Accent.TButton", width=8, command=self._send_entry).pack(side="left", padx=4)
        ttk.Button(row, text="清空日志", width=10, command=self._clear_log).pack(side="left", padx=2)
        ttk.Button(row, text="保存日志", width=10, command=self._save_log).pack(side="left", padx=2)

        quick = ttk.Frame(tab, padding=(8, 0, 8, 8))
        quick.pack(fill="x")
        for cmd in ("help", "tools", "info", "status wifi.scan", "status ble.scan", "status evilportal"):
            ttk.Button(quick, text=cmd, command=lambda x=cmd: self.send_cmd(x)).pack(side="left", padx=2)
        ttk.Label(quick, text="（一行最多 8 个参数 / 192 字节，固件限制）", style="Dim.TLabel").pack(side="left", padx=8)

    # ---------------- 连接管理 ----------------
    def refresh_ports(self, select=None):
        ports = list_ports()
        vals = [d for d, _ in ports]
        self.port_cb["values"] = vals
        if select and select in vals:
            self.port_var.set(select)
        elif not self.port_var.get() and vals:
            self.port_var.set(vals[0])
        self.set_status("发现 %d 个串口" % len(vals) if vals else "未发现串口，插入设备后点“刷新”")

    def toggle_connect(self):
        if self.device is not None:
            self.disconnect("已断开")
            return
        dev = self.port_var.get().strip()
        if not dev:
            self.set_status("请先选择串口，或点“自动检测”")
            return
        self.try_connect(dev)

    def try_connect(self, dev):
        try:
            port = open_serial(dev)
        except SerialError as e:
            self.set_status(str(e))
            return False
        buf = b""
        try:
            port.write(b"\r\ninfo\r\n")
            t0 = time.time()
            while time.time() - t0 < 1.5 and b"INFO:" not in buf:
                buf += port.read(4096, 0.1)
        except Exception as e:
            try:
                port.close()
            except Exception:
                pass
            self.set_status("串口错误：%s" % e)
            return False
        text = buf.decode("utf-8", "replace")
        if "INFO:" not in text and "ChimeraC5" not in text:
            try:
                port.close()
            except Exception:
                pass
            self.set_status("%s 无 ChimeraC5 响应（确认端口正确、已烧录固件、串口被其他程序占用？）" % dev)
            return False
        self.device = Device(port, initial=buf)
        self.port_name = dev
        self.conn_btn.configure(text="断开")
        self.conn_lbl.configure(text="已连接 %s" % dev, foreground=self.C["good"])
        self.log("已连接 %s" % dev, "ok")
        self._refresh_all_buttons()
        self._set_buf = {}
        self._set_queue = []
        try:
            self.device.send("tools")
            self.device.send("get")
        except Exception:
            pass
        return True

    def disconnect(self, reason="未连接"):
        if self.device is not None:
            self.device.close()
            self.device = None
        self.port_name = None
        self.tools_running.clear()
        self.conn_btn.configure(text="连接")
        self.conn_lbl.configure(text=reason, foreground=self.C["dim"])
        self._refresh_all_buttons()
        self.set_status(reason)

    def auto_detect(self):
        self.set_status("自动检测中…（逐个串口发 info 探测）")
        threading.Thread(target=self._auto_worker, daemon=True).start()

    def _auto_worker(self):
        dev, _text = autodetect()
        self.root.after(0, lambda: self._auto_done(dev))

    def _auto_done(self, dev):
        if not dev:
            self.set_status("未找到 ChimeraC5 设备（检查 USB 线、驱动，或直接选串口手动连接）")
            return
        self.refresh_ports(select=dev)
        self.set_status("检测到设备：%s，正在连接…" % dev)
        if self.device is None:
            self.try_connect(dev)

    # ---------------- 命令与工具控制 ----------------
    def set_status(self, text):
        self.status_var.set(text)

    def send_cmd(self, line):
        line = line.strip()
        if not line:
            return
        if self.device is None:
            self.set_status("未连接设备")
            return
        if len(line) > 190 or len(line.split()) > 8:
            self.set_status("超过固件限制（一行 8 个参数 / 192 字节）")
            return
        try:
            self.device.send(line)
        except Exception as e:
            self.set_status("发送失败：%s" % e)
            return
        self.log(">>> " + line, "tx")

    def _send_entry(self):
        line = self.cmd_entry.get().strip()
        if line:
            self.send_cmd(line)
            self.cmd_entry.delete(0, "end")

    def _start_tool(self, tool, cmd, st_text="启动中…"):
        if self.device is None:
            self.set_status("未连接设备")
            return
        if len(cmd) > 190 or len(cmd.split()) > 8:
            self.set_status("命令超过固件限制（8 个参数 / 192 字节）")
            return
        try:
            self.device.send(cmd)
        except Exception as e:
            self.set_status("发送失败：%s" % e)
            return
        self.log(">>> " + cmd, "tx")
        self.tools_running.add(tool)
        ui = self.tool_ui.get(tool)
        if ui:
            ui["st"].configure(text=st_text, foreground=self.C["warn"])
        self._refresh_all_buttons()
        self.set_status("%s：已发送启动命令" % TOOL_LABEL.get(tool, tool))

    def _stop_tool(self, tool):
        if self.device is None:
            return
        self.send_cmd("stop %s" % tool)
        self.set_status("%s：已发送停止命令" % TOOL_LABEL.get(tool, tool))

    def _refresh_tool_ui(self, tool):
        ui = self.tool_ui.get(tool)
        if not ui:
            return
        running = tool in self.tools_running
        connected = self.device is not None
        can_start = connected and (not running) and ((not ui["active"]) or self.auth_var.get())
        ui["start"].state(["!disabled"] if can_start else ["disabled"])
        ui["stop"].state(["!disabled"] if (connected and running) else ["disabled"])

    def _refresh_all_buttons(self):
        for tool in list(self.tool_ui):
            self._refresh_tool_ui(tool)

    # ---------------- 工具按钮回调 ----------------
    def deauth_start(self):
        bssid = self.tgt_bssid.get().strip().lower()
        ch = self.tgt_ch.get().strip()
        band = self.tgt_band.get().strip()
        secs = self.deauth_secs.get().strip() or "30"
        client = self.deauth_client.get().strip().lower()
        if not MAC_RE.match(bssid):
            self.set_status("Deauth：BSSID 格式应为 aa:bb:cc:dd:ee:ff")
            return
        if not ch.isdigit() or band not in ("2.4g", "5g"):
            self.set_status("Deauth：信道或频段无效")
            return
        cmd = "run wifi.deauth %s %s %s %s" % (bssid, ch, band, secs)
        if client:
            if not MAC_RE.match(client):
                self.set_status("Deauth：Client MAC 格式错误")
                return
            cmd += " client=" + client
        cmd += " --authorized"
        self._start_tool("wifi.deauth", cmd)

    def beacon_start(self):
        # 固件参数顺序：ch secs interval_ms [mode 0|1]
        mode = self.beacon_mode.get().split()[0]
        ch = self.beacon_ch.get().strip()
        secs = self.beacon_secs.get().strip()
        itv = self.beacon_int.get().strip()
        cmd = "run wifi.beacon %s %s %s %s --authorized" % (ch, secs, itv, mode)
        self._start_tool("wifi.beacon", cmd)

    def probeflood_start(self):
        mode = self.pf_mode.get().split()[0]
        ch = self.pf_ch.get().strip()
        secs = self.pf_secs.get().strip() or "30"
        itv = self.pf_int.get().strip() or "10"
        cmd = "run wifi.probeflood %s %s %s %s --authorized" % (ch, secs, itv, mode)
        self._start_tool("wifi.probeflood", cmd)

    def authflood_start(self):
        bssid = self.tgt_bssid.get().strip().lower()
        ch = self.tgt_ch.get().strip()
        band = self.tgt_band.get().strip()
        secs = self.af_secs.get().strip() or "30"
        if not MAC_RE.match(bssid):
            self.set_status("Auth 泛洪：先选目标或填写 BSSID")
            return
        if not ch.isdigit() or band not in ("2.4g", "5g"):
            self.set_status("Auth 泛洪：信道或频段无效")
            return
        cmd = "run wifi.authflood %s %s %s %s --authorized" % (bssid, ch, band, secs)
        self._start_tool("wifi.authflood", cmd)

    def eapol_start(self):
        bssid = self.tgt_bssid.get().strip().lower()
        ch = self.tgt_ch.get().strip()
        band = self.tgt_band.get().strip()
        secs = self.eapol_secs.get().strip() or "60"
        if not MAC_RE.match(bssid):
            self.set_status("EAPOL：先选目标或填写 BSSID")
            return
        cmd = "run wifi.eapol %s %s %s %s" % (bssid, ch, band, secs)
        self._start_tool("wifi.eapol", cmd)

    def detect_start(self):
        self._start_tool("detect.deauth", "run detect.deauth %s" % self.detect_ch.get().strip())

    def monitor_start(self):
        self._start_tool("wifi.monitor", "run wifi.monitor %s" % self.monitor_ch.get().strip())

    def blespam_start(self):
        mode = self.blespam_mode.get().split()[0]
        secs = self.blespam_secs.get().strip()
        self._start_tool("ble.spam", "run ble.spam %s %s --authorized" % (mode, secs))

    # ---------------- 目标选择 ----------------
    def _fill_targets(self):
        disp = []
        self._target_map = {}
        for a in sorted(self.aps.values(), key=lambda x: -int(x.get("rssi", -100))):
            ssid = a.get("ssid") or "(隐藏)"
            key = "%s | %s | ch%s | %s | %sdBm" % (ssid, a.get("bssid"), a.get("ch"), a.get("band"), a.get("rssi"))
            self._target_map[key] = a
            disp.append(key)
        self.target_cb["values"] = disp
        cur = self.target_var.get()
        if cur not in disp:
            if disp and not self.tgt_bssid.get().strip():
                self.target_var.set(disp[0])
                self._on_target_selected()
            else:
                self.target_var.set("")

    def _on_target_selected(self, _evt=None):
        ap = self._target_map.get(self.target_var.get())
        if not ap:
            return
        band = "5g" if str(ap.get("band", "")).lower().startswith("5") else "2.4g"
        self._set_target(ap.get("bssid", ""), str(ap.get("ch", "")), band)

    def _set_target(self, bssid, ch, band):
        self.tgt_bssid.delete(0, "end")
        self.tgt_bssid.insert(0, str(bssid))
        self.tgt_ch.delete(0, "end")
        self.tgt_ch.insert(0, str(ch))
        self.tgt_band.set("5g" if band == "5g" else "2.4g")
        for key, ap in self._target_map.items():
            if ap.get("bssid") == bssid:
                self.target_var.set(key)
                break

    def _on_scan_select(self, _evt=None):
        sel = self.scan_tree.selection()
        if not sel:
            return
        vals = self.scan_tree.item(sel[0], "values")
        if len(vals) >= 4:
            band = "5g" if str(vals[3]).lower().startswith("5") else "2.4g"
            self._set_target(vals[1], vals[2], band)
            self.set_status("已选目标 %s（ch%s %s）" % (vals[1], vals[2], band))

    # ---------------- 事件处理 ----------------
    def _poll(self):
        if self.device is not None:
            try:
                while True:
                    kind, payload = self.device.q.get_nowait()
                    if kind == "line":
                        self._on_line(payload)
                    elif kind == "error":
                        self.log("串口错误：%s" % payload, "err")
                        self.disconnect("串口错误，已断开")
                    elif kind == "closed":
                        pass
            except queue.Empty:
                pass
            now = time.time()
            if self.device is not None and now - self._last_status_poll > 1.5:
                self._last_status_poll = now
                for tool in list(self.tools_running):
                    try:
                        self.device.send("status %s" % tool)
                    except Exception:
                        pass
            if self.device is not None and now - self._last_info_poll > 5.0:
                self._last_info_poll = now
                try:
                    self.device.send("info")
                except Exception:
                    pass
        if self.scan_dirty:
            self.scan_dirty = False
            self.render_scan()
        if self.ble_dirty:
            self.ble_dirty = False
            self.render_ble()
        self.root.after(60, self._poll)

    def _on_line(self, text):
        self.log(text)
        if text.startswith("EVT:"):
            self._on_event(text)
            return
        m = re.match(r"^([a-z_]+)=(.*)$", text)
        if m and m.group(1) in SETTING_KEYS:
            self._set_buf[m.group(1)] = m.group(2)
            return
        if text == "get: ok":
            data, self._set_buf = self._set_buf, {}
            if data:
                self._settings_fill(data)
                self.set_status("设置已读取")
            return
        m = re.match(r"^set (\S+): ok$", text)
        if m:
            self.set_status("已写入 %s" % m.group(1))
            return
        if text.startswith("reset: ok"):
            self.set_status("已恢复默认设置（热点项重启后生效）")
            return
        if text.startswith("rebooting..."):
            self.set_status("设备重启中…等待重新枚举后可重新连接")
            return
        if text.startswith("INFO:"):
            try:
                self.device_info = json.loads(text[5:])
                self._render_info()
            except Exception:
                pass
            return
        m = re.match(r"^run (\S+): (\S+)$", text)
        if m:
            tool, res = m.group(1), m.group(2)
            if res != "ESP_OK":
                self.tools_running.discard(tool)
                ui = self.tool_ui.get(tool)
                if ui:
                    ui["st"].configure(text="启动失败: %s" % res, foreground=self.C["bad"])
                self.set_status("%s 启动失败: %s" % (tool, res))
                self._refresh_all_buttons()
            else:
                self.set_status("%s 已启动" % tool)
            return
        m = re.match(r"^(\S+): (idle|running|stopping|done)$", text)
        if m:
            tool, state = m.group(1), m.group(2)
            if tool in self.tools_running and state not in ("running", "stopping"):
                self._tool_state(tool, "done")
            elif tool in self.tools_running and state in ("running", "stopping"):
                ui = self.tool_ui.get(tool)
                if ui:
                    ui["st"].configure(text="运行中…", foreground=self.C["good"])
            return
        if text.startswith("refused:"):
            if "属于主动" in text:
                self.set_status("被设备拒绝：未授权（主动工具需要勾选授权确认）")
            else:
                self.set_status("设备拒绝：" + text[8:].strip())
            return

    def _on_event(self, text):
        rest = text[4:]
        ev, _, payload = rest.partition(":")
        try:
            data = json.loads(payload)
        except Exception:
            data = None
        if ev == "wifi.scan.ap" and isinstance(data, dict):
            bssid = data.get("bssid")
            if bssid:
                self.aps[bssid] = data
                self.scan_dirty = True
        elif ev == "wifi.scan.error":
            err = (data or {}).get("err", "?") if isinstance(data, dict) else "?"
            ui = self.tool_ui.get("wifi.scan")
            if ui:
                ui["st"].configure(text="扫描出错: %s" % err, foreground=self.C["bad"])
        elif ev == "ble.scan.dev" and isinstance(data, dict):
            addr = data.get("addr")
            if addr:
                self.ble[addr] = data
                self.ble_dirty = True
        elif ev == "deauth.stat" and isinstance(data, dict):
            ui = self.tool_ui.get("wifi.deauth")
            if ui:
                ui["st"].configure(text="发送 %s / 失败 %s" % (data.get("sent", 0), data.get("failed", 0)),
                                   foreground=self.C["good"])
        elif ev == "eapol.stat" and isinstance(data, dict):
            for k in ("m1", "m2", "m3", "m4"):
                self.m_labels[k].configure(foreground=self.C["good"] if data.get(k) else self.C["dim"])
            ui = self.tool_ui.get("wifi.eapol")
            if ui:
                txt = "EAPOL 帧 %s" % data.get("frames", 0)
                if data.get("m1") and data.get("m2"):
                    txt += " · 握手完整 (M1+M2)"
                ui["st"].configure(text=txt, foreground=self.C["good"])
        elif ev == "detect.deauth" and isinstance(data, dict):
            self._append_text(self.detect_text, "源 %s  %s reason=%s  rssi=%s  次数=%s" % (
                data.get("src"), data.get("type"), data.get("reason"), data.get("rssi"), data.get("count")))
        elif ev == "monitor.stat" and isinstance(data, dict):
            ui = self.tool_ui.get("wifi.monitor")
            if ui:
                ui["st"].configure(
                    text="总 %s | 管理 %s | 控制 %s | 数据 %s | Beacon %s | Probe %s | Deauth %s" % (
                        data.get("total", 0), data.get("mgmt", 0), data.get("ctrl", 0), data.get("data", 0),
                        data.get("beacon", 0), data.get("probe", 0), data.get("deauth", 0)),
                    foreground=self.C["good"])
        elif ev == "evilportal.cred" and isinstance(data, dict):
            self._append_text(self.portal_text, "#%s 用户: %s" % (data.get("count", "?"), data.get("user", "")))
        elif ev == "evilportal.state" and isinstance(data, dict):
            ui = self.tool_ui.get("evilportal")
            if ui:
                ui["st"].configure(text="运行中 · 热点 %s" % data.get("ssid", "Free_WiFi"), foreground=self.C["good"])
        elif ev == "task.state" and isinstance(data, dict):
            self._tool_state(data.get("tool"), data.get("state"))

    def _tool_state(self, tool, state):
        if tool not in TOOL_LABEL:
            return
        ui = self.tool_ui.get(tool)
        if state in ("done", "cancelled", "error"):
            self.tools_running.discard(tool)
            if ui:
                if state == "done":
                    txt = "已完成"
                    if tool == "wifi.eapol" and self.m_labels["m2"].cget("fg") == self.C["good"]:
                        txt += " · 握手完整 (M1+M2)"
                elif state == "error":
                    txt = "出错（驱动拒绝或初始化失败）"
                else:
                    txt = "已取消"
                ui["st"].configure(text=txt, foreground=self.C["bad"] if state == "error" else self.C["good"])
            self._refresh_all_buttons()
        elif state == "running":
            self.tools_running.add(tool)
            self._refresh_all_buttons()

    # ---------------- 视图渲染 ----------------
    def _render_info(self):
        info = self.device_info
        up = int(info.get("up", 0) or 0)
        self.info_vars["名称"].set(str(info.get("name", "–")))
        self.info_vars["固件版本"].set(str(info.get("ver", "–")))
        self.info_vars["芯片"].set("%s rev %s" % (info.get("chip", "–"), info.get("rev", "?")))
        self.info_vars["核心数"].set(str(info.get("cores", "–")))
        self.info_vars["空闲堆"].set("%s B" % info.get("heap", "–"))
        self.info_vars["历史最低堆"].set("%s B" % info.get("min_heap", "–"))
        self.info_vars["运行时间"].set(self._fmt_up(up))
        self.dev_lbl.configure(text="%s %s" % (info.get("name", ""), info.get("ver", "")))

    @staticmethod
    def _fmt_up(sec):
        h = sec // 3600
        m = (sec % 3600) // 60
        s = sec % 60
        if h:
            return "%dh %dm" % (h, m)
        if m:
            return "%dm %ds" % (m, s)
        return "%ds" % s

    def render_scan(self):
        if not hasattr(self, "scan_tree"):
            return
        for iid in self.scan_tree.get_children():
            self.scan_tree.delete(iid)
        aps = list(self.aps.values())
        n24 = n5 = 0
        best = None
        for a in aps:
            if str(a.get("band", "")).lower().startswith("5"):
                n5 += 1
            else:
                n24 += 1
            if best is None or int(a.get("rssi", -100)) > int(best.get("rssi", -100)):
                best = a
        self.scan_sum["2.4 GHz"].set(str(n24))
        self.scan_sum["5 GHz"].set(str(n5))
        self.scan_sum["合计"].set(str(len(aps)))
        self.scan_sum["最强信号"].set("%s dBm" % best.get("rssi") if best else "–")
        q = self.scan_q.get().strip().lower()
        for a in sorted(aps, key=lambda x: -int(x.get("rssi", -100))):
            ssid = a.get("ssid") or "(隐藏)"
            bssid = str(a.get("bssid", ""))
            auth = str(a.get("auth", ""))
            if a.get("wpa3"):
                auth += " · WPA3"
            if a.get("owe"):
                auth += " · OWE"
            if q and q not in (ssid + " " + bssid + " " + auth).lower():
                continue
            self.scan_tree.insert("", "end", values=(ssid, bssid, a.get("ch", ""), a.get("band", ""),
                                                     a.get("rssi", ""), auth))
        self._fill_targets()

    def render_ble(self):
        if not hasattr(self, "ble_tree"):
            return
        for iid in self.ble_tree.get_children():
            self.ble_tree.delete(iid)
        devs = sorted(self.ble.values(), key=lambda x: -int(x.get("rssi", -100)))
        self.ble_cnt.set("发现设备：%d" % len(devs))
        for d in devs:
            name = d.get("name") or "(无名称)"
            t = d.get("type")
            tname = "公共" if t == 0 else ("随机" if t == 1 else str(t))
            self.ble_tree.insert("", "end", values=(name, d.get("addr", ""), tname, d.get("rssi", "")))

    # ---------------- 日志 ----------------
    def log(self, text, tag=None):
        if not hasattr(self, "log_text"):
            return
        ts = time.strftime("%H:%M:%S")
        self.log_text.configure(state="normal")
        self.log_text.insert("end", "[%s] %s\n" % (ts, text), (tag,) if tag else ())
        lines = int(self.log_text.index("end-1c").split(".")[0])
        if lines > 1500:
            self.log_text.delete("1.0", "%d.0" % (lines - 1000))
        self.log_text.see("end")
        self.log_text.configure(state="disabled")

    def _append_text(self, widget, line, max_lines=60):
        widget.configure(state="normal")
        widget.insert("end", line + "\n")
        lines = int(widget.index("end-1c").split(".")[0])
        if lines > max_lines:
            widget.delete("1.0", "%d.0" % (lines - max_lines + 10))
        widget.see("end")
        widget.configure(state="disabled")

    def _clear_log(self):
        self.log_text.configure(state="normal")
        self.log_text.delete("1.0", "end")
        self.log_text.configure(state="disabled")

    def _save_log(self):
        path = filedialog.asksaveasfilename(defaultextension=".log", initialfile="chimera-c5.log",
                                            title="保存日志")
        if not path:
            return
        try:
            with open(path, "w", encoding="utf-8") as f:
                f.write(self.log_text.get("1.0", "end"))
            self.set_status("日志已保存：%s" % path)
        except OSError as e:
            self.set_status("保存失败：%s" % e)

    def on_close(self):
        if self.device is not None:
            self.device.close()
        self.root.destroy()


# ======================================================================
# 入口
# ======================================================================

def _cli_probe():
    ports = list_ports()
    print("串口列表：")
    if not ports:
        print("  （无）")
    for dev, desc in ports:
        ok, text = probe_device(dev)
        info = ""
        for ln in text.splitlines():
            if ln.startswith("INFO:"):
                info = "  " + ln
        print("  %-16s %-14s %s%s" % (dev, desc, "ChimeraC5" if ok else "无响应", ("\n" + info) if info else ""))
    return 0


def _cli_info(dev):
    try:
        port = open_serial(dev)
    except SerialError as e:
        print(e)
        return 1
    port.write(b"\r\ninfo\r\n")
    buf = b""
    t0 = time.time()
    while time.time() - t0 < 2.0:
        buf += port.read(4096, 0.1)
        if b"INFO:" in buf:
            break
    port.close()
    print(buf.decode("utf-8", "replace"))
    return 0 if b"INFO:" in buf else 1


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    if not argv:
        root = tk.Tk()
        App(root)
        root.mainloop()
        return 0
    if argv[0] == "--probe":
        return _cli_probe()
    if argv[0] == "--info" and len(argv) >= 2:
        return _cli_info(argv[1])
    print("用法：chimera_ctl.py [--probe] [--info <串口设备>]")
    return 0


if __name__ == "__main__":
    sys.exit(main())
