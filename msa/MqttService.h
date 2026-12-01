#ifndef MQTT_SERVICE_H
#define MQTT_SERVICE_H

#include <Arduino.h>
// Desliga mensagens de debug da biblioteca para economizar flash.
#define NODEBUG_WEBSOCKETS
#include <WebSocketsClient.h>
#include "ConfigManager.h"
#include "SensorService.h"
#include "TimeService.h"

struct MqttConfig {
  uint16_t version              = 2;
  uint8_t  ativo                = 0;
  char     host[128]            = "mqtt.geofissura.com.br";
  uint16_t port                 = 443;
  char     path[64]             = "/device/mqtt";
  char     accessClientId[128]  = "";
  char     accessClientSecret[160] = "";
  char     username[64]         = "gf-device";
  char     password[128]        = "";
  char     clienteSlug[64]      = "area-reversa";
  char     pressaoUuid[48]      = "8aed3df0-0443-4af3-ab37-5a0c9863d1c7";
  char     temperaturaUuid[48]  = "2e9370c0-3aca-4a76-9913-908ca3c88890";
  char     umidadeUuid[48]      = "082b346f-d45c-4859-8bb3-af909e886900";
  char     pressaoUnidade[16]   = "mm";
  char     temperaturaUnidade[16] = "C";
  char     umidadeUnidade[16]   = "%";
  uint32_t pressaoIntervalMs      = 60000;   // 1 min padrão
  uint32_t temperaturaIntervalMs  = 60000;   // 1 min padrão
  uint32_t umidadeIntervalMs      = 60000;   // 1 min padrão
  float    pressaoDelta           = 1.0f;    // hPa - mudança drástica
  float    temperaturaDelta       = 1.0f;    // °C - mudança drástica
  float    umidadeDelta           = 2.0f;    // % - mudança drástica
};

class MqttService {
public:
  MqttService();

  bool begin(ConfigManager* configMgr, SensorService* sensors,
             const MsaConfig* config, TimeService* timeService);
  void loop();

  bool saveConfig(const MqttConfig& cfg);
  MqttConfig config() const { return _cfg; }

  String statusJson() const;
  String configJson() const;

  bool mqttConnected() const { return _mqttConnected; }
  uint32_t published() const { return _published; }

private:
  ConfigManager* _configMgr = nullptr;
  SensorService* _sensors = nullptr;
  const MsaConfig* _config = nullptr;
  TimeService* _time = nullptr;

  WebSocketsClient _ws;
  MqttConfig _cfg;

  bool _started = false;
  bool _wsConnected = false;
  bool _mqttConnected = false;
  bool _pending = false;
  bool _pendingConnect = false;
  bool _useAccessHeaders = false;
  uint32_t _pendingConnectMs = 0;
  uint16_t _packetId = 1;
  uint32_t _seq = 0;
  uint32_t _lastPublishMs = 0;
  uint32_t _lastPressaoPublishMs = 0;
  uint32_t _lastTemperaturaPublishMs = 0;
  uint32_t _lastUmidadePublishMs = 0;
  float    _lastPressaoVal = 0.0f;
  float    _lastTemperaturaVal = 0.0f;
  float    _lastUmidadeVal = 0.0f;
  bool     _lastPressaoSet = false;
  bool     _lastTemperaturaSet = false;
  bool     _lastUmidadeSet = false;
  uint32_t _lastPingMs = 0;
  uint32_t _wsPingMs = 0;
  uint32_t _lastRxMs = 0;
  uint32_t _reconnectMs = 5000;
  uint32_t _published = 0;
  uint32_t _acked = 0;
  String _lastPublish;
  String _lastError;

  void loadConfig();
  void applyConfig();
  void bumpBackoff();
  void onWsEvent(WStype_t type, uint8_t* payload, size_t length);

  void sendConnect();
  void sendPing();
  bool publishAll();
  bool publishField(const char* campo, const char* uuid,
                    const char* unidade, float valor);
  void handleMqttPacket(uint8_t* payload, size_t length);
};

#endif
