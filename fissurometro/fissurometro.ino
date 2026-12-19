#include <WiFi.h>
#include <esp_system.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <Wire.h>

#include "HardwareConfig.h"
#include "ConfigManager.h"
#include "DashboardService.h"
#include "FissureSensorService.h"
#include "DisplayService.h"
#include "TimeService.h"
#include "MqttService.h"

ConfigManager configMgr;
FissureSensorService sensorService;
DisplayService display;
TimeService timeService;
MqttService mqttService;
DashboardService dashboard;

FissConfig cfg;

unsigned long lastHeartbeat = 0;
unsigned long lastHealth = 0;
unsigned long lastWifiLostMs = 0;
bool wifiWasConnected = false;
bool wifiFallbackAp = false;
String staTargetSsid = "";
String staTargetPass = "";

static MqttConfig cfgSerial;
static bool cfgSerialCarregada = false;

static MqttConfig& cfgSerialAtual() {
  if (!cfgSerialCarregada) {
    cfgSerial = mqttService.config();
    cfgSerialCarregada = true;
  }
  return cfgSerial;
}

static bool readSerialLine(char* dest, size_t size) {
  size_t n = 0;
  const uint32_t t0 = millis();
  while (millis() - t0 < 4000) {
    while (Serial.available()) {
      const char c = static_cast<char>(Serial.read());
      if (c == '\n' || c == '\r') {
        if (n == 0) continue;
        dest[n] = '\0';
        return true;
      }
      if (n + 1 < size) dest[n++] = c;
    }
    delay(5);
  }
  dest[0] = '\0';
  return false;
}

static void setCfgField(char* dest, size_t size, char label) {
  const bool ok = readSerialLine(dest, size);
  Serial.print("CFG ");
  Serial.print(label);
  Serial.println(ok ? " ok" : " falhou");
}

static void printResetReason(esp_reset_reason_t reason) {
  Serial.print("Reset anterior: ");
  Serial.print(static_cast<int>(reason));
  switch (reason) {
    case ESP_RST_POWERON:   Serial.println(" (power-on)"); break;
    case ESP_RST_EXT:       Serial.println(" (reset externo)"); break;
    case ESP_RST_SW:        Serial.println(" (software)"); break;
    case ESP_RST_PANIC:     Serial.println(" (panic/crash)"); break;
    case ESP_RST_INT_WDT:   Serial.println(" (watchdog de interrupcao)"); break;
    case ESP_RST_TASK_WDT:  Serial.println(" (watchdog de task)"); break;
    case ESP_RST_WDT:       Serial.println(" (watchdog)"); break;
    case ESP_RST_BROWNOUT:  Serial.println(" (BROWNOUT - queda de tensao)"); break;
    case ESP_RST_DEEPSLEEP: Serial.println(" (deep sleep)"); break;
    default:                Serial.println(" (desconhecido)"); break;
  }
}

static bool connectGeoServerWiFi() {
  DisplayService::addBootNotice("TENTANDO GEOSERVER");
  const size_t passLen = strlen(FISS_GEO_WIFI_PASS);
  Serial.print("geoserver: tamanho da senha local = ");
  Serial.println(passLen);
  if (passLen == 0) {
    Serial.println("geoserver: senha local nao configurada (local_secrets.h)");
    DisplayService::addBootNotice("GEOSERVER SEM SENHA");
    return false;
  }

  WiFi.mode(WIFI_AP_STA);
  staTargetSsid = FISS_GEO_WIFI_SSID;
  staTargetPass = FISS_GEO_WIFI_PASS;
  bool ok = false;
  for (uint8_t tentativa = 1; tentativa <= 2 && !ok; tentativa++) {
    WiFi.disconnect(true, false, 1000);
    delay(tentativa == 1 ? 100 : 600);
    Serial.print("Conectando em "); Serial.print(FISS_GEO_WIFI_SSID);
    Serial.print(" (tentativa "); Serial.print(tentativa); Serial.println(")");
    WiFi.begin(FISS_GEO_WIFI_SSID, FISS_GEO_WIFI_PASS);
    const uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) {
      delay(250);
      Serial.print(".");
    }
    Serial.println();
    ok = WiFi.status() == WL_CONNECTED;
  }
  if (!ok) {
    Serial.print("Falha ao conectar em geoserver (WiFi.status=");
    Serial.print(WiFi.status()); Serial.println(")");
    DisplayService::addBootNotice("GEOSERVER FALHOU");
    return false;
  }
  WiFi.setAutoReconnect(true);
  DisplayService::addBootNotice("GEOSERVER OK");
  Serial.print("geoserver IP: "); Serial.println(WiFi.localIP());

  Preferences wifiPrefs;
  wifiPrefs.begin("fiss-wifi", false);
  wifiPrefs.putString("mode", "sta");
  wifiPrefs.putString("ssid", FISS_GEO_WIFI_SSID);
  wifiPrefs.putString("pass", FISS_GEO_WIFI_PASS);
  wifiPrefs.end();

  uint32_t t1 = millis();
  while (millis() - t1 < 3000 && WiFi.gatewayIP() == IPAddress(0,0,0,0)) {
    delay(100);
  }
  return true;
}

