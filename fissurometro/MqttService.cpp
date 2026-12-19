#include "MqttService.h"
#include <ArduinoJson.h>

namespace {

void encodeRemainingLength(uint8_t*& p, size_t length) {
  do {
    uint8_t digit = static_cast<uint8_t>(length % 128);
    length /= 128;
    if (length) digit |= 0x80;
    *p++ = digit;
  } while (length);
}

void appendString(uint8_t*& p, const char* value) {
  if (!value) value = "";
  size_t len = strlen(value);
  if (len > 65535) len = 65535;
  *p++ = static_cast<uint8_t>(len >> 8);
  *p++ = static_cast<uint8_t>(len & 0xFF);
  memcpy(p, value, len);
  p += len;
}

bool validUuid(const char* value) {
  if (!value) return false;
  size_t len = strlen(value);
  if (len != 36) return false;
  for (size_t i = 0; i < len; i++) {
    char c = value[i];
    bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
              (c >= 'A' && c <= 'F') || c == '-';
    if (!ok) return false;
  }
  return true;
}

bool validSlug(const char* value) {
  if (!value || !*value) return false;
  for (const char* p = value; *p; p++) {
    char c = *p;
    bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
    if (!ok) return false;
  }
  return true;
}

const char* loopStatusName(LoopStatus s) {
  switch (s) {
    case LOOP_OK: return "ok";
    case LOOP_OPEN: return "aberto";
    case LOOP_SATURATED: return "saturado";
    default: return "desconhecido";
  }
}

}  // namespace

MqttService::MqttService() {}

bool MqttService::begin(ConfigManager* configMgr, FissureSensorService* sensors,
                        const FissConfig* config, TimeService* timeService) {
  _configMgr = configMgr;
  _sensors = sensors;
  _config = config;
  _time = timeService;

  loadConfig();

  _ws.onEvent([this](WStype_t type, uint8_t* payload, size_t length) {
    onWsEvent(type, payload, length);
  });
  _started = true;
  applyConfig();

  Serial.print("MqttService: ");
  Serial.println(_cfg.ativo ? "habilitado" : "desabilitado");
  return true;
}

void MqttService::loadConfig() {
  if (!_configMgr) return;
  Preferences prefs;
  if (!prefs.begin("fiss-mqtt", true)) return;
  size_t len = prefs.getBytesLength("cfg");
  if (len == sizeof(MqttConfig)) {
    MqttConfig stored;
    prefs.getBytes("cfg", &stored, sizeof(stored));
    if (stored.version == 1) _cfg = stored;
  }
  prefs.end();
}

bool MqttService::saveConfig(const MqttConfig& cfg) {
  MqttConfig stored = cfg;
  stored.version = 1;

  Preferences prefs;
  if (!prefs.begin("fiss-mqtt", false)) return false;
  size_t written = prefs.putBytes("cfg", &stored, sizeof(stored));
  prefs.end();
  if (written != sizeof(stored)) return false;

  _cfg = stored;
  _reconnectMs = 5000;
  applyConfig();
  return true;
}

void MqttService::applyConfig() {
  if (!_started) return;

  _ws.disconnect();
  _wsConnected = false;
  _mqttConnected = false;
  _pending = true;
  _pendingConnect = false;
  _lastRxMs = millis();

  if (!_cfg.ativo || !*_cfg.host || !*_cfg.clienteSlug) {
    return;
  }

  String headers;
  if (_useAccessHeaders && *_cfg.accessClientId) {
    headers += "CF-Access-Client-Id: ";
    headers += _cfg.accessClientId;
    headers += "\r\n";
  }
  if (_useAccessHeaders && *_cfg.accessClientSecret) {
    headers += "CF-Access-Client-Secret: ";
    headers += _cfg.accessClientSecret;
    headers += "\r\n";
  }
  _ws.setExtraHeaders(headers.c_str());
  _ws.setReconnectInterval(_reconnectMs);
#ifdef ESP8266
  _ws.setInsecure();
#endif
  _ws.beginSSL(_cfg.host, _cfg.port, _cfg.path, "", "mqtt");
}

void MqttService::bumpBackoff() {
  _reconnectMs = _reconnectMs >= 60000 ? 60000 : _reconnectMs * 2;
  Serial.print("WS: proxima tentativa em ");
  Serial.print(_reconnectMs / 1000);
  Serial.println("s");
}

