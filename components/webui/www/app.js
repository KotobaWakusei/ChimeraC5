(() => {
  'use strict';

  const $ = id => document.getElementById(id);
  const esc = s => String(s).replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
  const rssiClass = r => r >= -60 ? 'r0' : (r >= -75 ? 'r1' : 'r2');
  const authClass = a => a.wpa3 ? 'wpa3' : (a.owe ? 'owe' : '');

  /* ================= 多语言（默认中文） ================= */
  const I18N = {
    zh: {
      'brand.tag': 'ESP32-C5 · Wi-Fi 2.4/5G + BLE · 仅限授权网络',
      'nav.scan': '扫描', 'nav.ble': '蓝牙', 'nav.settings': '设置', 'nav.about': '关于',
      'sys.cpu': 'CPU', 'sys.mem': '内存', 'sys.up': '运行',
      'sys.temp': '温度',
      'scan.start': '扫描 Wi-Fi（2.4G + 5G）', 'scan.stop': '停止',
      'scan.idle': '就绪', 'scan.starting': '正在启动扫描…',
      'scan.running': '扫描中…（切 5 GHz 时热点会短暂断开）', 'scan.done': '扫描完成',
      'scan.disconnected': '连接断开，正在重连…', 'scan.fail': '启动失败：', 'scan.reconnected': '已重新连接，已刷新数据',
      'scan.k24': '2.4 GHz', 'scan.k5': '5 GHz', 'scan.total': '合计', 'scan.strongest': '最强信号',
      'scan.search': '搜索 SSID / BSSID / 加密…', 'scan.band.all': '全部频段',
      'scan.sort.rssi': '信号最强优先', 'scan.sort.ch': '按信道', 'scan.sort.ssid': '按 SSID',
      'th.ssid': 'SSID', 'th.bssid': 'BSSID', 'th.ch': '信道', 'th.band': '频段', 'th.signal': '信号', 'th.auth': '加密',
      'scan.empty': '暂无数据，点击“扫描 Wi-Fi”', 'scan.nomatch': '没有匹配的结果', 'scan.hidden': '(隐藏)',
      'scan.note': '设备只有一根射频：扫到 5 GHz 那几秒热点会短暂断开，页面会自动重连；扫完自动回到 2.4 GHz。主动/被动扫描与每信道驻留时间可在「设置」里调整。',
      'ble.start': '扫描 BLE 设备', 'ble.stop': '停止',
      'ble.idle': '就绪', 'ble.starting': '正在启动扫描…', 'ble.running': '扫描中…', 'ble.done': '扫描完成', 'ble.fail': '启动失败：',
      'ble.count': '发现设备',
      'th.name': '名称', 'th.addr': 'MAC 地址', 'th.addrtype': '地址类型', 'th.rssi': '信号',
      'ble.empty': '暂无数据，点击“扫描 BLE 设备”', 'ble.nomatch': '没有匹配的结果',
      'ble.public': '公共', 'ble.random': '随机', 'ble.noname': '(无名称)',
      'ble.search': '搜索名称 / MAC…',
      'ble.note': '被动扫描（只听广播，不发起连接）；时长在「设置」里调整，默认 8 秒。BLE 与 Wi-Fi 共用射频，请不要同时运行。',
      'set.group.ap': '热点（SoftAP）', 'set.group.scan': 'Wi-Fi 扫描', 'set.group.ble': 'BLE 扫描',
      'set.group.atk': '主动测试参数（仅授权网络，保存后下次启动工具生效）', 'set.group.ui': '界面与语言',
      'set.deauth_burst': 'Deauth 每轮帧数（1–32）', 'set.deauth_interval': 'Deauth 每轮间隔（ms，10–2000）',
      'set.deauth_reason': 'Deauth reason code（1–127，默认 7）', 'set.beacon_interval': 'Beacon 泛洪默认间隔（ms，10–1000）',
      'set.deauth_rot': 'Deauth 每帧轮换 reason（1/3/6/7/8，默认关；部分客户端只对特定 reason 响应）',
      'set.beacon_rsn': 'Beacon 伪 AP 伪装 WPA2 加密（带 RSN IE，默认开；关闭则为开放网络）',
      'set.ble_spam_ms': 'BLE 刷屏广播间隔（ms，10–1000）', 'set.led_bright': '板载 LED 亮度（0–100%，保存后立即生效）', 'set.group.led': '板载 LED 状态灯',
      'set.group.boot': '开机与按键', 'set.boot_scan': '开机自动扫描 Wi-Fi + 蓝牙（重启后生效）',
      'set.group.thermal': '热保护（重启后生效）', 'set.thermal_thr': '热降速阈值（°C，20–100，默认 80）',
      'set.thermal_stop': '过热中止阈值（°C，21–110，默认 90，须大于降速阈值）',
      'set.button_note': '板载 BOOT 按键（GPIO28）：每按一次开/关不限时的 Beacon 假 Wi-Fi；再次按下停止。RESET 为硬件复位键。信标信道优先取上次扫描中信号最强的 2.4GHz AP，否则使用 AP 信道设置。',
      'set.ap_ssid': 'AP 名称（留空 = 自动 ChimeraC5-XXXX）', 'set.ap_ssid.ph': '自动（ChimeraC5-XXXX）',
      'set.ap_pass': 'AP 密码（8–63 个 ASCII 可见字符）', 'set.ap_auth': 'AP 加密方式',
      'auth.open': '开放网络（无密码）', 'auth.wpa2': '仅 WPA2-PSK',
      'auth.wpa2_wpa3': 'WPA2/WPA3 过渡模式（推荐）', 'auth.wpa3': 'WPA3-Personal / SAE（强制 PMF）',
      'set.ap_channel': 'AP 信道（2.4 GHz，1–13）', 'set.ap_max_conn': 'AP 最大连接数（1–4）',
      'set.ap_hidden': '隐藏 AP（不广播 SSID）',
      'set.scan_active': '主动扫描（发 Probe Request；关闭则为被动只听）', 'set.scan_hidden': '报告中包含隐藏 SSID',
      'set.scan_min': '每信道最短驻留（ms，20–500）', 'set.scan_max': '每信道最长驻留（ms，40–1000，需 ≥ 最短驻留）',
      'set.ble_sec': 'BLE 扫描时长（秒，2–60）',
      'set.ui_lang': '界面语言（默认中文）', 'set.ui_refresh': '状态刷新间隔（ms，500–5000）',
      'set.save': '保存设置', 'set.reset': '恢复默认并保存', 'set.reboot': '重启设备',
      'set.reboot.confirm': '确定重启设备？当前连接会断开，约几秒后恢复。',
      'set.reboot.sent': '设备正在重启…请稍候重新连接热点',
      'set.reset.confirm': '恢复为默认设置并立即保存？',
      'set.saving': '保存中…', 'set.saved': '已保存（热点设置在射频空闲时立即生效；界面与 LED 设置已生效）',
      'set.fail': '保存失败：', 'set.read_fail': '读取设置失败', 'set.conn_fail': '保存失败：连接错误',
      'set.note': '设置存入 NVS（掉电不丢）。AP 名称 / 密码 / 加密方式（含 WPA3）/ 信道 / 最大连接数 / 隐藏、扫描模式与驻留时间、BLE 时长在重启后生效；语言与刷新间隔保存后立即生效。',
      'about.name': '名称', 'about.version': '版本', 'about.chip': '芯片', 'about.idf': 'ESP-IDF',
      'about.mac_sta': 'STA MAC', 'about.mac_ap': 'AP MAC', 'about.ap_ssid': '当前热点 SSID', 'about.ap_auth': '当前热点加密',
      'about.free_heap': '空闲堆内存', 'about.min_heap': '历史最低空闲堆', 'about.largest': '最大连续块',
      'about.tasks': '任务数', 'about.uptime': '运行时间', 'about.tools': '工具',
      'about.api': 'API',
      'about.legal': 'ChimeraC5 — ESP32-C5 双频无线安全固件。仅限你自己的网络或已获得书面授权的目标；请遵守当地法律。',
      'about.loading': '加载中…', 'about.read_fail': '加载失败',
      'nav.attack': '攻击',
      'atk.auth': '我确认仅对自有或已获书面授权的网络/设备执行测试，并自行承担全部法律责任',
      'atk.target': '目标（来自 Wi-Fi 扫描结果）', 'atk.target.none': '（暂无目标，请先到“扫描”页扫描 Wi-Fi）',
      'atk.client': 'Client MAC（留空 = 广播）', 'atk.secs': '秒（0=持续）',
      'atk.start': '启动', 'atk.stop': '停止',
      'atk.sec.wifi': 'Wi-Fi 主动攻击（仅授权网络）', 'atk.sec.mon': 'Wi-Fi 监听与检测（被动，不发送帧）', 'atk.sec.ble': '蓝牙（BLE）攻击（仅授权设备）',
      'atk.deauth': 'Deauth 去认证', 'atk.beacon': 'Beacon 泛洪',
      'atk.probeflood': 'Probe 泛洪', 'atk.probeflood.hint': '信道 / 模式 / 间隔 ms / 秒（每帧随机源 MAC）',
      'atk.authflood': 'Auth 泛洪', 'atk.authflood.desc': '向目标 AP 连发 Open System 认证帧（随机客户端 MAC）',
      'atk.beacon.m0': '随机 SSID', 'atk.beacon.m1': '预设 SSID 列表', 'atk.beacon.hint': '信道 / 模式 / 间隔 ms / 秒（信道 1–14 = 2.4G，32–177 = 5G）',
      'atk.portal': 'Evil Portal 钓鱼门户', 'atk.portal.desc': '开放热点 Free_WiFi + DNS 劫持 + 登录页', 'atk.portal.none': '暂无捕获',
      'atk.eapol': 'EAPOL 握手抓包', 'atk.eapol.desc': '被动监听目标 AP 的 WPA 四次握手（不发送任何帧）',
      'atk.detect': 'Deauth 检测', 'atk.ch.hint': '信道（0=当前 AP）', 'atk.detect.empty': '暂无 Deauth/Disassoc 帧',
      'atk.monitor': '全帧监听', 'atk.blespam': 'BLE 广播刷屏', 'atk.ble.m0': '混合轮换（Apple/Android/Samsung/Windows）',
      'atk.ble.m5': 'AirTag / FindMy 风格', 'atk.ble.m6': '随机设备名广播',
      'atk.ibeacon': 'iBeacon 泛洪（随机 UUID）', 'atk.eddystone': 'Eddystone-URL 泛洪', 'atk.connectflood': 'BLE 连接风暴（可连接广播）', 'atk.drop': '蓝牙连接打断（自动连接并断开）', 'atk.jammer': 'BLE 广播阻塞（最小间隔持续广播）', 'atk.adv': '高级选项（默认已填好，一般不用改）',
      'spec.title': '2.4GHz 频谱分析（信道活动）', 'spec.start': '开始频谱', 'spec.running': '扫描中…', 'spec.done': '已完成', 'spec.idle': '空闲', 'spec.offline': '连接断开',
      'atk.note': '同一时间只能运行一个占用射频的任务（扫描 / 攻击 / 监听），其余会提示 busy。切换信道或启动热点（Evil Portal）会让当前 WebUI 热点短暂断开。Wi-Fi 扫描结果会作为“目标”下拉列表的来源。芯片温度达到热阈值时（默认 ≥80°C 间隔×4 降速、≥90°C 自动中止，可在「设置 → 热保护」调整）Wi-Fi/BLE 主动工具自动降速或中止（EVT:thermal）；顶栏显示当前温度。',
      'atk.need_auth': '请先勾选授权确认', 'atk.need_target': '请先选择一个目标', 'atk.fail': '失败：',
      'atk.st.idle': '待机', 'atk.st.run': '运行中', 'atk.st.done': '已完成', 'atk.st.sending': '发送中', 'atk.st.cooling': '冷却中…', 'atk.st.offline': '连接断开',
      'atk.frames': '帧', 'atk.errors': '失败', 'atk.cred_user': '用户', 'atk.cred_pass': '密码',
      'atk.eapol.complete': '握手完整', 'atk.mon.total': '总帧', 'atk.mon.mgmt': '管理', 'atk.mon.ctrl': '控制',
      'atk.mon.data': '数据', 'atk.mon.beacon': 'Beacon', 'atk.mon.probe': 'Probe', 'atk.mon.deauth': 'Deauth',
      'atk.mon.disassoc': 'Disassoc', 'atk.mon.eapol': 'EAPOL',
      'atk.pcap.dl': '下载 PCAP（Wireshark）', 'atk.pcap.n': '已抓 {n} 帧（保留最近 64 帧，每帧最多 240 字节）',
      'about.download': '下载桌面控制软件（Windows / Linux / macOS 串口 GUI）'
    },
    en: {
      'brand.tag': 'ESP32-C5 · Wi-Fi 2.4/5G + BLE · Authorized networks only',
      'nav.scan': 'Scan', 'nav.ble': 'Bluetooth', 'nav.settings': 'Settings', 'nav.about': 'About',
      'sys.cpu': 'CPU', 'sys.mem': 'RAM', 'sys.up': 'Uptime',
      'sys.temp': 'Temp',
      'scan.start': 'Scan Wi-Fi (2.4G + 5G)', 'scan.stop': 'Stop',
      'scan.idle': 'Ready', 'scan.starting': 'Starting scan…',
      'scan.running': 'Scanning… (AP drops briefly while switching to 5 GHz)', 'scan.done': 'Scan complete',
      'scan.disconnected': 'Connection lost, reconnecting…', 'scan.fail': 'Start failed: ', 'scan.reconnected': 'Reconnected, data refreshed',
      'scan.k24': '2.4 GHz', 'scan.k5': '5 GHz', 'scan.total': 'Total', 'scan.strongest': 'Strongest',
      'scan.search': 'Search SSID / BSSID / auth…', 'scan.band.all': 'All bands',
      'scan.sort.rssi': 'Strongest RSSI first', 'scan.sort.ch': 'By channel', 'scan.sort.ssid': 'By SSID',
      'th.ssid': 'SSID', 'th.bssid': 'BSSID', 'th.ch': 'Ch', 'th.band': 'Band', 'th.signal': 'Signal', 'th.auth': 'Auth',
      'scan.empty': 'No data yet — tap Scan Wi-Fi', 'scan.nomatch': 'No matching results', 'scan.hidden': '(hidden)',
      'scan.note': 'Single radio: the AP briefly drops while scanning 5 GHz and the page reconnects automatically; it returns to 2.4 GHz afterwards. Active/passive mode and per-channel dwell time can be tuned in Settings.',
      'ble.start': 'Scan BLE devices', 'ble.stop': 'Stop',
      'ble.idle': 'Ready', 'ble.starting': 'Starting scan…', 'ble.running': 'Scanning…', 'ble.done': 'Scan complete', 'ble.fail': 'Start failed: ',
      'ble.count': 'Devices found',
      'th.name': 'Name', 'th.addr': 'MAC address', 'th.addrtype': 'Addr type', 'th.rssi': 'Signal',
      'ble.empty': 'No data yet — tap Scan BLE', 'ble.nomatch': 'No matching results',
      'ble.public': 'Public', 'ble.random': 'Random', 'ble.noname': '(no name)',
      'ble.search': 'Search name / MAC…',
      'ble.note': 'Passive scan (listens to advertisements only, never connects); duration is set in Settings (default 8 s). BLE and Wi-Fi share the radio — do not run them at the same time.',
      'set.group.ap': 'Hotspot (SoftAP)', 'set.group.scan': 'Wi-Fi scan', 'set.group.ble': 'BLE scan',
      'set.group.atk': 'Active test parameters (authorized networks only; applied on next tool start)', 'set.group.ui': 'Interface & language',
      'set.deauth_burst': 'Deauth frames per round (1–32)', 'set.deauth_interval': 'Deauth round interval (ms, 10–2000)',
      'set.deauth_reason': 'Deauth reason code (1–127, default 7)', 'set.beacon_interval': 'Beacon flood default interval (ms, 10–1000)',
      'set.deauth_rot': 'Rotate Deauth reason per frame (1/3/6/7/8, default off; some clients only react to specific reasons)',
      'set.beacon_rsn': 'Beacon fake APs advertise WPA2 (RSN IE, default on; off = open network)',
      'set.ble_spam_ms': 'BLE spam advertising interval (ms, 10–1000)', 'set.led_bright': 'Onboard LED brightness (0–100%, applies immediately)', 'set.group.led': 'Onboard LED',
      'set.group.boot': 'Boot & button', 'set.boot_scan': 'Scan Wi-Fi + BLE automatically at boot (applies after reboot)',
      'set.group.thermal': 'Thermal protection (applies after reboot)', 'set.thermal_thr': 'Throttle threshold (°C, 20–100, default 80)',
      'set.thermal_stop': 'Stop threshold (°C, 21–110, default 90, must exceed throttle)',
      'set.button_note': 'Onboard BOOT button (GPIO28): each press toggles an unlimited Beacon fake-Wi-Fi flood; press again to stop. RESET is a hardware reset. Beacon channel prefers the strongest 2.4 GHz AP from the last scan, otherwise the AP channel setting.',
      'set.ap_ssid': 'AP name (empty = auto ChimeraC5-XXXX)', 'set.ap_ssid.ph': 'Auto (ChimeraC5-XXXX)',
      'set.ap_pass': 'AP password (8–63 ASCII chars)', 'set.ap_auth': 'AP security mode',
      'auth.open': 'Open network (no password)', 'auth.wpa2': 'WPA2-PSK only',
      'auth.wpa2_wpa3': 'WPA2/WPA3 transition (recommended)', 'auth.wpa3': 'WPA3-Personal / SAE (PMF required)',
      'set.ap_channel': 'AP channel (2.4 GHz, 1–13)', 'set.ap_max_conn': 'Max AP clients (1–4)',
      'set.ap_hidden': 'Hide AP (do not broadcast SSID)',
      'set.scan_active': 'Active scan (sends Probe Requests; off = passive listen)', 'set.scan_hidden': 'Include hidden SSIDs in results',
      'set.scan_min': 'Min dwell per channel (ms, 20–500)', 'set.scan_max': 'Max dwell per channel (ms, 40–1000, >= min)',
      'set.ble_sec': 'BLE scan duration (s, 2–60)',
      'set.ui_lang': 'Interface language (default Chinese)', 'set.ui_refresh': 'Refresh interval (ms, 500–5000)',
      'set.save': 'Save settings', 'set.reset': 'Reset to defaults', 'set.reboot': 'Reboot device',
      'set.reboot.confirm': 'Reboot now? The connection will drop and recover in a few seconds.',
      'set.reboot.sent': 'Rebooting… reconnect to the hotspot shortly',
      'set.reset.confirm': 'Reset all settings to defaults and save?',
      'set.saving': 'Saving…', 'set.saved': 'Saved (AP settings apply immediately while radio is idle; UI & LED settings applied now)',
      'set.fail': 'Save failed: ', 'set.read_fail': 'Failed to load settings', 'set.conn_fail': 'Save failed: connection error',
      'set.note': 'Stored in NVS (survives power loss). AP name / password / security (incl. WPA3) / channel / max clients / hidden, scan mode & dwell time, BLE duration apply after reboot; language & refresh interval apply immediately after saving.',
      'about.name': 'Name', 'about.version': 'Version', 'about.chip': 'Chip', 'about.idf': 'ESP-IDF',
      'about.mac_sta': 'STA MAC', 'about.mac_ap': 'AP MAC', 'about.ap_ssid': 'Active AP SSID', 'about.ap_auth': 'Active AP auth',
      'about.free_heap': 'Free heap', 'about.min_heap': 'Min free heap ever', 'about.largest': 'Largest free block',
      'about.tasks': 'Tasks', 'about.uptime': 'Uptime', 'about.tools': 'Tool',
      'about.api': 'API',
      'about.legal': 'ChimeraC5 — dual-band wireless security firmware for ESP32-C5. Use only on networks you own or have written permission to test; obey local laws.',
      'about.loading': 'Loading…', 'about.read_fail': 'Load failed',
      'nav.attack': 'Attack',
      'atk.auth': 'I confirm I will only test networks/devices I own or have written authorization for, and accept full legal responsibility',
      'atk.target': 'Target (from Wi-Fi scan)', 'atk.target.none': '(no target — scan Wi-Fi first)',
      'atk.client': 'Client MAC (empty = broadcast)', 'atk.secs': 'sec (0 = continuous)',
      'atk.start': 'Start', 'atk.stop': 'Stop',
      'atk.sec.wifi': 'Wi-Fi active attacks (authorized networks only)', 'atk.sec.mon': 'Wi-Fi monitoring & detection (passive, sends nothing)', 'atk.sec.ble': 'Bluetooth (BLE) attacks (authorized devices only)',
      'atk.deauth': 'Deauth', 'atk.beacon': 'Beacon flood',
      'atk.probeflood': 'Probe flood', 'atk.probeflood.hint': 'ch / mode / interval ms / sec (random source MAC per frame)',
      'atk.authflood': 'Auth flood', 'atk.authflood.desc': 'Floods the target AP with Open System auth frames (random client MAC)',
      'atk.beacon.m0': 'Random SSID', 'atk.beacon.m1': 'Preset SSID list', 'atk.beacon.hint': 'ch / mode / interval ms / sec (1–14 = 2.4G, 32–177 = 5G)',
      'atk.portal': 'Evil Portal', 'atk.portal.desc': 'Open AP Free_WiFi + DNS hijack + login page', 'atk.portal.none': 'Nothing captured yet',
      'atk.eapol': 'EAPOL handshake capture', 'atk.eapol.desc': 'Passively listens for WPA 4-way handshake of the target (sends nothing)',
      'atk.detect': 'Deauth detection', 'atk.ch.hint': 'ch (0 = current AP)', 'atk.detect.empty': 'No Deauth/Disassoc frames yet',
      'atk.monitor': 'Frame monitor', 'atk.blespam': 'BLE adv spam', 'atk.ble.m0': 'Mixed rotation (Apple/Android/Samsung/Windows)',
      'atk.ble.m5': 'AirTag / FindMy style', 'atk.ble.m6': 'Random device name spam',
      'atk.ibeacon': 'iBeacon flood (random UUID)', 'atk.eddystone': 'Eddystone-URL flood', 'atk.connectflood': 'BLE connection flood (connectable adv)', 'atk.drop': 'BLE drop (connect & disconnect)', 'atk.jammer': 'BLE jammer (min-interval adv flood)', 'atk.adv': 'Advanced options (pre-filled, usually not needed)',
      'spec.title': '2.4GHz spectrum (channel activity)', 'spec.start': 'Start spectrum', 'spec.running': 'Scanning…', 'spec.done': 'Done', 'spec.idle': 'Idle', 'spec.offline': 'Disconnected',
      'atk.note': 'Only one radio task (scan / attack / monitor) can run at a time; others report busy. Changing channel or starting the portal AP will briefly drop the WebUI hotspot. Wi-Fi scan results feed the Target dropdown. Thermal guard (defaults: ≥80°C throttles interval ×4, ≥90°C stops the task; adjustable in Settings → Thermal protection) applies to active Wi-Fi/BLE tools; the topbar shows chip temperature.',
      'atk.need_auth': 'Tick the authorization box first', 'atk.need_target': 'Select a target first', 'atk.fail': 'Failed: ',
      'atk.st.idle': 'Idle', 'atk.st.run': 'Running', 'atk.st.done': 'Done', 'atk.st.sending': 'Sending', 'atk.st.cooling': 'Cooling…', 'atk.st.offline': 'Disconnected',
      'atk.frames': 'frames', 'atk.errors': 'errors', 'atk.cred_user': 'user', 'atk.cred_pass': 'pass',
      'atk.eapol.complete': 'Handshake complete', 'atk.mon.total': 'Total', 'atk.mon.mgmt': 'Mgmt', 'atk.mon.ctrl': 'Ctrl',
      'atk.mon.data': 'Data', 'atk.mon.beacon': 'Beacon', 'atk.mon.probe': 'Probe', 'atk.mon.deauth': 'Deauth',
      'atk.mon.disassoc': 'Disassoc', 'atk.mon.eapol': 'EAPOL',
      'atk.pcap.dl': 'Download PCAP (Wireshark)', 'atk.pcap.n': '{n} frames captured (last 64 kept, 240 B max per frame)',
      'about.download': 'Download desktop control app (Windows / Linux / macOS serial GUI)'
    },
    ja: {
      'brand.tag': 'ESP32-C5 · Wi-Fi 2.4/5G + BLE · 認可ネットワーク専用',
      'nav.scan': 'スキャン', 'nav.ble': 'Bluetooth', 'nav.settings': '設定', 'nav.about': '情報',
      'sys.cpu': 'CPU', 'sys.mem': 'メモリ', 'sys.up': '稼働',
      'sys.temp': '温度',
      'scan.start': 'Wi-Fi スキャン（2.4G + 5G）', 'scan.stop': '停止',
      'scan.idle': '待機', 'scan.starting': 'スキャン開始中…',
      'scan.running': 'スキャン中…（5 GHz 切替中は AP が一時切断）', 'scan.done': 'スキャン完了',
      'scan.disconnected': '接続切断、再接続中…', 'scan.fail': '開始失敗：', 'scan.reconnected': '再接続しました（更新済み）',
      'scan.k24': '2.4 GHz', 'scan.k5': '5 GHz', 'scan.total': '合計', 'scan.strongest': '最強信号',
      'scan.search': 'SSID / BSSID / 暗号化を検索…', 'scan.band.all': 'すべての帯域',
      'scan.sort.rssi': '電波強度順', 'scan.sort.ch': 'チャネル順', 'scan.sort.ssid': 'SSID 順',
      'th.ssid': 'SSID', 'th.bssid': 'BSSID', 'th.ch': 'チャネル', 'th.band': '帯域', 'th.signal': '電波', 'th.auth': '暗号化',
      'scan.empty': 'データなし —「Wi-Fi スキャン」を押してください', 'scan.nomatch': '一致する結果なし', 'scan.hidden': '(非公開)',
      'scan.note': '無線は 1 系統のみ：5 GHz スキャン中は AP が数秒切断されますが、自動で再接続し、終了後 2.4 GHz に戻ります。アクティブ/パッシブ方式とチャネル滞在時間は「設定」で変更できます。',
      'ble.start': 'BLE デバイスをスキャン', 'ble.stop': '停止',
      'ble.idle': '待機', 'ble.starting': 'スキャン開始中…', 'ble.running': 'スキャン中…', 'ble.done': 'スキャン完了', 'ble.fail': '開始失敗：',
      'ble.count': '検出デバイス',
      'th.name': '名前', 'th.addr': 'MAC アドレス', 'th.addrtype': 'アドレス種別', 'th.rssi': '電波',
      'ble.empty': 'データなし —「BLE スキャン」を押してください', 'ble.nomatch': '一致する結果なし',
      'ble.public': 'パブリック', 'ble.random': 'ランダム', 'ble.noname': '(名称なし)',
      'ble.search': '名前 / MAC を検索…',
      'ble.note': 'パッシブスキャン（アドバタイズのみ受信、接続しません）。時間は「設定」で変更（既定 8 秒）。BLE と Wi-Fi は無線を共有するため同時に実行しないでください。',
      'set.group.ap': 'ホットスポット (SoftAP)', 'set.group.scan': 'Wi-Fi スキャン', 'set.group.ble': 'BLE スキャン',
      'set.group.atk': 'アクティブテスト設定（許可ネットワーク専用・次回のツール起動時に反映）', 'set.group.ui': 'UI と言語',
      'set.deauth_burst': 'Deauth 1 ラウンドのフレーム数（1–32）', 'set.deauth_interval': 'Deauth ラウンド間隔（ms、10–2000）',
      'set.deauth_reason': 'Deauth reason code（1–127、既定 7）', 'set.beacon_interval': 'Beacon フラッド既定間隔（ms、10–1000）',
      'set.deauth_rot': 'Deauth の reason を毎フレームローテーション（1/3/6/7/8、既定オフ。一部のクライアントは特定 reason にのみ反応）',
      'set.beacon_rsn': 'Beacon の偽 AP を WPA2 として通知（RSN IE、既定オン。オフでオープン）',
      'set.ble_spam_ms': 'BLE スパム広告間隔（ms、10–1000）', 'set.led_bright': 'オンボード LED 輝度（0–100%、保存後すぐ反映）', 'set.group.led': 'オンボード LED',
      'set.group.boot': '起動とボタン', 'set.boot_scan': '起動時に Wi-Fi + BLE を自動スキャン（再起動後に反映）',
      'set.group.thermal': '熱保護（再起動後に反映）', 'set.thermal_thr': 'スロットル閾値（°C、20–100、既定 80）',
      'set.thermal_stop': '停止閾値（°C、21–110、既定 90、スロットルより大きい値）',
      'set.button_note': 'オンボード BOOT ボタン（GPIO28）：押すたびに無期限の Beacon 偽 Wi-Fi を開始/停止。RESET はハードウェアリセットです。チャネルは前回スキャンで最も強い 2.4GHz AP を優先し、なければ AP チャネル設定を使用します。',
      'set.ap_ssid': 'AP 名（空 = 自動 ChimeraC5-XXXX）', 'set.ap_ssid.ph': '自動（ChimeraC5-XXXX）',
      'set.ap_pass': 'AP パスワード（8–63 文字の ASCII）', 'set.ap_auth': 'AP 暗号化方式',
      'auth.open': 'オープン（パスワードなし）', 'auth.wpa2': 'WPA2-PSK のみ',
      'auth.wpa2_wpa3': 'WPA2/WPA3 移行モード（推奨）', 'auth.wpa3': 'WPA3-Personal / SAE（PMF 必須）',
      'set.ap_channel': 'AP チャネル（2.4 GHz、1–13）', 'set.ap_max_conn': 'AP 最大接続数（1–4）',
      'set.ap_hidden': 'AP を隠す（SSID を非公開）',
      'set.scan_active': 'アクティブスキャン（Probe Request 送信；OFF でパッシブ）', 'set.scan_hidden': '非公開 SSID も結果に含める',
      'set.scan_min': 'チャネル最短滞在（ms、20–500）', 'set.scan_max': 'チャネル最長滞在（ms、40–1000、最短以上）',
      'set.ble_sec': 'BLE スキャン時間（秒、2–60）',
      'set.ui_lang': '表示言語（既定：中国語）', 'set.ui_refresh': '更新間隔（ms、500–5000）',
      'set.save': '設定を保存', 'set.reset': '既定値に戻して保存', 'set.reboot': '再起動',
      'set.reboot.confirm': '再起動しますか？接続が切れ、数秒後に復旧します。',
      'set.reboot.sent': '再起動中…しばらくしてから再接続してください',
      'set.reset.confirm': 'すべての設定を既定値に戻して保存しますか？',
      'set.saving': '保存中…', 'set.saved': '保存しました（AP 設定は無線アイドル時に即時反映、UI・LED 設定は即時反映）',
      'set.fail': '保存に失敗：', 'set.read_fail': '設定の読み込みに失敗', 'set.conn_fail': '保存に失敗：接続エラー',
      'set.note': '設定は NVS に保存されます（電源断でも保持）。AP 名 / パスワード / 暗号化（WPA3 含む）/ チャネル / 最大接続数 / 非公開、スキャン方式と滞在時間、BLE 時間は再起動後に反映。言語と更新間隔は保存後すぐ反映されます。',
      'about.name': '名前', 'about.version': 'バージョン', 'about.chip': 'チップ', 'about.idf': 'ESP-IDF',
      'about.mac_sta': 'STA MAC', 'about.mac_ap': 'AP MAC', 'about.ap_ssid': '現在の AP SSID', 'about.ap_auth': '現在の AP 暗号化',
      'about.free_heap': '空きヒープ', 'about.min_heap': '最小空きヒープ', 'about.largest': '最大連続ブロック',
      'about.tasks': 'タスク数', 'about.uptime': '稼働時間', 'about.tools': 'ツール',
      'about.api': 'API',
      'about.legal': 'ChimeraC5 — ESP32-C5 デュアルバンド無線セキュリティファームウェア。自分が所有する、または書面で許可を得たネットワークにのみ使用してください。現地の法律を遵守してください。',
      'about.loading': '読み込み中…', 'about.read_fail': '読み込みに失敗',
      'nav.attack': '攻撃',
      'atk.auth': '自分が所有する、または書面で許可されたネットワーク/機器にのみ実行することを確認します',
      'atk.target': 'ターゲット（Wi-Fi スキャン結果）', 'atk.target.none': '（ターゲットなし — 先に Wi-Fi スキャン）',
      'atk.client': 'Client MAC（空 = ブロードキャスト）', 'atk.secs': '秒（0 = 継続）',
      'atk.start': '開始', 'atk.stop': '停止',
      'atk.sec.wifi': 'Wi-Fi アクティブ攻撃（許可ネットワーク専用）', 'atk.sec.mon': 'Wi-Fi 監視・検出（パッシブ・送信なし）', 'atk.sec.ble': 'Bluetooth（BLE）攻撃（許可端末専用）',
      'atk.deauth': 'Deauth 除去', 'atk.beacon': 'Beacon フラッド',
      'atk.probeflood': 'Probe フラッド', 'atk.probeflood.hint': 'チャネル / モード / 間隔 ms / 秒（毎フレーム乱数送信元 MAC）',
      'atk.authflood': 'Auth フラッド', 'atk.authflood.desc': '対象 AP に Open System 認証フレームを連続送信（乱数クライアント MAC）',
      'atk.beacon.m0': 'ランダム SSID', 'atk.beacon.m1': 'プリセット SSID', 'atk.beacon.hint': 'チャネル / モード / 間隔 ms / 秒（1–14 = 2.4G、32–177 = 5G）',
      'atk.portal': 'Evil Portal', 'atk.portal.desc': 'オープン AP Free_WiFi + DNS ハイジャック + ログインページ', 'atk.portal.none': '取得なし',
      'atk.eapol': 'EAPOL ハンドシェイク取得', 'atk.eapol.desc': 'ターゲットの WPA 4-way ハンドシェイクを受信のみで監視',
      'atk.detect': 'Deauth 検出', 'atk.ch.hint': 'チャネル（0 = 現在の AP）', 'atk.detect.empty': 'Deauth/Disassoc フレームなし',
      'atk.monitor': '全フレーム監視', 'atk.blespam': 'BLE アドバタイズ連投', 'atk.ble.m0': '混在ローテーション（Apple/Android/Samsung/Windows）',
      'atk.ble.m5': 'AirTag / FindMy 風', 'atk.ble.m6': 'ランダム端末名スパム',
      'atk.ibeacon': 'iBeacon フラッド（ランダム UUID）', 'atk.eddystone': 'Eddystone-URL フラッド', 'atk.connectflood': 'BLE コネクションフラッド（接続可能広告）', 'atk.drop': 'BLE 切断攻撃（接続して即切断）', 'atk.jammer': 'BLE ジャマー（最小間隔で広告連投）', 'atk.adv': '詳細オプション（既定値で動作します）',
      'spec.title': '2.4GHz スペクトラム（チャネル活動）', 'spec.start': 'スペクトラム開始', 'spec.running': 'スキャン中…', 'spec.done': '完了', 'spec.idle': '待機', 'spec.offline': '切断',
      'atk.note': '無線を使用するタスク（スキャン/攻撃/監視）は同時に 1 つだけ実行できます（他は busy）。チャネル変更やポータル AP 起動で WebUI のホットスポットは一時的に切断されます。チップ温度が熱しきい値に達すると（既定: ≥80°C で間隔×4 スロットル、≥90°C で自動停止。設定 → 熱保護 で変更可）、Wi-Fi/BLE 能動ツールを自動で減速/停止します。上部バーにチップ温度を表示します。',
      'atk.need_auth': '先に許可確認にチェックしてください', 'atk.need_target': '先にターゲットを選択してください', 'atk.fail': '失敗：',
      'atk.st.idle': '待機', 'atk.st.run': '実行中', 'atk.st.done': '完了', 'atk.st.sending': '送信中', 'atk.st.cooling': '冷却中…', 'atk.st.offline': '切断',
      'atk.frames': 'フレーム', 'atk.errors': '失敗', 'atk.cred_user': 'ユーザー', 'atk.cred_pass': 'パスワード',
      'atk.eapol.complete': 'ハンドシェイク完全', 'atk.mon.total': '合計', 'atk.mon.mgmt': '管理', 'atk.mon.ctrl': '制御',
      'atk.mon.data': 'データ', 'atk.mon.beacon': 'Beacon', 'atk.mon.probe': 'Probe', 'atk.mon.deauth': 'Deauth',
      'atk.mon.disassoc': 'Disassoc', 'atk.mon.eapol': 'EAPOL',
      'atk.pcap.dl': 'PCAP をダウンロード（Wireshark）', 'atk.pcap.n': '{n} フレーム捕捉（直近 64 フレーム・各最大 240 バイト）',
      'about.download': 'デスクトップ制御アプリをダウンロード（Windows / Linux / macOS シリアル GUI）'
    }
  };

  let lang = 'zh';
  const t = k => (I18N[lang] && I18N[lang][k]) || I18N.zh[k] || k;

  /* ================= 状态 ================= */
  let tab = 'scan';
  let wifiData = null;
  let bleData = null;
  let infoData = null;
  let wifiOffline = false;
  let bleOffline = false;
  let refreshMs = 1000;
  let pollTimer = null;

  const form = $('settings-form');

  function applyI18n() {
    document.documentElement.lang = lang === 'zh' ? 'zh-CN' : lang;
    document.querySelectorAll('[data-i18n]').forEach(el => { el.textContent = t(el.dataset.i18n); });
    document.querySelectorAll('[data-i18n-ph]').forEach(el => { el.placeholder = t(el.dataset.i18nPh); });
    if (wifiData) renderWifi();
    if (bleData) renderBle();
    if (infoData) renderInfo();
    if (atkData) renderAttack();
    buildTargets();
    updateWifiStatus();
    updateBleStatus();
    if ($('btn-scan-stop').hidden && !$('btn-scan').disabled) {
      /* 状态文案已刷新 */
    }
  }

  /* ================= 标签页 ================= */
  const pages = ['scan', 'ble', 'attack', 'settings', 'about'];
  function showTab(name) {
    if (!pages.includes(name)) name = 'scan';
    tab = name;
    pages.forEach(p => { $('page-' + p).hidden = (p !== name); });
    document.querySelectorAll('.tabs a').forEach(a => a.classList.toggle('active', a.dataset.tab === name));
    if (name === 'scan') { pollWifi(); pollSpectrum(); }
    if (name === 'ble') pollBle();
    if (name === 'attack') { buildTargets(); pollAttack(); if (!wifiData) pollWifi(); }
    if (name === 'settings') loadSettings();
    if (name === 'about') loadInfo();
  }
  window.addEventListener('hashchange', () => showTab(location.hash.slice(1)));

  /* ================= 顶部状态栏：CPU / 内存 / 运行时间 ================= */
  function fmtUptime(sec) {
    sec = Math.max(0, sec | 0);
    const h = Math.floor(sec / 3600), m = Math.floor((sec % 3600) / 60), s = sec % 60;
    if (h > 0) return h + 'h ' + m + 'm';
    if (m > 0) return m + 'm ' + s + 's';
    return s + 's';
  }
  function setMeterBar(el, pct) {
    const p = Math.max(0, Math.min(100, Number(pct) || 0));
    el.style.width = p + '%';
    el.className = p >= 80 ? 'hi' : (p >= 50 ? 'mid' : 'lo');
  }
  async function apiFetch(url, opts, ms) {
    const ctl = new AbortController();
    const timer = setTimeout(() => ctl.abort(), ms || 3000);
    try {
      const o = Object.assign({ cache: 'no-store', signal: ctl.signal }, opts || {});
      return await fetch(url, o);
    } finally {
      clearTimeout(timer);
    }
  }

  let sysWasOffline = false;
  /* 温度 pill 的告警色跟随可配置热阈值（设置加载前用默认 80/90） */
  let tempThrC = 80, tempStpC = 90;
  async function pollSys() {
    try {
      const r = await apiFetch('/api/sysinfo');
      if (!r.ok) throw new Error('http');
      const d = await r.json();
      $('cpu-val').textContent = d.cpu + '%';
      $('mem-val').textContent = d.mem_used + '%';
      $('up-val').textContent = fmtUptime(d.uptime);
      const tv = $('temp-val');
      if (tv) {
        if (d.temp_ok) {
          tv.textContent = d.temp_c + '°C';
          const tc = Number(d.temp_c);
          tv.style.color = tc >= tempStpC ? '#ff6b6b' : (tc >= tempThrC ? '#ffb347' : '');
        } else {
          tv.textContent = 'N/A';
          tv.style.color = '';
        }
      }
      setMeterBar($('cpu-bar'), d.cpu);
      setMeterBar($('mem-bar'), d.mem_used);
      $('sysbar').classList.remove('offline');
      if (sysWasOffline) {
        sysWasOffline = false;
        /* 重连成功：立刻刷新当前页数据，让用户看到最新信息 */
        if (tab === 'scan') { pollWifi(); pollSpectrum(); }
        else if (tab === 'ble') pollBle();
        else if (tab === 'attack') pollAttack();
        else if (tab === 'settings') loadSettings();
        else if (tab === 'about') loadInfo();
      }
    } catch (e) {
      sysWasOffline = true;
      $('sysbar').classList.add('offline');
    }
  }

  /* ================= Wi-Fi 扫描 ================= */
  function updateWifiStatus() {
    const status = $('scan-status');
    const btn = $('btn-scan');
    const stopBtn = $('btn-scan-stop');
    if (wifiOffline) {
      status.textContent = t('scan.disconnected');
      return;
    }
    const running = !!(wifiData && wifiData.running);
    stopBtn.hidden = !running;
    btn.disabled = running;
    if (running) status.textContent = t('scan.running');
    else status.textContent = (wifiData && wifiData.done) ? t('scan.done') : t('scan.idle');
  }
  function renderWifi() {
    const d = wifiData;
    const tb = $('tb-wifi');
    if (!d) {
      tb.innerHTML = '<tr><td colspan="6" class="empty">' + esc(t('scan.empty')) + '</td></tr>';
      updateWifiStatus();
      return;
    }
    const aps = d.aps || [];
    let n24 = 0, n5 = 0, best = null;
    for (const a of aps) {
      if (a.band === '5g') n5++; else n24++;
      if (!best || a.rssi > best.rssi) best = a;
    }
    $('n24').textContent = n24;
    $('n5').textContent = n5;
    $('nt').textContent = aps.length;
    $('nbest').textContent = best ? (best.rssi + ' dBm') : '–';

    const q = $('wifi-q').value.trim().toLowerCase();
    const band = $('wifi-band').value;
    const sort = $('wifi-sort').value;
    const rows = aps.filter(a => {
      if (band !== 'all' && a.band !== band) return false;
      if (!q) return true;
      return (a.ssid || '').toLowerCase().includes(q) ||
        (a.bssid || '').includes(q) ||
        (a.auth || '').toLowerCase().includes(q);
    });
    if (sort === 'rssi') rows.sort((x, y) => y.rssi - x.rssi);
    else if (sort === 'ch') rows.sort((x, y) => (x.band === y.band ? x.ch - y.ch : (x.band < y.band ? -1 : 1)));
    else rows.sort((x, y) => (x.ssid || '\uffff').localeCompare(y.ssid || '\uffff'));

    let html = '';
    for (const a of rows) {
      html += '<tr>' +
        '<td class="ssid">' + (a.ssid ? esc(a.ssid) : '<i class="dim">' + esc(t('scan.hidden')) + '</i>') + '</td>' +
        '<td class="mono">' + esc(a.bssid) + '</td>' +
        '<td>' + a.ch + '</td>' +
        '<td><span class="band ' + (a.band === '5g' ? 'b5' : 'b24') + '">' + esc(a.band) + '</span></td>' +
        '<td class="' + rssiClass(a.rssi) + '">' + a.rssi + ' dBm</td>' +
        '<td><span class="auth ' + authClass(a) + '">' + esc(a.auth) + '</span></td></tr>';
    }
    tb.innerHTML = html || '<tr><td colspan="6" class="empty">' + esc(aps.length ? t('scan.nomatch') : t('scan.empty')) + '</td></tr>';
    buildTargets();
    updateWifiStatus();
  }
  let wifiPolling = false;
  async function pollWifi() {
    if (wifiPolling) return;
    wifiPolling = true;
    try {
      const r = await apiFetch('/api/results');
      if (!r.ok) throw new Error('http');
      const j = await r.json();
      const s = JSON.stringify(j);
      const wasOffline = wifiOffline;
      if (wasOffline || !wifiData || s !== JSON.stringify(wifiData)) {
        wifiOffline = false;
        wifiData = j;
        renderWifi();
        if (wasOffline) {
          $('scan-status').textContent = t('scan.reconnected');
          pollSys();
        }
      } else {
        updateWifiStatus();
      }
    } catch (e) {
      wifiOffline = true;
      updateWifiStatus();
    } finally {
      wifiPolling = false;
    }
  }
  $('btn-scan').addEventListener('click', async () => {
    $('btn-scan').disabled = true;
    $('scan-status').textContent = t('scan.starting');
    try {
      const r = await apiFetch('/api/scan', { method: 'POST' }, 5000);
      const d = await r.json().catch(() => ({}));
      if (!r.ok && d && d.err && d.err !== 'already running') {
        $('scan-status').textContent = t('scan.fail') + d.err;
        return;
      }
    } catch (e) { /* 热点可能被 5G 扫描打断，后面 poll 会重连 */ }
    pollWifi();
  });
  $('btn-scan-stop').addEventListener('click', async () => {
    $('btn-scan-stop').disabled = true;
    try { await apiFetch('/api/scan/stop', { method: 'POST' }, 5000); } catch (e) {}
    $('btn-scan-stop').disabled = false;
    setTimeout(pollWifi, 250);
  });
  $('wifi-q').addEventListener('input', renderWifi);
  $('wifi-band').addEventListener('change', renderWifi);
  $('wifi-sort').addEventListener('change', renderWifi);

  /* ================= BLE 扫描 ================= */
  function updateBleStatus() {
    const status = $('ble-status');
    const btn = $('btn-ble');
    const stopBtn = $('btn-ble-stop');
    if (bleOffline) { status.textContent = t('scan.disconnected'); return; }
    const running = !!(bleData && bleData.running);
    stopBtn.hidden = !running;
    btn.disabled = running;
    if (running) status.textContent = t('ble.running');
    else status.textContent = (bleData && bleData.done) ? t('ble.done') : t('ble.idle');
  }
  function renderBle() {
    const d = bleData;
    const tb = $('tb-ble');
    if (!d) {
      tb.innerHTML = '<tr><td colspan="4" class="empty">' + esc(t('ble.empty')) + '</td></tr>';
      updateBleStatus();
      return;
    }
    const devs = (d.devs || []).slice().sort((a, b) => b.rssi - a.rssi);
    $('nble').textContent = devs.length;
    const q = $('ble-q').value.trim().toLowerCase();
    const rows = devs.filter(x => !q || (x.name || '').toLowerCase().includes(q) || (x.addr || '').includes(q));
    let html = '';
    for (const x of rows) {
      const type = x.type === 1 ? t('ble.random') : (x.type === 0 ? t('ble.public') : x.type);
      html += '<tr>' +
        '<td class="ssid">' + (x.name ? esc(x.name) : '<i class="dim">' + esc(t('ble.noname')) + '</i>') + '</td>' +
        '<td class="mono">' + esc(x.addr) + '</td>' +
        '<td>' + esc(type) + '</td>' +
        '<td class="' + rssiClass(x.rssi) + '">' + x.rssi + ' dBm</td></tr>';
    }
    tb.innerHTML = html || '<tr><td colspan="4" class="empty">' + esc((d.devs && d.devs.length) ? t('ble.nomatch') : t('ble.empty')) + '</td></tr>';
    updateBleStatus();
  }
  let blePolling = false;
  async function pollBle() {
    if (blePolling) return;
    blePolling = true;
    try {
      const r = await apiFetch('/api/ble/results');
      if (!r.ok) throw new Error('http');
      const j = await r.json();
      const s = JSON.stringify(j);
      const wasOffline = bleOffline;
      if (wasOffline || !bleData || s !== JSON.stringify(bleData)) {
        bleOffline = false;
        bleData = j;
        renderBle();
        if (wasOffline) {
          $('ble-status').textContent = t('scan.reconnected');
          pollSys();
        }
      } else {
        updateBleStatus();
      }
    } catch (e) {
      bleOffline = true;
      updateBleStatus();
    } finally {
      blePolling = false;
    }
  }
  $('btn-ble').addEventListener('click', async () => {
    $('btn-ble').disabled = true;
    $('ble-status').textContent = t('ble.starting');
    try {
      const r = await apiFetch('/api/ble/scan', { method: 'POST' }, 5000);
      const d = await r.json().catch(() => ({}));
      if (!r.ok && d && d.err && d.err !== 'already running') {
        $('ble-status').textContent = t('ble.fail') + d.err;
        return;
      }
    } catch (e) {}
    pollBle();
  });
  $('btn-ble-stop').addEventListener('click', async () => {
    $('btn-ble-stop').disabled = true;
    try { await apiFetch('/api/ble/stop', { method: 'POST' }, 5000); } catch (e) {}
    $('btn-ble-stop').disabled = false;
    setTimeout(pollBle, 250);
  });
  $('ble-q').addEventListener('input', renderBle);


  /* ================= 2.4GHz 频谱 ================= */
  let specPolling = false;
  function renderSpectrum() {
    const box = $('spec-bars');
    if (!box) return;
    if (!box.children.length) {
      let h = '';
      for (let i = 1; i <= 13; i++) {
        h += '<div class="sb" data-ch="' + i + '"><div class="fill" style="height:1%"></div><div class="ch">' + i + '</div></div>';
      }
      box.innerHTML = h;
    }
    const sp = specData || {};
    const bins = sp.bins || [];
    let max = 10;
    for (const v of bins) if (v > max) max = v;
    let total = 0;
    for (const v of bins) total += v;
    box.querySelectorAll('.sb').forEach((el, i) => {
      const v = bins[i] || 0;
      el.querySelector('.fill').style.height = Math.max(1, Math.round(v / max * 100)) + '%';
      el.title = 'CH' + (i + 1) + ': ' + v;
    });
    const st = $('spec-status');
    const running = !!sp.running;
    $('btn-spec').disabled = running;
    $('btn-spec-stop').hidden = !running;
    if (specOffline) st.textContent = t('spec.offline');
    else if (running) st.textContent = t('spec.running') + ' · 总 ' + total;
    else if (sp.done && total > 0) st.textContent = t('spec.done');
    else st.textContent = t('spec.idle');
  }
  async function pollSpectrum() {
    if (specPolling) return;
    specPolling = true;
    try {
      const r = await apiFetch('/api/spectrum');
      if (!r.ok) throw new Error('http');
      specData = await r.json();
      specOffline = false;
      renderSpectrum();
    } catch (e) {
      specOffline = true;
      renderSpectrum();
    } finally {
      specPolling = false;
    }
  }
  $('btn-spec').addEventListener('click', async () => {
    const secs = $('spectrum-secs').value;
    $('spec-status').textContent = t('spec.running');
    const res = await atkPost('/api/attack/start', { tool: 'spectrum', secs });
    if (!res.ok && res.err !== 'busy') atkMsg(t('atk.fail') + (res.err === 'net' ? t('atk.st.offline') : res.err));
    setTimeout(pollSpectrum, 200);
  });
  $('btn-spec-stop').addEventListener('click', async () => {
    await atkPost('/api/attack/stop', { tool: 'spectrum' });
    setTimeout(pollSpectrum, 250);
  });

  /* ================= 攻击 / 测试（仅授权网络） ================= */
  let atkData = null;
  let atkOffline = false;
  let atkMsgTimer = null;

  function atkMsg(text) {
    const el = $('atk-msg');
    el.textContent = text || '';
    if (atkMsgTimer) clearTimeout(atkMsgTimer);
    if (text) atkMsgTimer = setTimeout(() => { el.textContent = ''; }, 6000);
  }

  function buildTargets() {
    const sel = $('atk-target');
    if (!sel) return;
    const cur = sel.value;
    const aps = (wifiData && wifiData.aps) || [];
    const sorted = aps.slice().sort((a, b) => b.rssi - a.rssi);
    let html = '';
    for (const a of sorted) {
      html += '<option value="' + esc(a.bssid) + '" data-ch="' + a.ch + '" data-band="' + (a.band === '5g' ? 1 : 0) + '">' +
        esc(a.ssid || t('scan.hidden')) + ' · ' + esc(a.bssid) + ' · ch' + a.ch + ' ' + esc(a.band) + ' · ' + a.rssi + 'dBm</option>';
    }
    sel.innerHTML = html || '<option value="">' + esc(t('atk.target.none')) + '</option>';
    if (cur && Array.prototype.some.call(sel.options, o => o.value === cur)) sel.value = cur;
  }

  function setSt(id, text, cls) {
    const el = $(id);
    if (!el) return;
    el.textContent = text;
    el.className = 'st' + (cls ? ' ' + cls : '');
  }
  function syncBtns(tool, running) {
    const b = document.querySelector('[data-atk="' + tool + '"]');
    const s = document.querySelector('[data-atk-stop="' + tool + '"]');
    if (b) b.disabled = !!running;
    if (s) s.hidden = !running;
  }

  function renderAttack() {
    const d = atkData;
    if (!d) return;
    const sfx = atkOffline ? ' · ' + t('atk.st.offline') : '';

    const de = d.deauth || {};
    syncBtns('deauth', de.running);
    setSt('st-deauth', de.running ? (t('atk.st.sending') + ' ' + de.sent + ' ' + t('atk.frames') + (de.failed ? ' / ✗' + de.failed : '')) :
      (de.done ? t('atk.st.done') + ' · ' + de.sent + ' ' + t('atk.frames') : t('atk.st.idle')) + sfx,
      de.running ? 'on' : (de.done && de.sent === 0 && de.last_err ? 'err' : ''));

    const be = d.beacon || {};
    syncBtns('beacon', be.running);
    setSt('st-beacon', be.running ? (t('atk.st.sending') + ' ' + be.sent) :
      (be.done ? t('atk.st.done') + ' · ' + be.sent : t('atk.st.idle')) + sfx,
      be.running ? 'on' : (be.done && be.sent === 0 && be.failed ? 'err' : ''));

    const pf = d.probeflood || {};
    syncBtns('probeflood', pf.running);
    setSt('st-probeflood', pf.running ? (t('atk.st.sending') + ' ' + pf.sent) :
      (pf.done ? t('atk.st.done') + ' · ' + pf.sent : t('atk.st.idle')) + sfx,
      pf.running ? 'on' : (pf.done && pf.sent === 0 && pf.failed ? 'err' : ''));

    const af = d.authflood || {};
    syncBtns('authflood', af.running);
    setSt('st-authflood', af.running ? ((af.cooling ? t('atk.st.cooling') : t('atk.st.sending')) + ' ' + af.sent + (af.failed ? ' / ✗' + af.failed : '')) :
      (af.done ? t('atk.st.done') + ' · ' + af.sent + ' ' + t('atk.frames') : t('atk.st.idle')) + sfx,
      af.running ? 'on' : (af.done && af.sent === 0 && af.last_err ? 'err' : ''));

    const po = d.portal || {};
    syncBtns('portal', po.running);
    setSt('st-portal', (po.running ? (t('atk.st.run') + ' · DNS ' + po.dns + ' · HTTP ' + po.http) : t('atk.st.idle')) + sfx,
      po.running ? 'on' : '');
    const credBox = $('portal-creds');
    const creds = po.creds || [];
    if (creds.length) {
      let h = '';
      for (const c of creds) {
        h += '<div class="cred"><b>' + esc(t('atk.cred_user')) + '</b> ' + esc(c.user) +
          ' &nbsp;<b>' + esc(t('atk.cred_pass')) + '</b> ' + esc(c.pass) + '</div>';
      }
      credBox.innerHTML = h;
    } else {
      credBox.innerHTML = '<span class="dim">' + esc(t('atk.portal.none')) + '</span>';
    }

    const ea = d.eapol || {};
    syncBtns('eapol', ea.running);
    setSt('st-eapol', (ea.running ? (t('atk.st.run') + ' · ' + ea.frames + ' ' + t('atk.frames') + ' · ch' + ((d.radio === 'monitor') ? '' : '')) :
      (ea.complete ? t('atk.eapol.complete') : (ea.done ? t('atk.st.done') : t('atk.st.idle')))) + sfx,
      ea.running ? 'on' : (ea.complete ? 'on' : ''));
    for (const k of ['m1', 'm2', 'm3', 'm4']) {
      const el = $(k);
      if (el) el.classList.toggle('on', !!ea[k]);
    }

    const dt = d.detect || {};
    syncBtns('detect', dt.running);
    const dl = dt.list || [];
    setSt('st-detect', (dt.running ? (t('atk.st.run') + ' · ' + dl.length) : t('atk.st.idle')) + sfx, dt.running ? 'on' : '');
    if (dl.length) {
      let h = '<table>';
      for (const x of dl) {
        h += '<tr><td>' + esc(x.bssid) + '</td><td>ch' + x.ch + '</td><td>' + x.rssi + 'dBm</td><td>×' + x.count + '</td><td>' +
          esc(x.type) + '/' + esc(x.reason) + '</td></tr>';
      }
      $('detect-list').innerHTML = h + '</table>';
    } else {
      $('detect-list').innerHTML = '<span class="dim">' + esc(t('atk.detect.empty')) + '</span>';
    }

    const mo = d.monitor || {};
    syncBtns('monitor', mo.running);
    setSt('st-monitor', (mo.running ? (t('atk.st.run') + ' · ' + mo.total + ' ' + t('atk.frames')) : t('atk.st.idle')) + sfx, mo.running ? 'on' : '');
    if (mo.total || mo.running) {
      const items = [
        ['atk.mon.total', mo.total], ['atk.mon.mgmt', mo.mgmt], ['atk.mon.ctrl', mo.ctrl],
        ['atk.mon.data', mo.data], ['atk.mon.beacon', mo.beacon], ['atk.mon.probe', mo.probe],
        ['atk.mon.deauth', mo.deauth], ['atk.mon.disassoc', mo.disassoc], ['atk.mon.eapol', mo.eapol]
      ];
      let h = '';
      for (const [k, v] of items) h += '<span>' + esc(t(k)) + ' <b>' + v + '</b></span>';
      $('monitor-stats').innerHTML = h;
    } else {
      $('monitor-stats').innerHTML = '';
    }
    const pcapN = mo.pcap || 0;
    const pcapDl = $('pcap-dl');
    if (pcapDl) pcapDl.hidden = !(pcapN > 0);
    if ($('pcap-info')) $('pcap-info').textContent = pcapN > 0 ? t('atk.pcap.n').replace('{n}', pcapN) : '';

    const bs = d.blespam || {};
    syncBtns('blespam', bs.running);
    setSt('st-blespam', (bs.running ? (t('atk.st.sending') + ' ' + bs.sent + (bs.errors ? ' / ✗' + bs.errors : ''))
      : (bs.done ? t('atk.st.done') + ' · ' + bs.sent : t('atk.st.idle'))) + sfx, bs.running ? 'on' : '');

    for (const k of ['ibeacon', 'eddystone', 'connectflood', 'drop', 'jammer']) {
      const x = d[k] || {};
      syncBtns(k, x.running);
      let txt;
      if (x.running) {
        txt = t('atk.st.sending') + ' ' + (x.sent || 0) +
          ((k === 'connectflood' || k === 'drop') ? ' · 🔗' + (x.events || 0) : '') +
          (x.errors ? ' / ✗' + x.errors : '');
      } else {
        txt = x.done ? (t('atk.st.done') + ' · ' + (x.sent || 0) + ((k === 'connectflood' || k === 'drop') ? ' · 🔗' + (x.events || 0) : '')) : t('atk.st.idle');
      }
      setSt('st-' + k, txt + sfx, x.running ? 'on' : '');
    }
  }

  let atkPolling = false;
  async function pollAttack() {
    if (atkPolling) return;
    atkPolling = true;
    try {
      const r = await apiFetch('/api/attack/status');
      if (!r.ok) throw new Error('http');
      atkData = await r.json();
      atkOffline = false;
      renderAttack();
    } catch (e) {
      atkOffline = true;
      renderAttack();
    } finally {
      atkPolling = false;
    }
  }

  async function atkPost(path, params) {
    const body = new URLSearchParams(params).toString();
    try {
      const r = await apiFetch(path, {
        method: 'POST',
        headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
        body
      });
      const d = await r.json().catch(() => ({}));
      return { ok: r.ok && !!d.ok, err: d.err || ('HTTP ' + r.status) };
    } catch (e) {
      return { ok: false, err: 'net' };
    }
  }

  document.querySelectorAll('[data-atk]').forEach(btn => {
    btn.addEventListener('click', async () => {
      const tool = btn.dataset.atk;
      const p = { tool };
      if (['deauth', 'beacon', 'probeflood', 'authflood', 'portal', 'blespam', 'ibeacon', 'eddystone', 'connectflood', 'drop', 'jammer'].includes(tool)) {
        if (!$('atk-auth').checked) { atkMsg(t('atk.need_auth')); return; }
        p.authorized = '1';
      }
      if (tool === 'deauth' || tool === 'eapol' || tool === 'authflood') {
        const o = $('atk-target').selectedOptions[0];
        if (!o || !o.value) { atkMsg(t('atk.need_target')); return; }
        p.bssid = o.value;
        p.ch = o.dataset.ch;
        p.band = o.dataset.band;
      }
      if (tool === 'deauth') {
        p.secs = $('deauth-secs').value;
        const c = $('deauth-client').value.trim();
        if (c) p.client = c;
      }
      if (tool === 'beacon') {
        p.ch = $('beacon-ch').value;
        p.mode = $('beacon-mode').value;
        p.interval = $('beacon-int').value;
        p.secs = $('beacon-secs').value;
      }
      if (tool === 'probeflood') {
        p.ch = $('probeflood-ch').value;
        p.mode = $('probeflood-mode').value;
        p.interval = $('probeflood-int').value;
        p.secs = $('probeflood-secs').value;
      }
      if (tool === 'authflood') p.secs = $('authflood-secs').value;
      if (tool === 'eapol') p.secs = $('eapol-secs').value;
      if (tool === 'detect') p.ch = $('detect-ch').value;
      if (tool === 'monitor') p.ch = $('monitor-ch').value;
      if (tool === 'blespam') {
        p.mode = $('blespam-mode').value;
        p.secs = $('blespam-secs').value;
      }
      if (tool === 'ibeacon' || tool === 'eddystone' || tool === 'connectflood' || tool === 'drop' || tool === 'jammer') {
        p.secs = $(tool + '-secs').value;
      }
      atkMsg('');
      btn.disabled = true;
      const res = await atkPost('/api/attack/start', p);
      if (!res.ok) {
        btn.disabled = false;
        atkMsg(t('atk.fail') + (res.err === 'net' ? t('atk.st.offline') : res.err));
      }
      setTimeout(pollAttack, 150);
    });
  });

  document.querySelectorAll('[data-atk-stop]').forEach(btn => {
    btn.addEventListener('click', async () => {
      const tool = btn.dataset.atkStop;
      btn.disabled = true;
      await atkPost('/api/attack/stop', { tool });
      btn.disabled = false;
      setTimeout(pollAttack, 200);
    });
  });

  /* ================= 设置 ================= */
  for (let i = 1; i <= 13; i++) {
    const o = document.createElement('option');
    o.value = String(i);
    o.textContent = String(i);
    form.ap_channel.appendChild(o);
  }

  function setRefresh(ms) {
    ms = Math.max(500, Math.min(5000, Number(ms) || 1000));
    refreshMs = ms;
    if (pollTimer) clearInterval(pollTimer);
    pollTimer = setInterval(() => {
      if (document.visibilityState !== 'visible') return;
      if (tab === 'scan') { pollWifi(); pollSpectrum(); }
      else if (tab === 'ble') pollBle();
      else if (tab === 'attack') pollAttack();
    }, refreshMs);
  }

  function fillForm(s) {
    form.ap_ssid.value = s.ap_ssid || '';
    form.ap_pass.value = s.ap_pass || '';
    form.ap_auth.value = s.ap_auth || 'wpa2_wpa3';
    form.ap_channel.value = String(s.ap_channel || 6);
    form.ap_max_conn.value = s.ap_max_conn || 2;
    form.ap_hidden.checked = !!s.ap_hidden;
    form.scan_active.checked = !!s.scan_active;
    form.scan_show_hidden.checked = !!s.scan_show_hidden;
    form.scan_min_ms.value = s.scan_min_ms || 40;
    form.scan_max_ms.value = s.scan_max_ms || 120;
    form.ble_scan_sec.value = s.ble_scan_sec || 8;
    form.ui_lang.value = s.ui_lang || 'zh';
    form.ui_refresh_ms.value = s.ui_refresh_ms || 1000;
    form.deauth_burst.value = s.deauth_burst || 4;
    form.deauth_interval_ms.value = s.deauth_interval_ms || 20;
    form.deauth_reason.value = s.deauth_reason || 7;
    if (form.deauth_rot) form.deauth_rot.checked = !!(s.deauth_rot === true || s.deauth_rot === 1 || s.deauth_rot === '1');
    form.beacon_interval_ms.value = s.beacon_interval_ms || 50;
    if (form.beacon_rsn) form.beacon_rsn.checked = !(s.beacon_rsn === 0 || s.beacon_rsn === '0');
    form.ble_spam_ms.value = s.ble_spam_ms || 100;
    form.led_bright.value = (s.led_bright === 0 || s.led_bright) ? s.led_bright : 35;
    if (form.boot_scan) form.boot_scan.checked = !(s.boot_scan === 0 || s.boot_scan === '0');
    if (form.thr_c) form.thr_c.value = (s.thr_c === 0 || s.thr_c) ? s.thr_c : 80;
    if (form.stp_c) form.stp_c.value = (s.stp_c === 0 || s.stp_c) ? s.stp_c : 90;
    tempThrC = Number(s.thr_c) || 80;
    tempStpC = Number(s.stp_c) || 90;
  }

  async function loadSettings() {
    try {
      const r = await apiFetch('/api/settings', null, 4000);
      const s = await r.json();
      fillForm(s);
      const newLang = I18N[s.ui_lang] ? s.ui_lang : 'zh';
      const langChanged = newLang !== lang;
      lang = newLang;
      if (langChanged) applyI18n();
      setRefresh(Number(s.ui_refresh_ms) || 1000);
    } catch (e) {
      $('set-status').textContent = t('set.read_fail');
    }
  }

  function buildFormBody() {
    const p = new URLSearchParams();
    p.set('ap_ssid', form.ap_ssid.value.trim());
    p.set('ap_pass', form.ap_pass.value);
    p.set('ap_auth', form.ap_auth.value);
    p.set('ap_channel', form.ap_channel.value);
    p.set('ap_max_conn', form.ap_max_conn.value);
    p.set('ap_hidden', form.ap_hidden.checked ? '1' : '0');
    p.set('scan_active', form.scan_active.checked ? '1' : '0');
    p.set('scan_show_hidden', form.scan_show_hidden.checked ? '1' : '0');
    p.set('scan_min_ms', form.scan_min_ms.value);
    p.set('scan_max_ms', form.scan_max_ms.value);
    p.set('ble_scan_sec', form.ble_scan_sec.value);
    p.set('ui_lang', form.ui_lang.value);
    p.set('ui_refresh_ms', form.ui_refresh_ms.value);
    p.set('deauth_burst', form.deauth_burst.value);
    p.set('deauth_interval_ms', form.deauth_interval_ms.value);
    p.set('deauth_reason', form.deauth_reason.value);
    if (form.deauth_rot) p.set('deauth_rot', form.deauth_rot.checked ? '1' : '0');
    p.set('beacon_interval_ms', form.beacon_interval_ms.value);
    if (form.beacon_rsn) p.set('beacon_rsn', form.beacon_rsn.checked ? '1' : '0');
    p.set('ble_spam_ms', form.ble_spam_ms.value);
    p.set('led_bright', form.led_bright.value);
    p.set('boot_scan', form.boot_scan.checked ? '1' : '0');
    if (form.thr_c) p.set('thr_c', form.thr_c.value);
    if (form.stp_c) p.set('stp_c', form.stp_c.value);
    return p.toString();
  }

  form.addEventListener('submit', async ev => {
    ev.preventDefault();
    /* 清除上一次提交留下的自定义校验信息；否则用户改正数值后 reportValidity()
     * 仍会被旧的 customValidity 卡住，表单永远提交不了（v0.15.1 修复）。 */
    form.scan_max_ms.setCustomValidity('');
    if (form.stp_c) form.stp_c.setCustomValidity('');
    if (!form.reportValidity()) return;
    if (Number(form.scan_max_ms.value) < Number(form.scan_min_ms.value)) {
      form.scan_max_ms.setCustomValidity(t('set.scan_max'));
      form.scan_max_ms.reportValidity();
      return;
    }
    form.scan_max_ms.setCustomValidity('');
    if (form.thr_c && form.stp_c && Number(form.stp_c.value) <= Number(form.thr_c.value)) {
      form.stp_c.setCustomValidity('stp_c must be > thr_c');
      form.stp_c.reportValidity();
      return;
    }
    if (form.stp_c) form.stp_c.setCustomValidity('');
    $('set-status').textContent = t('set.saving');
    try {
      const r = await apiFetch('/api/settings', {
        method: 'POST',
        headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
        body: buildFormBody()
      }, 8000);
      const d = await r.json();
      if (d.ok) {
        const newLang = form.ui_lang.value;
        if (I18N[newLang]) lang = newLang;
        applyI18n();
        setRefresh(Number(form.ui_refresh_ms.value) || 1000);
        $('set-status').textContent = t('set.saved');
      } else {
        $('set-status').textContent = t('set.fail') + (d.err || '');
      }
    } catch (e) {
      $('set-status').textContent = t('set.conn_fail');
    }
  });

  form.ui_lang.addEventListener('change', () => {
    if (I18N[form.ui_lang.value]) {
      lang = form.ui_lang.value;
      applyI18n();
    }
  });

  form.addEventListener('input', () => {
    form.scan_max_ms.setCustomValidity('');
    if (form.stp_c) form.stp_c.setCustomValidity('');
  });

  $('btn-reset').addEventListener('click', async () => {
    if (!confirm(t('set.reset.confirm'))) return;
    $('set-status').textContent = t('set.saving');
    try {
      const r = await apiFetch('/api/settings/reset', { method: 'POST' }, 5000);
      const d = await r.json();
      if (d.ok) {
        await loadSettings();
        applyI18n();
        $('set-status').textContent = t('set.saved');
      } else {
        $('set-status').textContent = t('set.fail') + (d.err || '');
      }
    } catch (e) {
      $('set-status').textContent = t('set.conn_fail');
    }
  });

  $('btn-reboot').addEventListener('click', async () => {
    if (!confirm(t('set.reboot.confirm'))) return;
    try { await fetch('/api/reboot', { method: 'POST' }); } catch (e) {}
    $('set-status').textContent = t('set.reboot.sent');
  });

  /* ================= 关于 ================= */
  async function loadInfo() {
    try {
      const r = await apiFetch('/api/info', null, 4000);
      infoData = await r.json();
      renderInfo();
    } catch (e) {
      infoData = null;
      $('tb-info').innerHTML = '<tr><td class="empty">' + esc(t('about.read_fail')) + '</td></tr>';
    }
  }
  function renderInfo() {
    const d = infoData;
    if (!d) return;
    const rows = [
      ['about.name', d.name],
      ['about.version', d.version],
      ['about.chip', d.target + ' rev ' + d.chip_rev + ' · ' + d.cores + ' core'],
      ['about.idf', d.idf],
      ['about.mac_sta', d.mac],
      ['about.mac_ap', d.ap_mac],
      ['about.ap_ssid', d.ap_ssid],
      ['about.ap_auth', d.ap_auth],
      ['about.free_heap', d.free_heap + ' B'],
      ['about.min_heap', d.min_heap + ' B'],
      ['about.largest', d.largest + ' B'],
      ['about.tasks', d.tasks],
      ['about.uptime', fmtUptime(d.uptime)]
    ];
    let html = '';
    for (const [k, v] of rows) html += '<tr><th>' + esc(t(k)) + '</th><td>' + esc(v) + '</td></tr>';
    for (const tool of (d.tools || [])) {
      html += '<tr><th>' + esc(t('about.tools')) + '</th><td><code>' + esc(tool.name) + '</code> — ' + esc(tool.summary) + '</td></tr>';
    }
    $('tb-info').innerHTML = html;
  }

  /* ================= 启动 ================= */
  window.addEventListener('online', () => {
    if (tab === 'scan') { pollWifi(); pollSpectrum(); }
    else if (tab === 'ble') pollBle();
    else if (tab === 'attack') pollAttack();
    else if (tab === 'settings') loadSettings();
    pollSys();
  });
  document.addEventListener('visibilitychange', () => {
    if (document.visibilityState === 'visible') {
      pollSys();
      if (tab === 'scan') { pollWifi(); pollSpectrum(); }
      else if (tab === 'ble') pollBle();
      else if (tab === 'attack') pollAttack();
    }
  });

  /* 极简模式：所有攻击卡片只保留「启动 / 停止」，参数收进「高级选项」折叠区（默认值已填好） */
  document.querySelectorAll('.atk-card').forEach(card => {
    const rows = [...card.querySelectorAll('.row')];
    const paramRows = rows.filter(r => !r.querySelector('button'));
    if (!paramRows.length) return;
    const det = document.createElement('details');
    det.className = 'adv';
    const sum = document.createElement('summary');
    sum.setAttribute('data-i18n', 'atk.adv');
    sum.textContent = t('atk.adv');
    det.appendChild(sum);
    paramRows.forEach(r => det.appendChild(r));
    card.appendChild(det);
  });

  showTab(location.hash.slice(1) || 'scan');
  loadSettings();
  pollSys();
  setRefresh(1000);
  setInterval(() => {
    if (document.visibilityState === 'visible') pollSys();
  }, 2000);
})();
