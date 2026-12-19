'use strict';

const API = {
  async _try(method, path, body) {
    const opts = { method };
    if (body !== undefined) {
      opts.headers = { 'Content-Type': 'application/json' };
      opts.body = JSON.stringify(body);
    }
    const controller = typeof AbortController !== 'undefined' ? new AbortController() : null;
    let timer = null;
    if (controller) { opts.signal = controller.signal; timer = setTimeout(() => controller.abort(), 8000); }
    try {
      const res = await fetch(path, opts);
      const ct = res.headers.get('content-type') || '';
      const data = ct.includes('application/json') ? await res.json() : await res.text();
      if (!res.ok) throw new Error('HTTP ' + res.status + ' ' + path);
      return data;
    } finally { if (timer) clearTimeout(timer); }
  },
  get(path) { return this._try('GET', path); },
  post(path, body) { return this._try('POST', path, body); }
};

const $ = (id) => document.getElementById(id);
const fmt = (v, d) => (Number.isFinite(v) ? v.toFixed(d) : '--');
function showMsg(el, text, ok) { if (!el) return; el.textContent = text; el.className = 'cfg-status ' + (ok ? 'ok' : 'error'); }

let sensorFails = 0;
let sensorTimer = null;

function uptimeFmt(ms) {
  if (!Number.isFinite(ms)) return '--';
  const s = Math.floor(ms / 1000);
  const h = Math.floor(s / 3600); const m = Math.floor((s % 3600) / 60); const ss = s % 60;
  if (h > 0) return h + 'h ' + m + 'm';
  if (m > 0) return m + 'm ' + ss + 's';
  return ss + 's';
}

async function fetchSensors() {
  try {
    const s = await API.get('/api/sensors');
    sensorFails = 0;
    $('badge-conn').textContent = 'Conectado';
    $('badge-conn').className = 'badge online';

    const mm = Number(s.aberturaMm);
    const raw = Number(s.brutoMm);
    const off = Number(s.offsetMm);
    const vib = Number(s.vibracaoDelta);
    const vibT = Number(s.vibracaoTotal);
    const ativo = !!s.ativo;
    const delta = Number(s.deltaMm);
    const ma = Number(s.correnteMa);
    const v = Number(s.tensaoV);

    if ($('value-mm')) $('value-mm').textContent = fmt(mm, 2);
    if ($('value-raw')) $('value-raw').textContent = fmt(raw, 2);
    if ($('value-offset')) $('value-offset').textContent = fmt(off, 3);
    if ($('value-vib')) $('value-vib').textContent = Number.isFinite(vib) ? String(vib) : '--';
    if ($('value-vib-total')) $('value-vib-total').textContent = Number.isFinite(vibT) ? String(vibT) : '--';
    if ($('value-active')) $('value-active').textContent = ativo ? 'ATIVA' : 'Estavel';
    if ($('value-delta')) $('value-delta').textContent = fmt(delta, 2);
    if ($('value-loop')) $('value-loop').textContent = s.loopStatus || '--';
    if ($('value-elec')) $('value-elec').textContent = (Number.isFinite(ma) ? ma.toFixed(2) + ' mA' : '--') + ' / ' + (Number.isFinite(v) ? v.toFixed(2) + ' V' : '--');
    if ($('value-uptime')) $('value-uptime').textContent = uptimeFmt(Number(s.uptime));

    const alerts = $('header-alerts');
    if (alerts) {
      if (ativo) alerts.innerHTML = '<span class="alert-chip crit">Fissura ativa</span>';
      else if (s.loopStatus === 'aberto') alerts.innerHTML = '<span class="alert-chip warn">Loop aberto</span>';
      else alerts.innerHTML = '<span class="alert-chip ok">Estavel</span>';
    }
    const tick = $('ticker-text');
    if (tick) tick.textContent = (ativo ? 'ATIVA' : 'Estavel') + ' | abertura ' + fmt(mm, 2) + ' mm | vib delta ' + (Number.isFinite(vib)?vib:'--') + ' | loop ' + (s.loopStatus||'--');
  } catch (e) {
    sensorFails++;
    if (sensorFails >= 3) {
      $('badge-conn').textContent = 'Desconectado';
      $('badge-conn').className = 'badge offline';
    }
  }
}