static void printReading() {
  FissureReading r = sensorService.reading();
  Serial.println("=== Fissurômetro ===");
  Serial.print("Abertura (relativa): "); if (isnan(r.relativeMm)) Serial.println("--"); else { Serial.print(r.relativeMm, 2); Serial.println(" mm"); }
  Serial.print("Bruto: "); if (isnan(r.rawMm)) Serial.println("--"); else { Serial.print(r.rawMm, 2); Serial.println(" mm"); }
  Serial.print("Offset: "); Serial.print(r.offsetMm, 3); Serial.println(" mm");
  Serial.print("Corrente: "); if (isnan(r.currentMa)) Serial.println("--"); else { Serial.print(r.currentMa, 3); Serial.println(" mA"); }
  Serial.print("Tensao: "); if (isnan(r.voltageV)) Serial.println("--"); else { Serial.print(r.voltageV, 3); Serial.println(" V"); }
  Serial.print("Loop: "); Serial.println(r.loopStatus == LOOP_OK ? "OK" : (r.loopStatus == LOOP_OPEN ? "ABERTO" : "SATURADO"));
  Serial.print("Vibracao total: "); Serial.println(r.vibrationTotal);
  Serial.print("Vibracao delta: "); Serial.println(r.vibrationDelta);
  Serial.print("Ativo: "); Serial.println(r.active ? "SIM" : "NAO");
  Serial.print("Idade (ms): "); Serial.println(r.ageMs);
}

static void retryStaConnection() {
  if (staTargetSsid.length() == 0) return;
  WiFi.disconnect(false, false, 500);
  delay(100);
  WiFi.begin(staTargetSsid.c_str(), staTargetPass.c_str());
  Serial.print("Wi-Fi: nova tentativa em "); Serial.println(staTargetSsid);
}

static void checkWifiLink() {
  if (wifiFallbackAp) return;
  const bool staMode = (WiFi.getMode() & WIFI_STA) != 0;
  if (staMode && WiFi.status() == WL_CONNECTED) {
    if (lastWifiLostMs != 0) {
      DisplayService::setRuntimeNotice("WIFI RECONECTADO");
      Serial.print("Wi-Fi reconectado. IP: "); Serial.println(WiFi.localIP());
    }
    wifiWasConnected = true;
    lastWifiLostMs = 0;
    return;
  }
  if (!staMode) return;
  if (!wifiWasConnected) {
    if (lastWifiLostMs == 0 || millis() - lastWifiLostMs >= 20000) {
      lastWifiLostMs = millis();
      WiFi.setAutoReconnect(true);
      retryStaConnection();
    }
    return;
  }
  if (lastWifiLostMs == 0) {
    lastWifiLostMs = millis();
    DisplayService::setRuntimeNotice("WIFI PERDIDO");
    Serial.println("Wi-Fi perdido - reconectando com AP no ar");
    return;
  }
  if (millis() - lastWifiLostMs < 15000) return;
  lastWifiLostMs = millis();
  WiFi.setAutoReconnect(true);
  retryStaConnection();
  DisplayService::setRuntimeNotice("RECONECTANDO WIFI");
}

