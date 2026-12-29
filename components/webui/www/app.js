(() => {
  const $ = id => document.getElementById(id);
  const esc = s => String(s).replace(/[&<>"']/g, c => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
  const rssiClass = r => r >= -60 ? 'r0' : (r >= -75 ? 'r1' : 'r2');
  const authClass = a => a.wpa3 ? 'wpa3' : (a.owe ? 'owe' : '');

  /* ---------- 标签页 ---------- */
  const pages = ['scan', 'ble', 'settings', 'about'];
  function showTab(name) {
    if (!pages.includes(name)) name = 'scan';
    pages.forEach(p => { $('page-' + p).hidden = (p !== name); });
    document.querySelectorAll('.tabs a').forEach(a => a.classList.toggle('active', a.dataset.tab === name));
    if (name === 'settings') loadSettings();
    if (name === 'about') loadInfo();
  }
  window.addEventListener('hashchange', () => showTab(location.hash.slice(1)));

  /* ---------- Wi-Fi 扫描 ---------- */
  function renderWifi(d) {
    const aps = d.aps || [];
    let n24 = 0, n5 = 0, rows = '';
    for (const a of aps) {
      if (a.band === '5g') n5++; else n24++;
      rows += '<tr>' +
        '<td class="ssid">' + (a.ssid ? esc(a.ssid) : '<i style="color:#8a8a8a">(隐藏)</i>') + '</td>' +
        '<td>' + esc(a.bssid) + '</td>' +
        '<td>' + a.ch + '</td>' +
        '<td><span class="band ' + (a.band === '5g' ? 'b5' : 'b24') + '">' + esc(a.band) + '</span></td>' +
        '<td class="' + rssiClass(a.rssi) + '">' + a.rssi + ' dBm</td>' +
        '<td><span class="auth ' + authClass(a) + '">' + esc(a.auth) + '</span></td></tr>';
    }
    $('n24').textContent = n24;
    $('n5').textContent = n5;
    $('nt').textContent = aps.length;
    $('tb-wifi').innerHTML = rows || '<tr><td colspan="6" class="empty">暂无数据，点击“扫描 Wi-Fi”</td></tr>';
    $('btn-scan').disabled = !!d.running;
    if (d.running) $('scan-status').textContent = '扫描中…（切 5 GHz 时热点会短暂断开）';
    else $('scan-status').textContent = d.done ? '扫描完成' : '就绪';
  }
  async function pollWifi() {
    try {
      const r = await fetch('/api/results', {cache: 'no-store'});
      renderWifi(await r.json());
    } catch (e) {
      $('scan-status').textContent = '热点切换中，正在重连…';
    }
  }
  $('btn-scan').addEventListener('click', async () => {
    $('btn-scan').disabled = true;
    $('scan-status').textContent = '正在启动扫描…';
    try { await fetch('/api/scan', {method: 'POST'}); } catch (e) {}
    pollWifi();
  });

  /* ---------- BLE 扫描 ---------- */
  function renderBle(d) {
    const devs = d.devs || [];
    let rows = '';
    for (const x of devs) {
      const type = x.type === 1 ? '随机' : (x.type === 0 ? '公共' : x.type);
      rows += '<tr>' +
        '<td class="ssid">' + (x.name ? esc(x.name) : '<i style="color:#8a8a8a">(无名称)</i>') + '</td>' +
        '<td>' + esc(x.addr) + '</td>' +
        '<td>' + type + '</td>' +
        '<td class="' + rssiClass(x.rssi) + '">' + x.rssi + ' dBm</td></tr>';
    }
    $('nble').textContent = devs.length;
    $('tb-ble').innerHTML = rows || '<tr><td colspan="4" class="empty">暂无数据，点击“扫描 BLE 设备”</td></tr>';
    $('btn-ble').disabled = !!d.running;
    $('ble-status').textContent = d.running ? '扫描中…' : (d.done ? '扫描完成' : '就绪');
  }
  async function pollBle() {
    try {
      const r = await fetch('/api/ble/results', {cache: 'no-store'});
      renderBle(await r.json());
    } catch (e) {}
  }
  $('btn-ble').addEventListener('click', async () => {
    $('btn-ble').disabled = true;
    $('ble-status').textContent = '正在启动扫描…';
    try { await fetch('/api/ble/scan', {method: 'POST'}); } catch (e) {}
    pollBle();
  });

  /* ---------- 设置 ---------- */
  const form = $('settings-form');
  async function loadSettings() {
    try {
      const r = await fetch('/api/settings', {cache: 'no-store'});
      const s = await r.json();
      form.ap_ssid.value = s.ap_ssid || '';
      form.ap_pass.value = s.ap_pass || '';
      form.ap_channel.value = s.ap_channel;
      form.ble_scan_sec.value = s.ble_scan_sec;
      form.ap_auth.value = s.ap_auth || 'wpa2_wpa3';
    } catch (e) {
      $('set-status').textContent = '读取设置失败';
    }
  }
  form.addEventListener('submit', async ev => {
    ev.preventDefault();
    $('set-status').textContent = '保存中…';
    const body = new URLSearchParams(new FormData(form)).toString();
    try {
      const r = await fetch('/api/settings', {
        method: 'POST',
        headers: {'Content-Type': 'application/x-www-form-urlencoded'},
        body
      });
      const d = await r.json();
      $('set-status').textContent = d.ok ? '已保存（重启后生效）' : ('保存失败：' + (d.err || ''));
    } catch (e) {
      $('set-status').textContent = '保存失败：连接错误';
    }
  });
  $('btn-defaults').addEventListener('click', () => {
    form.ap_ssid.value = '';
    form.ap_pass.value = 'chimera1234';
    form.ap_channel.value = '6';
    form.ble_scan_sec.value = '8';
    form.ap_auth.value = 'wpa2_wpa3';
    $('set-status').textContent = '已填入默认值，点击“保存设置”后生效';
  });

  /* ---------- 关于 ---------- */
  async function loadInfo() {
    try {
      const r = await fetch('/api/info', {cache: 'no-store'});
      const d = await r.json();
      let rows = '' +
        '<tr><td style="color:#8a8a8a">名称</td><td>' + esc(d.name) + '</td></tr>' +
        '<tr><td style="color:#8a8a8a">版本</td><td>' + esc(d.version) + '</td></tr>' +
        '<tr><td style="color:#8a8a8a">芯片</td><td>' + esc(d.target) + '</td></tr>' +
        '<tr><td style="color:#8a8a8a">STA MAC</td><td>' + esc(d.mac) + '</td></tr>' +
        '<tr><td style="color:#8a8a8a">空闲堆内存</td><td>' + d.free_heap + ' B</td></tr>';
      for (const t of (d.tools || [])) {
        rows += '<tr><td style="color:#8a8a8a">工具</td><td>' + esc(t.name) + ' — ' + esc(t.summary) + '</td></tr>';
      }
      $('tb-info').innerHTML = rows;
    } catch (e) {
      $('tb-info').innerHTML = '<tr><td class="empty">加载失败</td></tr>';
    }
  }

  /* ---------- 启动 ---------- */
  showTab(location.hash.slice(1) || 'scan');
  pollWifi();
  pollBle();
  setInterval(() => {
    if (!$('page-scan').hidden) pollWifi();
    if (!$('page-ble').hidden) pollBle();
  }, 1000);
})();
