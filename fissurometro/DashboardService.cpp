#include "DashboardService.h"
#include "WebAssets.h"
#include <WiFi.h>
#include <Preferences.h>

namespace {
bool validSlug(const char* value) {
  if (!value || !*value) return false;
  for (const char* p = value; *p; p++) {
    char c = *p;
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) return false;
  }
  return true;
}
bool validUuid(const char* value) {
  if (!value || strlen(value) != 36) return false;
  for (size_t i = 0; i < 36; i++) {
    char c = value[i];
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F') || c == '-')) return false;
  }
  return true;
}
} // namespace

DashboardService::DashboardService() {}

bool DashboardService::begin(ConfigManager* configMgr, FissureSensorService* sensors,
                             FissConfig* config, DisplayService* display,
                             MqttService* mqtt, TimeService* time) {
  _configMgr = configMgr;
  _sensors = sensors;
  _config = config;
  _display = display;
  _mqtt = mqtt;
  _time = time;
  _server = new WebServer(80);
  setupRoutes();
  _server->begin();
  return true;
}

void DashboardService::loop() { _server->handleClient(); }

void DashboardService::setupRoutes() {
  _server->on("/", HTTP_GET, std::bind(&DashboardService::handleRoot, this));
  _server->on("/style.css", HTTP_GET, std::bind(&DashboardService::handleStyleCss, this));
  _server->on("/app.js", HTTP_GET, std::bind(&DashboardService::handleAppJs, this));
  _server->on("/manifest.json", HTTP_GET, std::bind(&DashboardService::handleManifest, this));
  _server->on("/favicon.svg", HTTP_GET, std::bind(&DashboardService::handleFaviconSvg, this));
  _server->on("/favicon.png", HTTP_GET, std::bind(&DashboardService::handleFavicon, this));
  _server->on("/favicon.ico", HTTP_GET, std::bind(&DashboardService::handleFavicon, this));
  _server->on("/icon-192.png", HTTP_GET, std::bind(&DashboardService::handleIcon192, this));
  _server->on("/icon-512.png", HTTP_GET, std::bind(&DashboardService::handleIcon512, this));
  _server->on("/sw.js", HTTP_GET, std::bind(&DashboardService::handleSwJs, this));

  _server->on("/api/sensors", HTTP_GET, std::bind(&DashboardService::handleSensors, this));
  _server->on("/api/sensors", HTTP_OPTIONS, std::bind(&DashboardService::handleCorsPreflight, this));
  _server->on("/api/config", HTTP_GET, std::bind(&DashboardService::handleConfigGet, this));
  _server->on("/api/config", HTTP_POST, std::bind(&DashboardService::handleConfigPost, this));
  _server->on("/api/config", HTTP_OPTIONS, std::bind(&DashboardService::handleCorsPreflight, this));
  _server->on("/api/calibration", HTTP_POST, std::bind(&DashboardService::handleCalibrationPost, this));
  _server->on("/api/calibration", HTTP_OPTIONS, std::bind(&DashboardService::handleCorsPreflight, this));
  _server->on("/api/mqtt", HTTP_GET, std::bind(&DashboardService::handleMqttGet, this));
  _server->on("/api/mqtt", HTTP_POST, std::bind(&DashboardService::handleMqttPost, this));
  _server->on("/api/mqtt", HTTP_OPTIONS, std::bind(&DashboardService::handleCorsPreflight, this));
  _server->on("/api/system/info", HTTP_GET, std::bind(&DashboardService::handleSystemInfo, this));
  _server->on("/api/system/info", HTTP_OPTIONS, std::bind(&DashboardService::handleCorsPreflight, this));
  _server->on("/api/wifi", HTTP_GET, std::bind(&DashboardService::handleWifiGet, this));
  _server->on("/api/wifi", HTTP_POST, std::bind(&DashboardService::handleWifiPost, this));
  _server->on("/api/wifi", HTTP_OPTIONS, std::bind(&DashboardService::handleCorsPreflight, this));
  _server->on("/api/wifi/scan", HTTP_GET, std::bind(&DashboardService::handleWifiScan, this));
  _server->on("/api/wifi/scan", HTTP_OPTIONS, std::bind(&DashboardService::handleCorsPreflight, this));
  _server->on("/api/system/restart", HTTP_POST, std::bind(&DashboardService::handleSystemRestart, this));
  _server->on("/api/system/restart", HTTP_OPTIONS, std::bind(&DashboardService::handleCorsPreflight, this));
  _server->onNotFound(std::bind(&DashboardService::handleNotFound, this));
}