async function loadSystemInfo() {
  try {
    const info = await API.get('/api/system/info');
    if ($('value-wifi-ssid')) $('value-wifi-ssid').textContent = info.staSsid || (info.wifiMode === 'ap' ? 'AP' : '--');
    if ($('value-heap')) $('value-heap').textContent = info.heap ? Math.round(info.heap/1024) + ' kB' : '--';
    if ($('value-device-time')) $('value-device-time').textContent = info.deviceTime || '--';
    const box = $('cfg-system-info');
    if (box) box.textContent = JSON.stringify(info, null, 2);
  } catch (e) { /* ignore */ }
}

async function loadConfig() {
  try {
    const c = await API.get('/api/config');
    if ($('cfg-interval')) $('cfg-interval').value = c.readIntervalMs ?? 1000;
    if ($('cfg-delta')) $('cfg-delta').value = c.activeDeltaMm ?? 0.02;
    if ($('cfg-stable')) $('cfg-stable').value = c.activeStableMs ?? 60000;
  } catch (e) { /* ignore */ }
}

async function saveLimits() {
  const msg = $('cfg-status');
  try {
    await API.post('/api/config', {
      readIntervalMs: Number($('cfg-interval').value),
      activeDeltaMm: Number($('cfg-delta').value),
      activeStableMs: Number($('cfg-stable').value)
    });
    showMsg(msg, 'Parametros salvos.', true);
  } catch (e) { showMsg(msg, 'Erro ao salvar: ' + e.message, false); }
}

async function doCalib(action) {
  const msg = $('calib-status');
  try {
    const r = await API.post('/api/calibration', { action });
    showMsg(msg, (action === 'zero' ? 'Ponto 0 definido.' : 'Offset resetado.') + ' offset=' + r.offsetMm + ' mm', true);
    fetchSensors();
  } catch (e) { showMsg(msg, 'Falha: ' + e.message, false); }
}

async function loadWifi() {
  try {
    const w = await API.get('/api/wifi');
    const mode = w.mode || 'ap';
    $('cfg-wifi-mode').value = mode;
    toggleWifiMode(mode);
    if ($('value-wifi-ssid')) $('value-wifi-ssid').textContent = w.staSsid || w.ssid || '--';
  } catch (e) { /* ignore */ }
}

function toggleWifiMode(mode) {
  const sta = mode === 'sta';
  $('cfg-wifi-sta-row').style.display = sta ? '' : 'none';
  $('cfg-wifi-scan-row').style.display = sta ? '' : 'none';
  $('cfg-wifi-pass-row').style.display = sta ? '' : 'none';
  $('cfg-wifi-ap-row').style.display = sta ? 'none' : '';
  $('cfg-wifi-custom-row').style.display = (sta && $('cfg-wifi-ssid').value === '__custom__') ? '' : 'none';
}

async function scanWifi() {
  const st = $('wifi-scan-status');
  if (st) { st.textContent = 'Buscando...'; st.className = 'cfg-status'; }
  try {
    const r = await API.get('/api/wifi/scan');
    const sel = $('cfg-wifi-ssid');
    const keep = sel.value;
    sel.innerHTML = '<option value="">Selecione uma rede...</option>';
    (r.networks || []).forEach(n => {
      const opt = document.createElement('option');
      opt.value = n.ssid; opt.textContent = n.ssid + ' (' + n.rssi + ' dBm)'; sel.appendChild(opt);
    });
    const custom = document.createElement('option'); custom.value='__custom__'; custom.textContent='Digitar SSID...'; sel.appendChild(custom);
    if (keep) sel.value = keep;
    if (st) { st.textContent = (r.networks||[]).length + ' rede(s)'; st.className = 'cfg-status ok'; }
  } catch (e) { if (st) { st.textContent = 'Falha no scan'; st.className = 'cfg-status error'; } }
}

async function saveWifi() {
  const mode = $('cfg-wifi-mode').value;
  let ssid = $('cfg-wifi-ssid').value;
  if (ssid === '__custom__') ssid = $('cfg-wifi-custom-ssid').value;
  const pass = $('cfg-wifi-pass').value;
  const msg = $('cfg-status');
  try {
    await API.post('/api/wifi', { mode, ssid, pass });
    showMsg(msg, 'Wi-Fi salvo. Reiniciando...', true);
  } catch (e) { showMsg(msg, 'Erro Wi-Fi: ' + e.message, false); }
}