void MqttService::loop() {
  if (!_started || !_cfg.ativo) return;
  _ws.loop();

  uint32_t now = millis();
  if (_pendingConnect && now - _pendingConnectMs >= 200) {
    _pendingConnect = false;
    sendConnect();
  }

  if (_mqttConnected && now - _lastRxMs > 90000) {
    _lastError = "sem_resposta";
    Serial.println("WS: watchdog sem resposta do broker, reconectando");
    bumpBackoff();
    applyConfig();
    return;
  }
  if (_wsConnected && !_mqttConnected && !_pendingConnect &&
      _lastError.indexOf("connack") < 0 && now - _lastRxMs > 30000) {
    _lastError = "sem_connack";
    Serial.println("WS: watchdog sem CONNACK, reconectando");
    bumpBackoff();
    applyConfig();
    return;
  }

  if (_mqttConnected) {
    if (now - _lastPingMs >= 30000) {
      _lastPingMs = now;
      sendPing();
    }
    uint32_t interval = _config ? _config->readIntervalMs : 1000;
    if (interval < 500) interval = 500;
    if (now - _lastPublishMs >= interval) {
      _lastPublishMs = now;
      publishAll();
    }
  }
}

void MqttService::onWsEvent(WStype_t type, uint8_t* payload, size_t length) {
  switch (type) {
    case WStype_CONNECTED:
      _wsConnected = true;
      _reconnectMs = 5000;
      _lastError = "";
      Serial.println("WS: CONNECTED");
      _pendingConnect = true;
      _pendingConnectMs = millis();
      break;
    case WStype_BIN:
      if (payload && length) handleMqttPacket(payload, length);
      break;
    case WStype_DISCONNECTED:
      _wsConnected = false;
      _mqttConnected = false;
      _lastError = payload && length ? String(reinterpret_cast<char*>(payload)) : String("desconectado");
      Serial.print("WS: DISCONNECTED (");
      Serial.print(_lastError);
      Serial.print(") uptime=");
      Serial.print(millis() / 1000);
      Serial.print("s heap=");
      Serial.println(ESP.getFreeHeap());
      break;
    case WStype_ERROR:
      _lastError = "erro_websocket";
      Serial.println("WS: ERROR");
      break;
    default:
      break;
  }
}

void MqttService::sendConnect() {
  Serial.println("WS: enviando MQTT CONNECT...");
  uint8_t body[256];
  uint8_t* p = body;

  appendString(p, "MQTT");
  *p++ = 0x04;

  uint8_t flags = 0x02;
  bool hasUser = *_cfg.username != '\0';
  bool hasPass = *_cfg.password != '\0';
  if (hasUser) flags |= 0x80;
  if (hasUser && hasPass) flags |= 0x40;
  *p++ = flags;
  *p++ = 0x00;
  *p++ = 60;

  char clientId[40];
  uint64_t mac = ESP.getEfuseMac();
  snprintf(clientId, sizeof(clientId), "fiss-%08X", static_cast<uint32_t>(mac & 0xFFFFFFFFULL));
  appendString(p, clientId);
  if (hasUser) appendString(p, _cfg.username);
  if (hasUser && hasPass) appendString(p, _cfg.password);

  uint8_t packet[300];
  uint8_t* out = packet;
  *out++ = 0x10;
  encodeRemainingLength(out, static_cast<size_t>(p - body));
  memcpy(out, body, static_cast<size_t>(p - body));
  out += static_cast<size_t>(p - body);

  size_t packetLen = static_cast<size_t>(out - packet);
  Serial.print("WS: CONNECT len=");
  Serial.println(packetLen);
  bool ok = _ws.sendBIN(packet, packetLen);
  Serial.print("WS: CONNECT ok=");
  Serial.println(ok ? "true" : "false");
}

void MqttService::sendPing() {
  if (!_mqttConnected) return;
  uint8_t ping[2] = {0xC0, 0x00};
  _ws.sendBIN(ping, sizeof(ping));
}

void MqttService::handleMqttPacket(uint8_t* payload, size_t length) {
  _lastRxMs = millis();
  if (length >= 4 && payload[0] == 0x20) {
    if (payload[3] == 0x00) {
      _mqttConnected = true;
      _lastPingMs = millis();
      _lastError = "";
      Serial.println("WS: CONNACK ok");
      if (_pending) publishAll();
    } else {
      _mqttConnected = false;
      _lastError = "connack_" + String(payload[3]);
      Serial.print("WS: CONNACK recusado, codigo=");
      Serial.println(payload[3]);
    }
    return;
  }
  if (length >= 2 && payload[0] == 0x40) {
    _acked++;
  }
}

