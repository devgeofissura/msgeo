'use strict';

const API = {
  async _try(method, path, body) {
    const opts = { method };
    if (body !== undefined) {
      opts.headers = { 'Content-Type': 'application/json' };
      opts.body = JSON.stringify(body);
    }
    // O ESP32 atende uma requisicao por vez; sem timeout a fila travava a UI.
    const controller = typeof AbortController !== 'undefined' ? new AbortController() : null;
    let timer = null;
    if (controller) {
      opts.signal = controller.signal;
      timer = setTimeout(() => controller.abort(), 8000);
    }
    try {
      const res = await fetch(path, opts);
      const ct = res.headers.get('content-type') || '';
      const data = ct.includes('application/json') ? await res.json() : await res.text();
      if (!res.ok) throw new Error('HTTP ' + res.status + ' ' + path);
      return data;
    } finally {
      if (timer) clearTimeout(timer);
    }
  },
  get(path) { return this._try('GET', path); },
  post(path, body) { return this._try('POST', path, body); }
};

const state = { online: false, activeTab: 'home' };
let sensorFails = 0;
let sensorTimer = null;
const $ = (id) => document.getElementById(id);
const fmt = (v, d) => (Number.isFinite(v) ? v.toFixed(d) : '--');
const signed = (v, d) => (Number.isFinite(v) ? (v >= 0 ? '+' : '') + v.toFixed(d) : '--');
// Tolerante a HTML antigo em cache: nao quebra a aba se o campo nao existir.
const setVal = (id, value) => { const el = $(id); if (el) el.value = value; };
const setChecked = (id, value) => { const el = $(id); if (el) el.checked = !!value; };
const setText = (id, value) => { const el = $(id); if (el) el.textContent = value; };

function uptimeText(ms) {
  if (!Number.isFinite(ms)) return '--';
  const total = Math.floor(ms / 1000);
  const h = Math.floor(total / 3600);
  const m = Math.floor((total % 3600) / 60);
  const s = total % 60;
  return (h ? h + 'h ' : '') + m + 'm ' + s + 's';
}

function setOnline(ok) {
  state.online = !!ok;
  const badge = $('badge-conn');
  if (!badge) return;
  badge.textContent = ok ? 'Conectado' : 'Desconectado';
  badge.className = 'badge ' + (ok ? 'online' : 'offline');
}

function setStatus(message, isError) {
  const el = $('cfg-status');
  if (!el) return;
  el.textContent = message || '';
  el.className = 'cfg-status' + (isError ? ' error' : '');
}

function setTag(id, ok, labels) {
  const el = $(id);
  if (!el) return;
  el.textContent = ok ? labels[0] : labels[1];
  el.className = 'sensor-tag ' + (ok ? 'ok' : 'fail');
}

function renderAlerts(alerts) {
  const box = $('header-alerts');
  if (!box) return;
  const items = [];
  if (alerts && alerts.fire) items.push(['INCÊNDIO', 'crit']);
  if (alerts && alerts.rain) items.push(['Chuva provável', 'warn']);
  if (alerts && alerts.hot) items.push(['Calor', 'warn']);
  if (alerts && alerts.cold) items.push(['Frio', 'info']);
  if (alerts && alerts.dry) items.push(['Ar seco', 'warn']);
  if (!items.length) items.push(['Sem avisos', 'ok']);
  box.innerHTML = items.map(([text, kind]) => '<span class="alert-chip ' + kind + '">' + text + '</span>').join('');
}

function selectTab(name) {
  state.activeTab = name;
  document.querySelectorAll('.tab').forEach((tab) => {
    const active = tab.getAttribute('data-tab') === name;
    tab.classList.toggle('active', active);
    tab.setAttribute('aria-selected', active ? 'true' : 'false');
  });
  ['home', 'config', 'mqtt'].forEach((n) => {
    const p = $('panel-' + n);
    if (!p) return;
    p.classList.toggle('active', n === name);
    p.classList.toggle('hidden', n !== name);
  });
  if (name === 'config') {
    loadConfig();
    loadWifi();
  }
  if (name === 'mqtt') {
    loadMqtt();
  }
  try { history.replaceState(null, '', '#' + name); } catch (e) {}
  try { localStorage.setItem('msa-tab', name); } catch (e) {}
}