void DashboardService::handleCorsPreflight() { sendWithCors(204, "text/plain", ""); }
void DashboardService::sendWithCors(int code, const char* contentType, const String& body) {
  _server->sendHeader("Access-Control-Allow-Origin", "*");
  _server->sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  _server->sendHeader("Access-Control-Allow-Headers", "Content-Type");
  _server->send(code, contentType, body);
}

void DashboardService::handleRoot() { sendWithCors(200, "text/html", index_html); }
void DashboardService::handleStyleCss() { sendWithCors(200, "text/css", style_css); }
void DashboardService::handleAppJs() { sendWithCors(200, "application/javascript", app_js); }
void DashboardService::handleManifest() { sendWithCors(200, "application/manifest+json", manifest_json); }
void DashboardService::handleFaviconSvg() { sendWithCors(200, "image/svg+xml", favicon_svg); }
void DashboardService::handleFavicon() { _server->sendHeader("Access-Control-Allow-Origin", "*"); _server->send_P(200, "image/png", reinterpret_cast<const char*>(favicon_png), favicon_png_len); }
void DashboardService::handleIcon192() { _server->sendHeader("Access-Control-Allow-Origin", "*"); _server->send_P(200, "image/png", reinterpret_cast<const char*>(icon_192_png), icon_192_png_len); }
void DashboardService::handleIcon512() { _server->sendHeader("Access-Control-Allow-Origin", "*"); _server->send_P(200, "image/png", reinterpret_cast<const char*>(icon_512_png), icon_512_png_len); }
void DashboardService::handleSwJs() { _server->sendHeader("Cache-Control", "no-cache"); sendWithCors(200, "application/javascript", sw_js); }

void DashboardService::handleSensors() {
  DynamicJsonDocument doc(768);
  FissureReading r = _sensors ? _sensors->reading() : FissureReading();
  doc["encoderOk"] = r.encoderOk;
  if (!isnan(r.relativeMm)) doc["aberturaMm"] = serialized(String(r.relativeMm, 2));
  if (!isnan(r.rawMm)) doc["brutoMm"] = serialized(String(r.rawMm, 2));
  if (!isnan(r.offsetMm)) doc["offsetMm"] = serialized(String(r.offsetMm, 3));
  if (!isnan(r.currentMa)) doc["correnteMa"] = serialized(String(r.currentMa, 3));
  if (!isnan(r.voltageV)) doc["tensaoV"] = serialized(String(r.voltageV, 3));
  doc["loopStatus"] = (r.loopStatus == LOOP_OK) ? "ok" : (r.loopStatus == LOOP_OPEN ? "aberto" : "saturado");
  doc["vibracaoTotal"] = r.vibrationTotal;
  doc["vibracaoDelta"] = r.vibrationDelta;
  doc["ativo"] = r.active;
  if (!isnan(r.deltaMm)) doc["deltaMm"] = serialized(String(r.deltaMm, 2));
  doc["ageMs"] = r.ageMs;
  doc["uptime"] = millis();
  String json; serializeJson(doc, json);
  sendWithCors(200, "application/json", json);
}

void DashboardService::handleConfigGet() {
  FissConfig cfg = _configMgr ? _configMgr->load() : FissConfig();
  DynamicJsonDocument doc(256);
  doc["readIntervalMs"] = cfg.readIntervalMs;
  doc["offsetMm"] = serialized(String(cfg.offsetMm, 3));
  doc["activeDeltaMm"] = serialized(String(cfg.activeDeltaMm, 3));
  doc["activeStableMs"] = cfg.activeStableMs;
  String json; serializeJson(doc, json);
  sendWithCors(200, "application/json", json);
}