bool MqttService::publishField(const char* campo, const char* uuid,
                               const char* unidade, float valor,
                               const FissureReading& r) {
  if (!_mqttConnected || !uuid || !*uuid) return false;

  uint32_t now = millis();
  uint32_t intervalMs = 5000;
  float delta = 0.0f;
  bool* lastSet = nullptr;
  float* lastVal = nullptr;
  uint32_t* lastPubMs = nullptr;

  if (strcmp(campo, "abertura") == 0) {
    intervalMs = _cfg.aberturaIntervalMs;
    delta = _cfg.aberturaDelta;
    lastSet = &_lastAberturaSet;
    lastVal = &_lastAberturaVal;
    lastPubMs = &_lastAberturaPublishMs;
  } else if (strcmp(campo, "vibracao") == 0) {
    intervalMs = _cfg.vibracaoIntervalMs;
    delta = _cfg.vibracaoDelta;
    lastSet = &_lastVibracaoSet;
    lastVal = &_lastVibracaoVal;
    lastPubMs = &_lastVibracaoPublishMs;
  } else if (strcmp(campo, "ativo") == 0) {
    intervalMs = _cfg.ativoIntervalMs;
    delta = _cfg.ativoDelta;
    lastSet = &_lastAtivoSet;
    lastVal = &_lastAtivoVal;
    lastPubMs = &_lastAtivoPublishMs;
  }

  if (intervalMs < 1000) intervalMs = 1000;
  if (delta < 0.0f) delta = 0.0f;

  if (*lastSet && (now - *lastPubMs < intervalMs)) {
    float diff = fabsf(valor - *lastVal);
    if (diff < delta) return false;
  }

  char topic[128];
  snprintf(topic, sizeof(topic), "geofissura/%s/sensors/%s", _cfg.clienteSlug, uuid);

  DynamicJsonDocument doc(512);
  // abertura com 0.01mm
  if (strcmp(campo, "abertura") == 0) {
    doc["valor"] = serialized(String(valor, 2));
  } else {
    doc["valor"] = static_cast<double>(valor);
  }
  doc["unidade"] = unidade;
  doc["evento_id"] = String("fiss-") + String(millis()) + "-" + String(++_seq) + "-" + campo;

  JsonObject meta = doc.createNestedObject("metadata");
  meta["origem"] = "fissurometro";
  meta["campo"] = campo;
  meta["uptimeMs"] = millis();
  meta["offset_mm"] = serialized(String(r.offsetMm, 3));
  if (!isnan(r.rawMm)) meta["bruto_mm"] = serialized(String(r.rawMm, 3));
  if (!isnan(r.currentMa)) meta["corrente_ma"] = serialized(String(r.currentMa, 3));
  if (!isnan(r.voltageV)) meta["tensao_v"] = serialized(String(r.voltageV, 3));
  meta["status_loop"] = loopStatusName(r.loopStatus);
  meta["vibracao_total"] = r.vibrationTotal;
  meta["ativo"] = r.active;
  if (_time && _time->synced()) {
    meta["hora_dispositivo"] = _time->isoLocal();
    meta["hora_dispositivo_utc"] = _time->isoUtc();
    char epoch[24];
    snprintf(epoch, sizeof(epoch), "%llu", static_cast<unsigned long long>(_time->epochUtcMs()));
    meta["epoch_ms"] = epoch;
  }

  String payload;
  serializeJson(doc, payload);

  size_t topicLen = strlen(topic);
  size_t payloadLen = payload.length();
  if (topicLen > 700 || payloadLen > 900) return false;

  uint8_t body[1200];
  uint8_t* p = body;
  appendString(p, topic);
  *p++ = static_cast<uint8_t>(_packetId >> 8);
  *p++ = static_cast<uint8_t>(_packetId & 0xFF);
  memcpy(p, payload.c_str(), payloadLen);
  p += payloadLen;

  uint8_t packet[1250];
  uint8_t* out = packet;
  *out++ = 0x32;
  encodeRemainingLength(out, static_cast<size_t>(p - body));
  memcpy(out, body, static_cast<size_t>(p - body));
  out += static_cast<size_t>(p - body);

  if (!_ws.sendBIN(packet, static_cast<size_t>(out - packet))) return false;

  _packetId++;
  if (_packetId == 0) _packetId = 1;
  _lastPublish = _time && _time->synced() ? _time->isoLocal() : String("--");

  if (lastSet) { *lastVal = valor; *lastPubMs = now; *lastSet = true; }
  return true;
}