function initTabs() {
  document.querySelectorAll('.tab').forEach((tab) => {
    tab.addEventListener('click', () => selectTab(tab.getAttribute('data-tab')));
  });
  let saved = '';
  try { saved = localStorage.getItem('msa-tab') || ''; } catch (e) {}
  const hash = location.hash.replace('#', '');
  const tabs = ['home', 'config', 'mqtt'];
  selectTab(tabs.includes(hash) ? hash : (tabs.includes(saved) ? saved : 'home'));
}

function applyWifiMode() {
  const sel = $('cfg-wifi-mode');
  if (!sel) return;
  const isSta = sel.value === 'sta';
  ['cfg-wifi-sta-row', 'cfg-wifi-scan-row', 'cfg-wifi-pass-row'].forEach((id) => {
    const el = $(id);
    if (el) el.style.display = isSta ? 'flex' : 'none';
  });
  ['cfg-wifi-ap-row'].forEach((id) => {
    const el = $(id);
    if (el) el.style.display = isSta ? 'none' : 'flex';
  });
  if (isSta) onSsidChoice();
  else {
    const custom = $('cfg-wifi-custom-row');
    if (custom) custom.style.display = 'none';
  }
}

function onSsidChoice() {
  const sel = $('cfg-wifi-ssid');
  const custom = $('cfg-wifi-custom-row');
  if (!sel || !custom) return;
  custom.style.display = sel.value === '__custom__' ? 'flex' : 'none';
  if (sel.value === '__custom__') $('cfg-wifi-custom-ssid').focus();
}

function setSsidChoice(ssid) {
  const sel = $('cfg-wifi-ssid');
  if (!sel) return;
  if (!ssid) {
    sel.value = '';
    onSsidChoice();
    return;
  }
  let exists = false;
  for (const option of sel.options) {
    if (option.value === ssid) { exists = true; break; }
  }
  if (!exists) {
    const option = document.createElement('option');
    option.value = ssid;
    option.textContent = ssid;
    sel.appendChild(option);
  }
  sel.value = ssid;
  onSsidChoice();
}

function setScanStatus(message, isError) {
  const el = $('wifi-scan-status');
  if (!el) return;
  el.textContent = message || '';
  el.classList.toggle('error', Boolean(isError));
}

async function scanNetworks() {
  const button = $('cfg-wifi-scan');
  const sel = $('cfg-wifi-ssid');
  if (!button || !sel) return;
  const previous = sel.value;
  button.disabled = true;
  setScanStatus('Buscando redes...', false);
  try {
    const data = await API.get('/api/wifi/scan');
    while (sel.options.length > 2) sel.remove(2);
    const seen = new Set();
    (data.networks || []).forEach((net) => {
      if (!net.ssid || seen.has(net.ssid)) return;
      seen.add(net.ssid);
      const option = document.createElement('option');
      option.value = net.ssid;
      const detail = net.rssi + ' dBm' + (net.channel ? ' · ch ' + net.channel : '') + (net.secure ? ', seguro' : '');
      option.textContent = net.ssid + '  (' + detail + ')';
      sel.appendChild(option);
    });
    if (previous && previous !== '__custom__' && !seen.has(previous)) {
      const option = document.createElement('option');
      option.value = previous;
      option.textContent = previous;
      sel.appendChild(option);
    }
    if (previous && Array.from(sel.options).some((option) => option.value === previous)) sel.value = previous;
    else sel.value = '';
    setScanStatus(data.error ? 'Erro: ' + data.error : (data.count || 0) + ' rede(s) encontrada(s).', Boolean(data.error));
    onSsidChoice();
  } catch (error) {
    setScanStatus('Erro ao buscar: ' + error.message, true);
  } finally {
    button.disabled = false;
  }
}

function initWifiMode() {
  const sel = $('cfg-wifi-mode');
  if (!sel) return;
  sel.addEventListener('change', () => {
    applyWifiMode();
    if (sel.value === 'sta') scanNetworks();
  });
  const ssid = $('cfg-wifi-ssid');
  if (ssid) ssid.addEventListener('change', onSsidChoice);
  const button = $('cfg-wifi-scan');
  if (button) button.addEventListener('click', scanNetworks);
  applyWifiMode();
}

function initFullscreen() {
  const cb = $('fs-toggle');
  if (!cb) return;
  cb.addEventListener('change', async () => {
    try {
      if (cb.checked) {
        const el = document.documentElement;
        if (el.requestFullscreen) await el.requestFullscreen();
        else if (el.webkitRequestFullscreen) await el.webkitRequestFullscreen();
      } else {
        if (document.exitFullscreen) await document.exitFullscreen();
        else if (document.webkitExitFullscreen) await document.webkitExitFullscreen();
      }
    } catch (e) { cb.checked = false; }
  });
  document.addEventListener('fullscreenchange', () => {
    cb.checked = !!(document.fullscreenElement || document.webkitFullscreenElement);
  });
}