void DashboardService::handleConfigPost() {
  if (!_configMgr) { sendWithCors(500, "application/json", "{\"error\":\"config indisponivel\"}"); return; }
  String body = _server->arg("plain");
  DynamicJsonDocument doc(256);
  if (deserializeJson(doc, body)) { sendWithCors(400, "application/json", "{\"error\":\"json invalido\"}"); return; }
  FissConfig cfg = _configMgr->load();
  if (doc.containsKey("readIntervalMs")) {
    long v = doc["readIntervalMs"].as<long>();
    if (v < SENSOR_INTERVAL_MIN_MS) v = SENSOR_INTERVAL_MIN_MS;
    if (v > SENSOR_INTERVAL_MAX_MS) v = SENSOR_INTERVAL_MAX_MS;
    cfg.readIntervalMs = static_cast<uint16_t>(v);
  }
  if (doc.containsKey("activeDeltaMm")) cfg.activeDeltaMm = doc["activeDeltaMm"].as<float>();
  if (doc.containsKey("activeStableMs")) {
    unsigned long v = doc["activeStableMs"].as<unsigned long>();
    if (v < 1000) v = 1000;
    cfg.activeStableMs = static_cast<uint32_t>(v);
  }
  cfg.version = FISS_CONFIG_VERSION;
  if (!_configMgr->save(cfg)) { sendWithCors(500, "application/json", "{\"error\":\"falha ao salvar\"}"); return; }
  if (_config) *_config = cfg;
  if (_sensors) _sensors->setConfig(_config);
  sendWithCors(200, "application/json", "{\"ok\":true}");
}

void DashboardService::handleCalibrationPost() {
  if (!_sensors || !_configMgr || !_config) { sendWithCors(500, "application/json", "{\"error\":\"indisponivel\"}"); return; }
  String body = _server->arg("plain");
  DynamicJsonDocument doc(128);
  if (deserializeJson(doc, body)) { sendWithCors(400, "application/json", "{\"error\":\"json invalido\"}"); return; }
  const char* action = doc["action"] | "";
  bool ok = false;
  if (strcmp(action, "zero") == 0) ok = _sensors->setZero();
  else if (strcmp(action, "reset") == 0) ok = _sensors->resetZero();
  else { sendWithCors(400, "application/json", "{\"error\":\"acao invalida\"}"); return; }
  if (!ok) { sendWithCors(500, "application/json", "{\"error\":\"falha na calibracao\"}"); return; }
  _config->offsetMm = _sensors->offsetMm();
  _configMgr->save(*_config);
  DynamicJsonDocument out(128);
  out["ok"] = true;
  out["offsetMm"] = serialized(String(_config->offsetMm, 3));
  String json; serializeJson(out, json);
  sendWithCors(200, "application/json", json);
}

void DashboardService::handleMqttGet() {
  if (!_mqtt) { sendWithCors(500, "application/json", "{\"error\":\"mqtt indisponivel\"}"); return; }
  sendWithCors(200, "application/json", _mqtt->configJson());
}

