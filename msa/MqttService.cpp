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

void copyField(char* dest, size_t size, JsonVariant value, const char* fallback) {
  const char* src = value.isNull() ? nullptr : value.as<const char*>();
  if (!src || !*src) src = fallback;
  snprintf(dest, size, "%s", src);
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

}  // namespace

MqttService::MqttService() {}

bool MqttService::begin(ConfigManager* configMgr, SensorService* sensors,
                        const MsaConfig* config, TimeService* timeService) {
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
  Serial.println(_cfg.ativo ? "habilitado" : "desabilitado (configure na aba MQTT)");
  return true;
}

void MqttService::loadConfig() {
  if (!_configMgr) return;
  Preferences prefs;
  if (!prefs.begin("msa-mqtt", true)) return;
  size_t len = prefs.getBytesLength("cfg");
  if (len == sizeof(MqttConfig)) {
    MqttConfig stored;
    prefs.getBytes("cfg", &stored, sizeof(stored));
    if (stored.version == 2) _cfg = stored;
  }
  prefs.end();
}

bool MqttService::saveConfig(const MqttConfig& cfg) {
  if (!_configMgr) return false;
  MqttConfig stored = cfg;
  stored.version = 2;

  Preferences prefs;
  if (!prefs.begin("msa-mqtt", false)) return false;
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
  _ws.setInsecure();

  // Sem delay(): o connect acontece no proximo _ws.loop(), liberando o HTTP.
  _ws.beginSSL(_cfg.host, _cfg.port, _cfg.path, nullptr, "mqtt");
}

void MqttService::bumpBackoff() {
  // Broker fora do ar: evita rajada de handshakes TLS que travam o painel web.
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

  // Watchdog: o broker nao respondeu nada (PINGRESP/PUBACK) por 90 s.
  if (_mqttConnected && now - _lastRxMs > 90000) {
    _lastError = "sem_resposta";
    Serial.print("WS: watchdog sem resposta do broker, uptime=");
    Serial.print(now / 1000);
    Serial.println("s");
    bumpBackoff();
    applyConfig();
    return;
  }
  // WebSocket aberto, mas o CONNACK nunca chegou.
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
    uint32_t interval = _config ? _config->readIntervalMs : 2000;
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
  *p++ = 0x04;  // MQTT 3.1.1

  uint8_t flags = 0x02;  // clean session
  bool hasUser = *_cfg.username != '\0';
  bool hasPass = *_cfg.password != '\0';
  if (hasUser) flags |= 0x80;
  if (hasUser && hasPass) flags |= 0x40;
  *p++ = flags;
  *p++ = 0x00;
  *p++ = 60;  // keep alive

  char clientId[40];
  uint64_t mac = ESP.getEfuseMac();
  snprintf(clientId, sizeof(clientId), "msa-%08X", static_cast<uint32_t>(mac & 0xFFFFFFFFULL));
  appendString(p, clientId);
  if (hasUser) appendString(p, _cfg.username);
  if (hasUser && hasPass) appendString(p, _cfg.password);

  uint8_t packet[256];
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
  return;
}