function initPwa() {
  if ('serviceWorker' in navigator) {
    navigator.serviceWorker.register('/sw.js').catch(() => {});
  }
}

async function fetchSensors() {
  try {
    const s = await API.get('/api/sensors');
    sensorFails = 0;
    setOnline(true);

    const temp = fmt(s.temperature, 1);
    const hum = fmt(s.humidity, 1);
    const pressure = fmt(s.pressure, 1);
    $('value-temp').textContent = temp;
    $('value-hum').textContent = hum;
    $('value-pressure').textContent = pressure;
    $('value-bmp-temp').textContent = fmt(s.bmpTemperature, 1);
    $('value-age').textContent = Number.isFinite(s.ageMs) ? (s.ageMs / 1000).toFixed(1) + ' s' : '--';

    $('ticker-text').textContent = 'T ' + temp + '°C  |  UR ' + hum + '%  |  P ' + pressure + ' hPa';

    setTag('tag-aht', s.aht === true, ['AHT20 ok', 'AHT20 ausente']);
    setTag('tag-aht-hum', s.aht === true, ['AHT20 ok', 'AHT20 ausente']);
    setTag('tag-bmp', s.bmp === true, ['BMP280 ok', 'BMP280 ausente']);

    renderAlerts(s.alerts || {});
    $('value-trend30m').textContent = signed(s.alerts && s.alerts.trend30m, 2) + ' hPa';
    $('value-trend3h').textContent = signed(s.alerts && s.alerts.trend3h, 2) + ' hPa';
    $('value-temprise').textContent = signed(s.alerts && s.alerts.tempRise, 2) + ' °C';
    $('trend-note').textContent = (s.alerts && s.alerts.trendReady) ? 'Tendência disponível' : 'Coletando histórico de pressão...';
    if (s.fishing) {
      const actEl = $('value-fishing-activity');
      const recEl = $('value-fishing-rec');
      if (actEl) {
        actEl.textContent = s.fishing.activity || '--';
        actEl.className = 'sensor-tag ' + (s.fishing.activity === 'otimo' ? 'ok' : s.fishing.activity === 'bom' ? 'ok' : s.fishing.activity === 'dificil' ? 'warn' : 'crit');
      }
      if (recEl) recEl.textContent = s.fishing.recommendation || '--';
    }
    $('value-uptime').textContent = uptimeText(s.uptime);
  } catch (error) {
    // Tolera falhas isoladas: o ESP32 atende uma requisicao por vez.
    sensorFails++;
    if (sensorFails >= 3) setOnline(false);
  }
  // Encadeado (nao setInterval) para nao empilhar requisicoes no servidor.
  // Aba oculta (celular bloqueado/outra aba) nao precisa consumir o ESP32.
  if (!document.hidden) sensorTimer = setTimeout(fetchSensors, 3000);
  else sensorTimer = null;
}

async function loadConfig() {
  try {
    const cfg = await API.get('/api/config');
    $('cfg-interval').value = cfg.readIntervalMs;
    $('cfg-hot').value = cfg.hotC;
    $('cfg-cold').value = cfg.coldC;
    $('cfg-dry').value = cfg.dryHumidityPct;
    $('cfg-rain').value = cfg.rainHumidityPct;
    $('value-interval').textContent = (cfg.readIntervalMs / 1000).toFixed(1) + ' s';
    setOnline(true);
  } catch (error) {
    setStatus('Sem resposta do dispositivo (' + error.message + '). Verifique a rede e recarregue.', true);
  }
}

async function loadWifi() {
  try {
    const wifi = await API.get('/api/wifi');
    $('cfg-wifi-mode').value = wifi.mode || 'ap';
    setSsidChoice(wifi.staSsid || '');
    applyWifiMode();
    setOnline(true);
  } catch (error) {
    // O indicador Conectado/Desconectado e responsabilidade do poll de sensores.
  }
}

