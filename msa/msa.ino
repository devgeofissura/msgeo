#include <WiFi.h>
#include <esp_system.h>
#include <ESPmDNS.h>
#include <Preferences.h>

#include "HardwareConfig.h"
#include "ConfigManager.h"
#include "DashboardService.h"
#include "SensorService.h"
#include "EnvironmentAdvisor.h"
#include "DisplayService.h"
#include "TimeService.h"
#include "MqttService.h"

ConfigManager configMgr;
SensorService sensorService;
EnvironmentAdvisor envAdvisor;
DisplayService display;
TimeService timeService;
MqttService mqttService;
DashboardService dashboard;

MsaConfig cfg;

unsigned long lastHeartbeat = 0;
unsigned long lastHealth = 0;

unsigned long lastWifiLostMs = 0;
bool wifiWasConnected = false;
bool wifiFallbackAp = false;
// Alvo STA atual: permite reproduzir o "begin" no loop quando o boot falha.
String staTargetSsid = "";
String staTargetPass = "";

// Configuracao MQTT enviada pelo script local via serial (segredos nunca
// impressos e nunca versionados).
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

// Tenta a rede fixa "geoserver" antes de cair no AP de configuracao.
// A senha vem de msa/local_secrets.h (arquivo local, nao versionado).
static bool connectGeoServerWiFi() {
  DisplayService::addBootNotice("TENTANDO GEOSERVER");
  const size_t passLen = strlen(MSA_GEO_WIFI_PASS);
  // Nunca imprime a senha: apenas o tamanho, para diagnosticar o arquivo local.
  Serial.print("geoserver: tamanho da senha local = ");
  Serial.println(passLen);
  if (passLen == 0) {
    Serial.println("geoserver: senha local nao configurada (local_secrets.h)");
    DisplayService::addBootNotice("GEOSERVER SEM SENHA");
    return false;
  }

  // Conexao direta ao SSID: funciona mesmo com SSID oculto (o scan nao o ve).
  WiFi.mode(WIFI_AP_STA);
  staTargetSsid = MSA_GEO_WIFI_SSID;
  staTargetPass = MSA_GEO_WIFI_PASS;
  bool ok = false;
  for (uint8_t tentativa = 1; tentativa <= 2 && !ok; tentativa++) {
    // Cancela a tentativa anterior: o IDF recusa troca de config enquanto conecta.
    WiFi.disconnect(true, false, 1000);
    delay(tentativa == 1 ? 100 : 600);
    Serial.print("Conectando em "); Serial.print(MSA_GEO_WIFI_SSID);
    Serial.print(" (tentativa "); Serial.print(tentativa); Serial.println(")");
    WiFi.begin(MSA_GEO_WIFI_SSID, MSA_GEO_WIFI_PASS);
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

  // Guarda a rede que funcionou no NVS: o proximo boot conecta direto e o
  // painel (/api/wifi) passa a mostrar a rede real em vez de uma antiga.
  Preferences wifiPrefs;
  wifiPrefs.begin("msa-wifi", false);
  wifiPrefs.putString("mode", "sta");
  wifiPrefs.putString("ssid", MSA_GEO_WIFI_SSID);
  wifiPrefs.putString("pass", MSA_GEO_WIFI_PASS);
  wifiPrefs.end();

  // Aguardar o DHCP completar (gateway e DNS podem chegar depois do IP).
  uint32_t t1 = millis();
  while (millis() - t1 < 3000 && WiFi.gatewayIP() == IPAddress(0,0,0,0)) {
    delay(100);
  }
  return true;
}

static void printReading() {
  EnvironmentReading r = sensorService.reading();
  Serial.print("Temp: ");
  if (isnan(r.temperatureC)) Serial.println("--"); else Serial.println(r.temperatureC, 2);
  Serial.print("Umidade: ");
  if (isnan(r.humidityPct)) Serial.println("--"); else Serial.println(r.humidityPct, 2);
  Serial.print("Pressao: ");
  if (isnan(r.pressureHpa)) Serial.println("--"); else Serial.println(r.pressureHpa, 2);
  Serial.print("Temp BMP280: ");
  if (isnan(r.bmpTemperatureC)) Serial.println("--"); else Serial.println(r.bmpTemperatureC, 2);
  Serial.print("Idade da leitura (ms): "); Serial.println(r.ageMs);

  EnvAlerts a = envAdvisor.alerts();
  Serial.print("Avisos:");
  bool none = true;
  if (a.fire) { Serial.print(" INCENDIO"); none = false; }
  if (a.rainLikely) { Serial.print(" CHUVA"); none = false; }
  if (a.hot) { Serial.print(" CALOR"); none = false; }
  if (a.cold) { Serial.print(" FRIO"); none = false; }
  if (a.dry) { Serial.print(" AR-SECO"); none = false; }
  if (none) Serial.print(" nenhum");
  Serial.print(" (dP30m="); Serial.print(a.trend30mHpa, 2);
  Serial.print(" dP3h="); Serial.print(a.trend3hHpa, 2);
  Serial.print(" dT1min="); Serial.print(a.tempRiseC, 2);
  Serial.println(")");
}

// Cancela a tentativa pendente e reinicia o begin (o IDF recusa um segundo
// begin enquanto "sta is connecting").
static void retryStaConnection() {
  if (staTargetSsid.length() == 0) return;
  WiFi.disconnect(false, false, 500);
  delay(100);
  WiFi.begin(staTargetSsid.c_str(), staTargetPass.c_str());
  Serial.print("Wi-Fi: nova tentativa em "); Serial.println(staTargetSsid);
}

// Mantem o AP aberto no ar e reconecta o STA sem bloquear o painel.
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
    // STA nunca conectou (ex.: router subindo): tenta a cada 20 s.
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

  // O AP ja esta no ar; apenas renova a tentativa de STA.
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
  Serial.println("=== MSA - Modulo de Sensores Ambientais ===");
  Serial.println("I2C: SDA=21 SCL=22  AHT20=0x38  BMP280=0x76/0x77  OLED=0x3C/0x3D");
  Serial.println();

  if (configMgr.begin()) {
    cfg = configMgr.load();
    Serial.println("Configuracao carregada do NVS");
  } else {
    Serial.println("Falha ao iniciar NVS, usando defaults");
  }

  WiFi.setSleep(false);
  WiFi.setTxPower(WIFI_POWER_11dBm);

  // AP de configuracao sempre no ar (aberto), mesmo com STA conectado:
  // em campo o celular entra em "msgeo" e abre http://192.168.4.1.
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(MSA_AP_SSID);
  Serial.print("AP config: "); Serial.print(MSA_AP_SSID);
  Serial.print(" http://"); Serial.println(WiFi.softAPIP());

  Preferences wifiPrefs;
  wifiPrefs.begin("msa-wifi", true);
  String wifiMode = wifiPrefs.getString("mode", "ap");
  String wifiSsid = wifiPrefs.getString("ssid", "");
  String wifiPass = wifiPrefs.getString("pass", "");
  wifiPrefs.end();

  if (wifiMode == "sta" && wifiSsid.length() > 0) {
    staTargetSsid = wifiSsid;
    staTargetPass = wifiPass;
  } else {
    staTargetSsid = MSA_GEO_WIFI_SSID;
    staTargetPass = MSA_GEO_WIFI_PASS;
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
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 12000) {
      delay(250);
      Serial.print(".");
    }
    Serial.println();
    staOk = WiFi.status() == WL_CONNECTED;
    if (staOk) {
      DisplayService::addBootNotice("WIFI CFG OK");
      Serial.print("Wi-Fi conectado. IP: "); Serial.println(WiFi.localIP());

      // Aguardar o DHCP completar (gateway e DNS podem chegar depois do IP).
      uint32_t t0 = millis();
      while (millis() - t0 < 3000 && WiFi.gatewayIP() == IPAddress(0,0,0,0)) {
        delay(100);
      }
    } else {
      DisplayService::addBootNotice("CFG FALHOU");
      Serial.print("Falha Wi-Fi cfg em "); Serial.println(wifiSsid);
    }
  } else {
    DisplayService::addBootNotice("SEM CFG CLIENTE");
  }

  // Sem configuracao cliente (ou falha nela), tenta a rede geoserver antes do AP.
  if (!staOk) {
    staOk = connectGeoServerWiFi();
  }

  if (!staOk) {
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP(MSA_AP_SSID);  // AP aberto: nenhuma senha
    DisplayService::addBootNotice("AP MSGEO ABERTO");
    Serial.print("AP SSID: "); Serial.println(MSA_AP_SSID);
    Serial.println("AP aberto (sem senha)");
    Serial.print("AP IP: "); Serial.println(WiFi.softAPIP());
  }

  if (!MDNS.begin("msa")) {
    Serial.println("Falha ao iniciar mDNS");
  } else {
    MDNS.addService("http", "tcp", 80);
    Serial.println("mDNS: http://msa.local");
  }

  timeService.begin();

  if (!sensorService.begin(&cfg)) {
    Serial.println("Nenhum sensor I2C encontrado");
  } else {
    Serial.println("Sensores I2C inicializados");
  }

  envAdvisor.begin(&sensorService, &cfg);

  if (!display.begin(&sensorService, &envAdvisor, &cfg)) {
    Serial.println("Display OLED nao inicializado");
  }

  mqttService.begin(&configMgr, &sensorService, &cfg, &timeService);

  if (!dashboard.begin(&configMgr, &sensorService, &envAdvisor, &cfg,
                       &display, &mqttService, &timeService)) {
    Serial.println("Falha ao iniciar DashboardService!");
  } else {
    Serial.println("DashboardService ativo na porta 80");
  }

  Serial.println();
  Serial.println("Comandos seriais:");
  Serial.println("  m = ler ambiente (temp/umid/pressao/avisos)");
  Serial.println("  i = status e dispositivos I2C");
  Serial.println("  t = hora do dispositivo (NTP, Brasilia UTC-3)");
  Serial.println("  q = status MQTT (conexao, publicacoes, acks)");
  Serial.println("  A/B/P/S/1/2/3/W = configurar MQTT via serial");
  Serial.println("  G = conectar na rede geoserver");
  Serial.println("  E = ativar MQTT e salvar");
  Serial.println("  r = reiniciar");
  Serial.println();
}