void setup() {
  Serial.begin(115200);
  Serial.println();
  esp_reset_reason_t reason = esp_reset_reason();
  printResetReason(reason);
  Serial.println("=== FISSUROMETRO - Monitor de Fissura (Geofissura) ===");
  Serial.println("Encoder: GPIO34 (4-20mA / 150R)  Vibracao: GPIO4");
  Serial.println();

  if (configMgr.begin()) {
    cfg = configMgr.load();
    Serial.println("Configuracao carregada do NVS");
  } else {
    Serial.println("Falha ao iniciar NVS, usando defaults");
  }

  WiFi.setSleep(false);
  WiFi.setTxPower(WIFI_POWER_11dBm);
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(FISS_AP_SSID);
  Serial.print("AP config: "); Serial.print(FISS_AP_SSID);
  Serial.print(" http://"); Serial.println(WiFi.softAPIP());

  Preferences wifiPrefs;
  wifiPrefs.begin("fiss-wifi", true);
  String wifiMode = wifiPrefs.getString("mode", "ap");
  String wifiSsid = wifiPrefs.getString("ssid", "");
  String wifiPass = wifiPrefs.getString("pass", "");
  wifiPrefs.end();

  if (wifiMode == "sta" && wifiSsid.length() > 0) {
    staTargetSsid = wifiSsid;
    staTargetPass = wifiPass;
  } else {
    staTargetSsid = FISS_GEO_WIFI_SSID;
    staTargetPass = FISS_GEO_WIFI_PASS;
  }

  bool staOk = false;
  if (wifiMode == "sta" && wifiSsid.length() > 0) {
    char notice[22];
    snprintf(notice, sizeof(notice), "CFG: %.14s", wifiSsid.c_str());
    DisplayService::addBootNotice(notice);
    WiFi.mode(WIFI_AP_STA);
    WiFi.begin(wifiSsid.c_str(), wifiPass.c_str());
    Serial.print("Wi-Fi STA conectando: "); Serial.println(wifiSsid);
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 12000) { delay(250); Serial.print("."); }
    Serial.println();
    staOk = WiFi.status() == WL_CONNECTED;
    if (staOk) {
      DisplayService::addBootNotice("WIFI CFG OK");
      Serial.print("Wi-Fi conectado. IP: "); Serial.println(WiFi.localIP());
      uint32_t tdhcp = millis();
      while (millis() - tdhcp < 3000 && WiFi.gatewayIP() == IPAddress(0,0,0,0)) { delay(100); }
    } else {
      DisplayService::addBootNotice("CFG FALHOU");
      Serial.print("Falha Wi-Fi cfg em "); Serial.println(wifiSsid);
    }
  } else {
    DisplayService::addBootNotice("SEM CFG CLIENTE");
  }

  if (!staOk) { staOk = connectGeoServerWiFi(); }

  if (!staOk) {
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP(FISS_AP_SSID);
    DisplayService::addBootNotice("AP FISS ABERTO");
    Serial.print("AP SSID: "); Serial.println(FISS_AP_SSID);
    Serial.print("AP IP: "); Serial.println(WiFi.softAPIP());
  }

  if (!MDNS.begin("fissurometro")) {
    Serial.println("Falha ao iniciar mDNS");
  } else {
    MDNS.addService("http", "tcp", 80);
    Serial.println("mDNS: http://fissurometro.local");
  }

  Wire.begin(I2C_SDA, I2C_SCL, I2C_FREQ);
  timeService.begin();
  sensorService.begin(&cfg);
  display.begin(&sensorService, &cfg);
  mqttService.begin(&configMgr, &sensorService, &cfg, &timeService);

  if (!dashboard.begin(&configMgr, &sensorService, &cfg, &display, &mqttService, &timeService)) {
    Serial.println("Falha ao iniciar DashboardService!");
  } else {
    Serial.println("DashboardService ativo na porta 80");
  }

  Serial.println();
  Serial.println("Comandos seriais:");
  Serial.println("  m = ler encoder/vibracao/status");
  Serial.println("  Z = definir ponto 0 (offset = leitura atual)");
  Serial.println("  R = resetar offset para 0");
  Serial.println("  i = status e info");
  Serial.println("  t = hora do dispositivo (NTP)");
  Serial.println("  q = status MQTT");
  Serial.println("  A/B/P/S/1/2/3/W = configurar MQTT via serial");
  Serial.println("  E = ativar MQTT e salvar");
  Serial.println("  G = conectar na rede geoserver");
  Serial.println("  r = reiniciar");
  Serial.println();
}