bool MqttService::publishAll() {
  if (!_mqttConnected || !_sensors) return false;

  FissureReading r = _sensors->reading();
  uint32_t vibDelta = _sensors->consumeVibrationDelta();
  r.vibrationDelta = vibDelta;
  r.vibrationTotal = _sensors->reading().vibrationTotal;

  uint32_t interval = _config ? _config->readIntervalMs : 1000;
  if (interval < 500) interval = 500;
  if (r.ageMs > interval * 5) return false;

  bool any = false;
  if (!isnan(r.relativeMm)) {
    if (publishField("abertura", _cfg.aberturaUuid, _cfg.aberturaUnidade, r.relativeMm, r)) any = true;
  }
  // vibração: publica delta do intervalo
  if (publishField("vibracao", _cfg.vibracaoUuid, _cfg.vibracaoUnidade, static_cast<float>(vibDelta), r)) {
    any = true;
  }
  // ativo: 0/1
  if (publishField("ativo", _cfg.ativoUuid, _cfg.ativoUnidade, r.active ? 1.0f : 0.0f, r)) {
    any = true;
  }

  if (any) _published++;
  _pending = false;
  return any;
}

String MqttService::statusJson() const {
  DynamicJsonDocument doc(512);
  doc["ativo"] = _cfg.ativo == 1;
  doc["wsConectado"] = _wsConnected;
  doc["mqttConectado"] = _mqttConnected;
  doc["publicacoes"] = _published;
  doc["acks"] = _acked;
  doc["ultimaPublicacao"] = _lastPublish;
  doc["erro"] = _lastError;
  if (_time) {
    doc["horaDispositivo"] = _time->isoLocal();
    doc["ntpSincronizado"] = _time->synced();
  }
  String out;
  serializeJson(doc, out);
  return out;
}

String MqttService::configJson() const {
  DynamicJsonDocument doc(1536);
  doc["ativo"] = _cfg.ativo == 1;
  doc["host"] = _cfg.host;
  doc["port"] = _cfg.port;
  doc["path"] = _cfg.path;
  doc["accessClientIdDefinido"] = *_cfg.accessClientId != '\0';
  doc["accessClientSecretDefinido"] = *_cfg.accessClientSecret != '\0';
  doc["username"] = _cfg.username;
  doc["passwordDefinido"] = *_cfg.password != '\0';
  doc["clienteSlug"] = _cfg.clienteSlug;
  doc["aberturaUuid"] = _cfg.aberturaUuid;
  doc["vibracaoUuid"] = _cfg.vibracaoUuid;
  doc["ativoUuid"] = _cfg.ativoUuid;
  doc["aberturaUnidade"] = _cfg.aberturaUnidade;
  doc["vibracaoUnidade"] = _cfg.vibracaoUnidade;
  doc["ativoUnidade"] = _cfg.ativoUnidade;
  doc["aberturaIntervalMs"] = _cfg.aberturaIntervalMs;
  doc["aberturaDelta"] = _cfg.aberturaDelta;
  doc["vibracaoIntervalMs"] = _cfg.vibracaoIntervalMs;
  doc["vibracaoDelta"] = _cfg.vibracaoDelta;
  doc["ativoIntervalMs"] = _cfg.ativoIntervalMs;
  doc["ativoDelta"] = _cfg.ativoDelta;

  JsonObject status = doc.createNestedObject("status");
  status["ativo"] = _cfg.ativo == 1;
  status["wsConectado"] = _wsConnected;
  status["mqttConectado"] = _mqttConnected;
  status["publicacoes"] = _published;
  status["acks"] = _acked;
  status["ultimaPublicacao"] = _lastPublish;
  status["erro"] = _lastError;
  if (_time) {
    status["horaDispositivo"] = _time->isoLocal();
    status["ntpSincronizado"] = _time->synced();
  }

  String out;
  serializeJson(doc, out);
  return out;
}