async function loadMqtt() {
  try {
    const m = await API.get('/api/mqtt');
    $('mqtt-ativo').checked = !!m.ativo;
    $('mqtt-host').value = m.host || '';
    $('mqtt-port').value = m.port || 443;
    $('mqtt-path').value = m.path || '';
    $('mqtt-slug').value = m.clienteSlug || '';
    $('mqtt-user').value = m.username || '';
    $('mqtt-abertura-uuid').value = m.aberturaUuid || '';
    $('mqtt-vibracao-uuid').value = m.vibracaoUuid || '';
    $('mqtt-ativo-uuid').value = m.ativoUuid || '';
    $('mqtt-status').textContent = JSON.stringify(m.status || m, null, 2);
  } catch (e) { /* ignore */ }
}

async function saveMqtt() {
  const msg = $('mqtt-msg');
  const body = {
    ativo: $('mqtt-ativo').checked,
    host: $('mqtt-host').value.trim(),
    port: Number($('mqtt-port').value),
    path: $('mqtt-path').value.trim(),
    clienteSlug: $('mqtt-slug').value.trim(),
    username: $('mqtt-user').value.trim(),
    aberturaUuid: $('mqtt-abertura-uuid').value.trim(),
    vibracaoUuid: $('mqtt-vibracao-uuid').value.trim(),
    ativoUuid: $('mqtt-ativo-uuid').value.trim()
  };
  const id = $('mqtt-access-id').value; if (id) body.accessClientId = id;
  const sec = $('mqtt-access-secret').value; if (sec) body.accessClientSecret = sec;
  const pw = $('mqtt-password').value; if (pw) body.password = pw;
  try {
    const r = await API.post('/api/mqtt', body);
    $('mqtt-status').textContent = JSON.stringify(r.status || r, null, 2);
    $('mqtt-access-id').value = ''; $('mqtt-access-secret').value = ''; $('mqtt-password').value = '';
    showMsg(msg, 'MQTT salvo.', true);
  } catch (e) { showMsg(msg, 'Erro MQTT: ' + e.message, false); }
}

function setupTabs() {
  document.querySelectorAll('.tab').forEach(btn => {
    btn.addEventListener('click', () => {
      document.querySelectorAll('.tab').forEach(b => { b.classList.remove('active'); b.setAttribute('aria-selected','false'); });
      document.querySelectorAll('.panel').forEach(p => { p.classList.add('hidden'); p.classList.remove('active'); });
      btn.classList.add('active'); btn.setAttribute('aria-selected','true');
      const panel = $('panel-' + btn.dataset.tab);
      if (panel) { panel.classList.remove('hidden'); panel.classList.add('active'); }
      if (btn.dataset.tab === 'config') { loadConfig(); loadWifi(); loadSystemInfo(); }
      if (btn.dataset.tab === 'mqtt') { loadMqtt(); }
    });
  });
}

function setupFullscreen() {
  const t = $('fs-toggle'); if (!t) return;
  t.addEventListener('change', () => { if (t.checked) document.documentElement.requestFullscreen?.(); else document.exitFullscreen?.(); });
}

function bind() {
  $('btn-zero').addEventListener('click', () => doCalib('zero'));
  $('btn-reset-zero').addEventListener('click', () => doCalib('reset'));
  $('cfg-save-limits').addEventListener('click', saveLimits);
  $('cfg-save-wifi').addEventListener('click', saveWifi);
  $('cfg-wifi-scan').addEventListener('click', scanWifi);
  $('cfg-wifi-mode').addEventListener('change', (e) => toggleWifiMode(e.target.value));
  $('cfg-wifi-ssid').addEventListener('change', () => toggleWifiMode($('cfg-wifi-mode').value));
  $('cfg-sys-info').addEventListener('click', loadSystemInfo);
  $('cfg-restart').addEventListener('click', async () => { try { await API.post('/api/system/restart', {}); } catch(e){} });
  $('mqtt-save').addEventListener('click', saveMqtt);
  $('mqtt-refresh').addEventListener('click', loadMqtt);
}

document.addEventListener('DOMContentLoaded', () => {
  setupTabs(); setupFullscreen(); bind();
  fetchSensors(); loadSystemInfo(); loadWifi();
  sensorTimer = setInterval(fetchSensors, 1500);
  setInterval(loadSystemInfo, 10000);
});
