#ifndef FISS_MQTT_SERVICE_H
#define FISS_MQTT_SERVICE_H

#include <Arduino.h>
#define NODEBUG_WEBSOCKETS
#include <WebSocketsClient.h>
#include "ConfigManager.h"
#include "FissureSensorService.h"
#include "TimeService.h"

struct MqttConfig {
  uint16_t version              = 1;
  uint8_t  ativo                = 1;
  char     host[128]            = "mqtt.geofissura.com.br";
  uint16_t port                 = 443;
  char     path[64]             = "/device/mqtt";
  char     accessClientId[128]  = "";
  char     accessClientSecret[160] = "";
  char     username[64]         = "gf-device";
  char     password[128]        = "";
  char     clienteSlug[64]      = "geometrica-construtora";
  char     aberturaUuid[48]     = "1efacc32-35c5-43ab-a2a1-4f9c9bb36d6a";
  char     vibracaoUuid[48]     = "24a274a9-a522-4c58-a2d3-707dc31f298a";
  char     ativoUuid[48]        = "631e6354-f4ff-4a66-af40-47f4af2d506b";
  char     aberturaUnidade[16]  = "mm";
  char     vibracaoUnidade[16]  = "pulsos";
  char     ativoUnidade[16]     = "estado";
  uint32_t aberturaIntervalMs   = 5000;
  uint32_t vibracaoIntervalMs   = 5000;
  uint32_t ativoIntervalMs      = 5000;
  float    aberturaDelta        = 0.01f; // 0.01 mm de resolucao
  float    vibracaoDelta        = 1.0f;  // publica quando houver pulso
  float    ativoDelta           = 1.0f;  // publica quando mudar 0/1
};

class MqttService {
public:
  MqttService();

  bool begin(ConfigManager* configMgr, FissureSensorService* sensors,
             const FissConfig* config, TimeService* timeService);
  void loop();

  bool saveConfig(const MqttConfig& cfg);
  MqttConfig config() const { return _cfg; }

  String statusJson() const;
  String configJson() const;

  bool mqttConnected() const { return _mqttConnected; }
  uint32_t published() const { return _published; }

private:
  ConfigManager* _configMgr = nullptr;
  FissureSensorService* _sensors = nullptr;
  const FissConfig* _config = nullptr;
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
  uint32_t _lastAberturaPublishMs = 0;
  uint32_t _lastVibracaoPublishMs = 0;
  uint32_t _lastAtivoPublishMs = 0;
  float    _lastAberturaVal = 0.0f;
  float    _lastVibracaoVal = 0.0f;
  float    _lastAtivoVal = 0.0f;
  bool     _lastAberturaSet = false;
  bool     _lastVibracaoSet = false;
  bool     _lastAtivoSet = false;
  uint32_t _lastPingMs = 0;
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
                    const char* unidade, float valor,
                    const FissureReading& r);
  void handleMqttPacket(uint8_t* payload, size_t length);
};

#endif