async function fetchSystemInfo() {
  try {
    const info = await API.get('/api/system/info');
    $('cfg-system-info').textContent = JSON.stringify(info, null, 2);
    $('value-heap').textContent = (info.heap / 1024).toFixed(1) + ' KB';
    $('value-display').textContent = info.display ? (info.displayAddr || 'ok') : 'ausente';
    const timeEl = $('value-device-time');
    if (timeEl) {
      timeEl.textContent = info.deviceTime
        ? info.deviceTime + (info.ntpSynced ? '' : ' (sem NTP)')
        : '--';
    }
    const wifiEl = $('value-wifi-ssid');
    if (wifiEl) {
      const modo = info.wifiMode || 'ap';
      const ssid = info.staSsid || '';
      wifiEl.textContent = modo === 'sta' && ssid ? ssid : 'AP msgeo';
      wifiEl.className = (modo === 'sta' && ssid) ? 'sensor-tag ok' : 'sensor-tag fail';
    }
    setOnline(true);
  } catch (error) {
    // O indicador Conectado/Desconectado e responsabilidade do poll de sensores.
  }
}

async function saveLimits() {
  try {
    await API.post('/api/config', {
      readIntervalMs: Number($('cfg-interval').value),
      hotC: Number($('cfg-hot').value),
      coldC: Number($('cfg-cold').value),
      dryHumidityPct: Number($('cfg-dry').value),
      rainHumidityPct: Number($('cfg-rain').value)
    });
    setStatus('Limites salvos.', false);
    loadConfig();
    setOnline(true);
  } catch (error) {
    setStatus('Erro ao salvar limites: ' + error.message, true);
  }
}

async function saveWifi() {
  try {
    const mode = $('cfg-wifi-mode').value;
    const selected = $('cfg-wifi-ssid').value;
    const ssid = (selected === '__custom__' ? $('cfg-wifi-custom-ssid').value : selected).trim();
    if (mode === 'sta' && !ssid) {
      setStatus('Selecione ou digite o SSID.', true);
      return;
    }
    const payload = mode === 'sta'
      ? { mode, ssid, pass: $('cfg-wifi-pass').value }
      : { mode: 'ap' };
    await API.post('/api/wifi', payload);
    setStatus('Wi-Fi salvo. Reiniciando...', false);
    setOnline(true);
  } catch (error) {
    setStatus('Erro ao salvar Wi-Fi: ' + error.message, true);
  }
}

async function loadMqtt() {
  try {
    const cfg = await API.get('/api/mqtt');
    setChecked('mqtt-ativo', cfg.ativo);
    setVal('mqtt-host', cfg.host || '');
    setVal('mqtt-port', cfg.port || 443);
    setVal('mqtt-path', cfg.path || '');
    setVal('mqtt-slug', cfg.clienteSlug || '');
    setVal('mqtt-user', cfg.username || '');
    setVal('mqtt-pressao-uuid', cfg.pressaoUuid || '');
    setVal('mqtt-pressao-unidade', cfg.pressaoUnidade || '');
    setVal('mqtt-temp-uuid', cfg.temperaturaUuid || '');
    setVal('mqtt-temp-unidade', cfg.temperaturaUnidade || '');
    setVal('mqtt-umid-uuid', cfg.umidadeUuid || '');
    setVal('mqtt-umid-unidade', cfg.umidadeUnidade || '');
    setVal('mqtt-pressao-interval', cfg.pressaoIntervalMs || 60000);
    setVal('mqtt-pressao-delta', cfg.pressaoDelta || 1.0);
    setVal('mqtt-temperatura-interval', cfg.temperaturaIntervalMs || 60000);
    setVal('mqtt-temperatura-delta', cfg.temperaturaDelta || 1.0);
    setVal('mqtt-umid-interval', cfg.umidadeIntervalMs || 60000);
    setVal('mqtt-umid-delta', cfg.umidadeDelta || 2.0);
    setVal('mqtt-access-id', '');
    setVal('mqtt-access-secret', '');
    setVal('mqtt-password', '');
    const accessId = $('mqtt-access-id');
    const accessSecret = $('mqtt-access-secret');
    const password = $('mqtt-password');
    if (accessId) accessId.placeholder = cfg.accessClientIdDefinido ? 'Salvo (oculto)' : 'Client ID';
    if (accessSecret) accessSecret.placeholder = cfg.accessClientSecretDefinido ? 'Salvo (oculto)' : 'Client Secret';
    if (password) password.placeholder = cfg.passwordDefinido ? 'Salvo (oculto)' : 'Senha MQTT';
    renderMqttStatus(cfg.status);
    setOnline(true);
  } catch (error) {
    const msg = $('mqtt-msg');
    if (msg) {
      msg.textContent = 'Sem resposta do dispositivo (' + error.message + '). Verifique a rede e recarregue.';
      msg.className = 'cfg-status error';
    }
  }
}