void loop() {
  checkWifiLink();
  dashboard.loop();
  timeService.loop();
  mqttService.loop();
  sensorService.update();
  envAdvisor.update();
  DisplayService::setMqttStatus(mqttService.mqttConnected(),
                                mqttService.published());
  display.update();

  if (Serial.available()) {
    char cmd = Serial.read();
    switch (cmd) {
      case 'm':
        printReading();
        break;
      case 't':
        Serial.print("Hora dispositivo (Brasilia): ");
        Serial.println(timeService.synced() ? timeService.isoLocal() : "NTP nao sincronizado");
        Serial.print("Hora UTC: ");
        Serial.println(timeService.synced() ? timeService.isoUtc() : "--");
        break;
      case 'q':
        Serial.print("MQTT: ");
        Serial.println(mqttService.configJson());
        break;
      case 'G': {
        // Forca a rede fixa "geoserver" sem reiniciar o ESP32.
        Serial.println("Forcando Wi-Fi geoserver...");
        wifiFallbackAp = false;
        const bool ok = connectGeoServerWiFi();
        if (ok) {
          wifiWasConnected = true;
          lastWifiLostMs = 0;
        }
        Serial.println(ok ? "geoserver OK" : "geoserver FALHOU");
        break;
      }
      case 'E': {
        // Ativa a publicacao MQTT e persiste na NVS.
        MqttConfig cfgMqtt = cfgSerialAtual();
        cfgMqtt.ativo = 1;
        cfgSerial = cfgMqtt;
        const bool ok = mqttService.saveConfig(cfgMqtt);
        Serial.println(ok ? "MQTT ativado e salvo" : "MQTT falhou ao salvar");
        break;
      }
      case 'A':
        setCfgField(cfgSerialAtual().accessClientId,
                    sizeof(cfgSerial.accessClientId), 'A');
        break;
      case 'B':
        setCfgField(cfgSerialAtual().accessClientSecret,
                    sizeof(cfgSerial.accessClientSecret), 'B');
        break;
      case 'P':
        setCfgField(cfgSerialAtual().password,
                    sizeof(cfgSerial.password), 'P');
        break;
      case 'S':
        setCfgField(cfgSerialAtual().clienteSlug,
                    sizeof(cfgSerial.clienteSlug), 'S');
        break;
      case '1':
        setCfgField(cfgSerialAtual().pressaoUuid,
                    sizeof(cfgSerial.pressaoUuid), '1');
        break;
      case '2':
        setCfgField(cfgSerialAtual().temperaturaUuid,
                    sizeof(cfgSerial.temperaturaUuid), '2');
        break;
      case '3':
        setCfgField(cfgSerialAtual().umidadeUuid,
                    sizeof(cfgSerial.umidadeUuid), '3');
        break;
      case 'W': {
        // Persiste a configuracao MQTT montada pelos comandos A/B/P/S/1/2/3.
        const bool ok = mqttService.saveConfig(cfgSerialAtual());
        cfgSerialCarregada = false;
        Serial.println(ok ? "CFG MQTT SALVA" : "CFG MQTT FALHOU");
        break;
      }
      case 'i': {
        EnvironmentReading r = sensorService.reading();
        Serial.print("AHT20: "); Serial.println(r.ahtOk ? "ok" : "ausente");
        Serial.print("BMP280: "); Serial.println(r.bmpOk ? "ok" : "ausente");
        Serial.print("Intervalo (ms): "); Serial.println(cfg.readIntervalMs);
        uint8_t found[16];
        uint8_t count = sensorService.scan(found, sizeof(found));
        Serial.print("I2C encontrados:");
        for (uint8_t i = 0; i < count; i++) {
          Serial.print(" 0x");
          if (found[i] < 16) Serial.print('0');
          Serial.print(found[i], HEX);
        }
        Serial.println();
        Serial.print("OLED: ");
        if (display.available()) {
          Serial.print("ok em 0x");
          if (display.address() < 16) Serial.print('0');
          Serial.println(display.address(), HEX);
        } else {
          Serial.println("ausente");
        }
        break;
      }
      case 'r':
        Serial.println("Reiniciando...");
        delay(100);
        ESP.restart();
        break;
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
      Serial.print(" clientesWiFi=");
      Serial.print((WiFi.getMode() & WIFI_AP) ? WiFi.softAPgetStationNum() : 0);
      Serial.print(" mqttConectado=");
      Serial.print(mqttService.mqttConnected() ? 1 : 0);
      Serial.print(" mqttPublicacoes=");
      Serial.println(mqttService.published());
    }
  }
}