void DashboardService::handleMqttPost() {
  if (!_mqtt) { sendWithCors(500, "application/json", "{\"error\":\"mqtt indisponivel\"}"); return; }
  String body = _server->arg("plain");
  DynamicJsonDocument doc(1536);
  if (deserializeJson(doc, body)) { sendWithCors(400, "application/json", "{\"error\":\"json invalido\"}"); return; }
  MqttConfig cfg = _mqtt->config();
  auto getStr = [&doc](const char* key, char* dest, size_t size) { if (doc.containsKey(key) && !doc[key].isNull()) { const char* v = doc[key].as<const char*>(); snprintf(dest, size, "%s", v ? v : ""); } };
  auto getSecret = [&doc](const char* key, char* dest, size_t size) { if (doc.containsKey(key) && !doc[key].isNull()) { const char* v = doc[key].as<const char*>(); if (v && *v) snprintf(dest, size, "%s", v); } };

  getStr("host", cfg.host, sizeof(cfg.host));
  getStr("path", cfg.path, sizeof(cfg.path));
  getStr("username", cfg.username, sizeof(cfg.username));
  getStr("clienteSlug", cfg.clienteSlug, sizeof(cfg.clienteSlug));
  getStr("aberturaUuid", cfg.aberturaUuid, sizeof(cfg.aberturaUuid));
  getStr("vibracaoUuid", cfg.vibracaoUuid, sizeof(cfg.vibracaoUuid));
  getStr("ativoUuid", cfg.ativoUuid, sizeof(cfg.ativoUuid));
  getStr("aberturaUnidade", cfg.aberturaUnidade, sizeof(cfg.aberturaUnidade));
  getStr("vibracaoUnidade", cfg.vibracaoUnidade, sizeof(cfg.vibracaoUnidade));
  getStr("ativoUnidade", cfg.ativoUnidade, sizeof(cfg.ativoUnidade));
  getSecret("accessClientId", cfg.accessClientId, sizeof(cfg.accessClientId));
  getSecret("accessClientSecret", cfg.accessClientSecret, sizeof(cfg.accessClientSecret));
  getSecret("password", cfg.password, sizeof(cfg.password));
  if (doc.containsKey("port")) { long port = doc["port"].as<long>(); if (port > 0 && port <= 65535) cfg.port = static_cast<uint16_t>(port); }
  if (doc.containsKey("ativo")) cfg.ativo = doc["ativo"].as<bool>() ? 1 : 0;
  auto clampInterval = [](unsigned long v) { if (v < 1000UL) return 1000UL; if (v > 3600000UL) return 3600000UL; return v; };
  if (doc.containsKey("aberturaIntervalMs")) cfg.aberturaIntervalMs = clampInterval(doc["aberturaIntervalMs"].as<unsigned long>());
  if (doc.containsKey("vibracaoIntervalMs")) cfg.vibracaoIntervalMs = clampInterval(doc["vibracaoIntervalMs"].as<unsigned long>());
  if (doc.containsKey("ativoIntervalMs")) cfg.ativoIntervalMs = clampInterval(doc["ativoIntervalMs"].as<unsigned long>());
  if (doc.containsKey("aberturaDelta")) cfg.aberturaDelta = doc["aberturaDelta"].as<float>();

  if (!validSlug(cfg.clienteSlug) || !validUuid(cfg.aberturaUuid) || !validUuid(cfg.vibracaoUuid) || !validUuid(cfg.ativoUuid)) {
    sendWithCors(400, "application/json", "{\"error\":\"slug ou uuid invalido\"}");
    return;
  }
  if (!_mqtt->saveConfig(cfg)) { sendWithCors(500, "application/json", "{\"error\":\"falha ao salvar MQTT\"}"); return; }
  sendWithCors(200, "application/json", _mqtt->configJson());
}

void DashboardService::handleSystemInfo() {
  DynamicJsonDocument doc(768);
  doc["uptime"] = millis();
  doc["heap"] = ESP.getFreeHeap();
  doc["minHeap"] = ESP.getMinFreeHeap();
  doc["wifiClients"] = (WiFi.getMode() & WIFI_AP) ? WiFi.softAPgetStationNum() : 0;
  doc["wifiMode"] = (WiFi.getMode() & WIFI_STA) && WiFi.status() == WL_CONNECTED ? "sta" : "ap";
  doc["wifiApAtivo"] = (WiFi.getMode() & WIFI_AP) != 0;
  doc["ip"] = (WiFi.getMode() & WIFI_STA) && WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : WiFi.softAPIP().toString();
  doc["staSsid"] = (WiFi.getMode() & WIFI_STA) && WiFi.status() == WL_CONNECTED ? WiFi.SSID() : "";
  doc["display"] = _display && _display->available();
  if (_time) { doc["deviceTime"] = _time->isoLocal(); doc["deviceTimeUtc"] = _time->isoUtc(); doc["ntpSynced"] = _time->synced(); doc["timezone"] = "America/Sao_Paulo (UTC-3)"; }
  if (_display && _display->available()) { char addr[8]; snprintf(addr, sizeof(addr), "0x%02X", _display->address()); doc["displayAddr"] = addr; }
  String json; serializeJson(doc, json);
  sendWithCors(200, "application/json", json);
}