void loop() {
  checkWifiLink();
  dashboard.loop();
  timeService.loop();
  mqttService.loop();
  sensorService.update();
  DisplayService::setMqttStatus(mqttService.mqttConnected(), mqttService.published());
  display.update();

  if (Serial.available()) {
    char cmd = Serial.read();
    switch (cmd) {
      case 'm': printReading(); break;
      case 'Z':
        if (sensorService.setZero()) { cfg.offsetMm = sensorService.offsetMm(); configMgr.save(cfg); Serial.println("OK: ponto 0 salvo"); }
        else { Serial.println("ERRO: leitura invalida para zero"); }
        break;
      case 'R':
        if (sensorService.resetZero()) { cfg.offsetMm = 0.0f; configMgr.save(cfg); Serial.println("OK: offset resetado"); }
        break;
      case 't':
        Serial.print("Hora dispositivo (Brasilia): "); Serial.println(timeService.synced() ? timeService.isoLocal() : "NTP nao sincronizado");
        Serial.print("Hora UTC: "); Serial.println(timeService.synced() ? timeService.isoUtc() : "--");
        break;
      case 'q':
        Serial.print("MQTT: "); Serial.println(mqttService.configJson());
        break;
      case 'G': {
        Serial.println("Forcando Wi-Fi geoserver...");
        wifiFallbackAp = false;
        const bool ok = connectGeoServerWiFi();
        if (ok) { wifiWasConnected = true; lastWifiLostMs = 0; }
        Serial.println(ok ? "geoserver OK" : "geoserver FALHOU");
        break;
      }
      case 'E': {
        MqttConfig cfgMqtt = cfgSerialAtual();
        cfgMqtt.ativo = 1;
        cfgSerial = cfgMqtt;
        const bool ok = mqttService.saveConfig(cfgMqtt);
        Serial.println(ok ? "MQTT ativado e salvo" : "MQTT falhou ao salvar");
        break;
      }
      case 'A': setCfgField(cfgSerialAtual().accessClientId, sizeof(cfgSerial.accessClientId), 'A'); break;
      case 'B': setCfgField(cfgSerialAtual().accessClientSecret, sizeof(cfgSerial.accessClientSecret), 'B'); break;
      case 'P': setCfgField(cfgSerialAtual().password, sizeof(cfgSerial.password), 'P'); break;
      case 'S': setCfgField(cfgSerialAtual().clienteSlug, sizeof(cfgSerial.clienteSlug), 'S'); break;
      case '1': setCfgField(cfgSerialAtual().aberturaUuid, sizeof(cfgSerial.aberturaUuid), '1'); break;
      case '2': setCfgField(cfgSerialAtual().vibracaoUuid, sizeof(cfgSerial.vibracaoUuid), '2'); break;
      case '3': setCfgField(cfgSerialAtual().ativoUuid, sizeof(cfgSerial.ativoUuid), '3'); break;
      case 'W': {
        const bool ok = mqttService.saveConfig(cfgSerialAtual());
        cfgSerialCarregada = false;
        Serial.println(ok ? "CFG MQTT SALVA" : "CFG MQTT FALHOU");
        break;
      }
      case 'i': {
        FissureReading r = sensorService.reading();
        Serial.print("Encoder: "); Serial.println(r.encoderOk ? "ok" : "sem loop/fora de faixa");
        Serial.print("Offset mm: "); Serial.println(r.offsetMm, 3);
        Serial.print("Intervalo (ms): "); Serial.println(cfg.readIntervalMs);
        Serial.print("Delta ativo (mm): "); Serial.println(cfg.activeDeltaMm, 3);
        Serial.print("Janela estavel (ms): "); Serial.println(cfg.activeStableMs);
        Serial.print("OLED: "); if (display.available()) { Serial.print("ok em 0x"); if (display.address() < 16) Serial.print('0'); Serial.println(display.address(), HEX); } else { Serial.println("ausente"); }
        break;
      }
      case 'r': Serial.println("Reiniciando..."); delay(100); ESP.restart(); break;
      default: break;
    }
  }

  unsigned long now = millis();
  if (now - lastHeartbeat > 2000) {
    lastHeartbeat = now;
    Serial.print(".");
    if (now - lastHealth > 10000) {
      lastHealth = now;
      Serial.println();
      Serial.print("[saude] heap="); Serial.print(ESP.getFreeHeap());
      Serial.print(" minHeap="); Serial.print(ESP.getMinFreeHeap());
      Serial.print(" mqttConectado="); Serial.print(mqttService.mqttConnected() ? 1 : 0);
      Serial.print(" mqttPublicacoes="); Serial.print(mqttService.published());
      FissureReading r = sensorService.reading();
      Serial.print(" mm="); if (isnan(r.relativeMm)) Serial.print("--"); else Serial.print(r.relativeMm, 2);
      Serial.print(" vibT="); Serial.print(r.vibrationTotal);
      Serial.print(" ativo="); Serial.println(r.active ? 1 : 0);
    }
  }
}