bool MqttService::publishField(const char* campo, const char* uuid,
                               const char* unidade, float valor) {
  if (!_mqttConnected || !uuid || !*uuid) return false;

  // Verificar intervalo mínimo e mudança drástica
  uint32_t now = millis();
  uint32_t intervalMs = 60000;  // padrão 1 min
  float delta = 0.0f;
  bool* lastSet = nullptr;
  float* lastVal = nullptr;
  uint32_t* lastPubMs = nullptr;

  if (strcmp(campo, "pressao") == 0) {
    intervalMs = _cfg.pressaoIntervalMs;
    delta = _cfg.pressaoDelta;
    lastSet = &_lastPressaoSet;
    lastVal = &_lastPressaoVal;
    lastPubMs = &_lastPressaoPublishMs;
  } else if (strcmp(campo, "temperatura") == 0) {
    intervalMs = _cfg.temperaturaIntervalMs;
    delta = _cfg.temperaturaDelta;
    lastSet = &_lastTemperaturaSet;
    lastVal = &_lastTemperaturaVal;
    lastPubMs = &_lastTemperaturaPublishMs;
  } else if (strcmp(campo, "umidade") == 0) {
    intervalMs = _cfg.umidadeIntervalMs;
    delta = _cfg.umidadeDelta;
    lastSet = &_lastUmidadeSet;
    lastVal = &_lastUmidadeVal;
    lastPubMs = &_lastUmidadePublishMs;
  }

  // Sanidade: nunca publicar em rajada nem com delta negativo.
  if (intervalMs < 1000) intervalMs = 1000;
  if (delta < 0.0f) delta = 0.0f;

  // Se não passou o intervalo mínimo e não há mudança drástica, não publicar
  if (*lastSet && (now - *lastPubMs < intervalMs)) {
    float diff = fabsf(valor - *lastVal);
    if (diff < delta) {
      return false;  // muito cedo e mudança pequena
    }
  }

  char topic[128];
  snprintf(topic, sizeof(topic), "geofissura/%s/sensors/%s", _cfg.clienteSlug, uuid);

  DynamicJsonDocument doc(384);
  doc["valor"] = static_cast<double>(valor);
  doc["unidade"] = unidade;
  doc["evento_id"] = String("msa-") + String(millis()) + "-" +
                     String(++_seq) + "-" + campo;

  JsonObject meta = doc.createNestedObject("metadata");
  meta["origem"] = "msa";
  meta["campo"] = campo;
  meta["uptimeMs"] = millis();
  if (_time && _time->synced()) {
    meta["hora_dispositivo"] = _time->isoLocal();
    meta["hora_dispositivo_utc"] = _time->isoUtc();
    char epoch[24];
    snprintf(epoch, sizeof(epoch), "%llu",
             static_cast<unsigned long long>(_time->epochUtcMs()));
    meta["epoch_ms"] = epoch;
  }

  String payload;
  serializeJson(doc, payload);

  size_t topicLen = strlen(topic);
  size_t payloadLen = payload.length();
  if (topicLen > 600 || payloadLen > 600) return false;

  uint8_t body[1300];
  uint8_t* p = body;
  appendString(p, topic);
  *p++ = static_cast<uint8_t>(_packetId >> 8);
  *p++ = static_cast<uint8_t>(_packetId & 0xFF);
  memcpy(p, payload.c_str(), payloadLen);
  p += payloadLen;

  uint8_t packet[1310];
  uint8_t* out = packet;
  *out++ = 0x32;  // PUBLISH QoS 1
  encodeRemainingLength(out, static_cast<size_t>(p - body));
  memcpy(out, body, static_cast<size_t>(p - body));
  out += static_cast<size_t>(p - body);

  if (!_ws.sendBIN(packet, static_cast<size_t>(out - packet))) return false;

  _packetId++;
  if (_packetId == 0) _packetId = 1;
  _lastPublish = _time && _time->synced() ? _time->isoLocal() : String("--");

  // Salvar último valor e tempo de publicação por sensor
  if (strcmp(campo, "pressao") == 0) {
    _lastPressaoVal = valor;
    _lastPressaoPublishMs = millis();
    _lastPressaoSet = true;
  } else if (strcmp(campo, "temperatura") == 0) {
    _lastTemperaturaVal = valor;
    _lastTemperaturaPublishMs = millis();
    _lastTemperaturaSet = true;
  } else if (strcmp(campo, "umidade") == 0) {
    _lastUmidadeVal = valor;
    _lastUmidadePublishMs = millis();
    _lastUmidadeSet = true;
  }

  return true;
}

bool MqttService::publishAll() {
  if (!_mqttConnected || !_sensors) return false;

  EnvironmentReading r = _sensors->reading();
  uint32_t interval = _config ? _config->readIntervalMs : 2000;
  if (interval < 500) interval = 500;
  if (r.ageMs > interval * 3) return false;

  bool any = false;
  bool hasPressure = !isnan(r.pressureHpa);
  bool hasTemp = !isnan(r.temperatureC);
  bool hasHum = !isnan(r.humidityPct);

  if (hasPressure) {
    float value = r.pressureHpa;
    String unit(_cfg.pressaoUnidade);
    unit.toLowerCase();
    if (unit == "mm" || unit == "mmhg") value *= 0.750061683f;
    if (publishField("pressao", _cfg.pressaoUuid, _cfg.pressaoUnidade, value)) {
      any = true;
    }
  }
  if (hasTemp && publishField("temperatura", _cfg.temperaturaUuid,
                              _cfg.temperaturaUnidade, r.temperatureC)) {
    any = true;
  }
  if (hasHum && publishField("umidade", _cfg.umidadeUuid,
                             _cfg.umidadeUnidade, r.humidityPct)) {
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
  doc["pressaoUuid"] = _cfg.pressaoUuid;
  doc["temperaturaUuid"] = _cfg.temperaturaUuid;
  doc["umidadeUuid"] = _cfg.umidadeUuid;
  doc["pressaoUnidade"] = _cfg.pressaoUnidade;
  doc["temperaturaUnidade"] = _cfg.temperaturaUnidade;
  doc["umidadeUnidade"] = _cfg.umidadeUnidade;
  doc["pressaoIntervalMs"] = _cfg.pressaoIntervalMs;
  doc["pressaoDelta"] = _cfg.pressaoDelta;
  doc["temperaturaIntervalMs"] = _cfg.temperaturaIntervalMs;
  doc["temperaturaDelta"] = _cfg.temperaturaDelta;
  doc["umidadeIntervalMs"] = _cfg.umidadeIntervalMs;
  doc["umidadeDelta"] = _cfg.umidadeDelta;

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