void DashboardService::handleWifiGet() {
  Preferences prefs;
  prefs.begin("fiss-wifi", true);
  String mode = prefs.getString("mode", "ap");
  String staSsid = prefs.getString("ssid", "");
  prefs.end();
  const bool staAtivo = (WiFi.getMode() & WIFI_STA) != 0;
  const bool staConectado = staAtivo && WiFi.status() == WL_CONNECTED;
  const bool apAtivo = (WiFi.getMode() & WIFI_AP) != 0;
  DynamicJsonDocument doc(512);
  doc["mode"] = staConectado ? "sta" : "ap";
  doc["ssid"] = staConectado ? WiFi.SSID() : FISS_AP_SSID;
  doc["staSsid"] = staConectado ? WiFi.SSID() : staSsid;
  doc["staConectado"] = staConectado;
  doc["staIp"] = staConectado ? WiFi.localIP().toString() : "";
  doc["staRssi"] = staConectado ? WiFi.RSSI() : 0;
  doc["apSsid"] = FISS_AP_SSID;
  doc["apAtivo"] = apAtivo;
  doc["apIp"] = apAtivo ? WiFi.softAPIP().toString() : "";
  doc["configured"] = true;
  String json; serializeJson(doc, json);
  sendWithCors(200, "application/json", json);
}

void DashboardService::handleWifiScan() {
  struct ScannedNetwork { String ssid; int32_t rssi; int32_t channel; bool secure; };
  const int MAX_NETWORKS = 24;
  ScannedNetwork found[MAX_NETWORKS];
  int total = 0;
  int count = WiFi.scanNetworks(false, false);
  if (count > 0) {
    for (int i = 0; i < count && total < MAX_NETWORKS; i++) {
      String ssid = WiFi.SSID(i);
      if (ssid.length() == 0) continue;
      bool duplicate = false;
      for (int j = 0; j < total; j++) if (found[j].ssid == ssid) { duplicate = true; break; }
      if (duplicate) continue;
      found[total].ssid = ssid; found[total].rssi = WiFi.RSSI(i); found[total].channel = WiFi.channel(i); found[total].secure = WiFi.encryptionType(i) != WIFI_AUTH_OPEN; total++;
    }
    for (int i = 1; i < total; i++) { ScannedNetwork key = found[i]; int j = i - 1; while (j >= 0 && found[j].rssi < key.rssi) { found[j + 1] = found[j]; j--; } found[j + 1] = key; }
  }
  WiFi.scanDelete();
  DynamicJsonDocument doc(3072);
  JsonArray networks = doc.createNestedArray("networks");
  for (int i = 0; i < total; i++) { JsonObject item = networks.createNestedObject(); item["ssid"] = found[i].ssid; item["rssi"] = found[i].rssi; item["channel"] = found[i].channel; item["secure"] = found[i].secure; }
  doc["count"] = total; doc["error"] = count < 0 ? "falha ao varrer" : "";
  String json; serializeJson(doc, json);
  sendWithCors(200, "application/json", json);
}

void DashboardService::handleWifiPost() {
  String body = _server->arg("plain");
  DynamicJsonDocument doc(384);
  if (deserializeJson(doc, body)) { sendWithCors(400, "application/json", "{\"error\":\"json invalido\"}"); return; }
  String mode = doc["mode"] | "ap";
  if (mode != "ap" && mode != "sta") { sendWithCors(400, "application/json", "{\"error\":\"modo invalido\"}"); return; }
  Preferences prefs; prefs.begin("fiss-wifi", false); prefs.putString("mode", mode);
  if (mode == "sta") {
    String ssid = doc["ssid"] | ""; String pass = doc["pass"] | "";
    if (ssid.length() == 0) { prefs.end(); sendWithCors(400, "application/json", "{\"error\":\"ssid obrigatorio\"}"); return; }
    prefs.putString("ssid", ssid); prefs.putString("pass", pass);
  } else { prefs.remove("apSsid"); prefs.remove("apPass"); }
  prefs.end();
  sendWithCors(200, "application/json", "{\"ok\":true,\"restart\":true}");
  delay(200); ESP.restart();
}

void DashboardService::handleSystemRestart() { sendWithCors(200, "application/json", "{\"ok\":true}"); delay(200); ESP.restart(); }
void DashboardService::handleNotFound() { sendWithCors(404, "text/plain", "Nao encontrado"); }