function renderMqttStatus(status) {
  const box = $('mqtt-status');
  if (!box) return;
  if (!status) {
    box.textContent = '--';
    box.className = 'sys-info';
    return;
  }
  const ok = status.wsConectado && status.mqttConectado;
  box.className = 'sys-info ' + (ok ? 'ok' : 'error');
  const pub = Number(status.publicacoes || 0);
  const ack = Number(status.acks || 0);
  box.textContent =
    'MQTT: ' + (ok ? 'conectado' : 'desconectado') + '\n' +
    'WebSocket: ' + (status.wsConectado ? 'sim' : 'nao') + '\n' +
    'Publicacoes: ' + pub + '\n' +
    'Acks: ' + ack + '\n' +
    (status.erro ? 'Erro: ' + status.erro : '');
}

async function refreshMqttStatus() {
  try {
    const cfg = await API.get('/api/mqtt');
    renderMqttStatus(cfg.status);
    setOnline(true);
  } catch (error) {
    // O indicador Conectado/Desconectado e responsabilidade do poll de sensores.
  }
}

async function saveMqtt() {
  try {
    await API.post('/api/mqtt', {
      ativo: $('mqtt-ativo').checked,
      host: $('mqtt-host').value.trim(),
      port: Number($('mqtt-port').value),
      path: $('mqtt-path').value.trim(),
      clienteSlug: $('mqtt-slug').value.trim(),
      username: $('mqtt-user').value.trim(),
      accessClientId: $('mqtt-access-id').value.trim(),
      accessClientSecret: $('mqtt-access-secret').value.trim(),
      password: $('mqtt-password').value,
      pressaoUuid: $('mqtt-pressao-uuid').value.trim(),
      pressaoUnidade: $('mqtt-pressao-unidade').value.trim() || 'mm',
      temperaturaUuid: $('mqtt-temp-uuid').value.trim(),
      temperaturaUnidade: $('mqtt-temp-unidade').value.trim() || 'C',
      umidadeUuid: $('mqtt-umid-uuid').value.trim(),
      umidadeUnidade: $('mqtt-umid-unidade').value.trim() || '%',
      pressaoIntervalMs: Number($('mqtt-pressao-interval').value) || 60000,
      pressaoDelta: Number($('mqtt-pressao-delta').value) || 1.0,
      temperaturaIntervalMs: Number($('mqtt-temperatura-interval').value) || 60000,
      temperaturaDelta: Number($('mqtt-temperatura-delta').value) || 1.0,
      umidadeIntervalMs: Number($('mqtt-umid-interval').value) || 60000,
      umidadeDelta: Number($('mqtt-umid-delta').value) || 2.0
    });
    $('mqtt-msg').textContent = 'MQTT salvo. Reconectando...';
    $('mqtt-msg').className = 'cfg-status';
    setOnline(true);
    loadMqtt();
  } catch (error) {
    $('mqtt-msg').textContent = 'Erro ao salvar MQTT: ' + error.message;
    $('mqtt-msg').className = 'cfg-status error';
  }
}

async function restart() {
  try {
    await API.post('/api/system/restart', {});
    setStatus('Reiniciando...', false);
  } catch (error) {
    setStatus('Erro ao reiniciar: ' + error.message, true);
  }
}

function init() {
  initTabs();
  initWifiMode();
  initFullscreen();
  initPwa();

  $('cfg-save-limits').addEventListener('click', saveLimits);
  $('cfg-save-wifi').addEventListener('click', saveWifi);
  $('mqtt-save').addEventListener('click', saveMqtt);
  $('mqtt-refresh').addEventListener('click', refreshMqttStatus);
  $('cfg-sys-info').addEventListener('click', fetchSystemInfo);
  $('cfg-restart').addEventListener('click', restart);

  // O ESP32 atende uma requisicao por vez: carrega em serie.
  (async () => {
    await fetchSensors();
    await loadConfig();
    await loadWifi();
    await fetchSystemInfo();
  })();

  document.addEventListener('visibilitychange', () => {
    if (document.hidden) {
      if (sensorTimer) {
        clearTimeout(sensorTimer);
        sensorTimer = null;
      }
    } else if (!sensorTimer) {
      fetchSensors();
    }
  });
}

init();
