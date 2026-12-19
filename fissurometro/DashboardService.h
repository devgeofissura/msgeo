#ifndef FISS_DASHBOARD_SERVICE_H
#define FISS_DASHBOARD_SERVICE_H

#include <Arduino.h>
#include <WebServer.h>
#include <ArduinoJson.h>
#include "ConfigManager.h"
#include "FissureSensorService.h"
#include "TimeService.h"
#include "DisplayService.h"
#include "MqttService.h"

class DashboardService {
public:
  DashboardService();
  bool begin(ConfigManager* configMgr, FissureSensorService* sensors,
             FissConfig* config, DisplayService* display,
             MqttService* mqtt, TimeService* time);
  void loop();

private:
  WebServer* _server = nullptr;
  ConfigManager* _configMgr = nullptr;
  FissureSensorService* _sensors = nullptr;
  FissConfig* _config = nullptr;
  DisplayService* _display = nullptr;
  MqttService* _mqtt = nullptr;
  TimeService* _time = nullptr;

  void setupRoutes();
  void handleCorsPreflight();
  void sendWithCors(int code, const char* contentType, const String& body);

  void handleRoot();
  void handleStyleCss();
  void handleAppJs();
  void handleManifest();
  void handleFaviconSvg();
  void handleFavicon();
  void handleIcon192();
  void handleIcon512();
  void handleSwJs();

  void handleSensors();
  void handleConfigGet();
  void handleConfigPost();
  void handleCalibrationPost();
  void handleMqttGet();
  void handleMqttPost();
  void handleSystemInfo();
  void handleWifiGet();
  void handleWifiPost();
  void handleWifiScan();
  void handleSystemRestart();
  void handleNotFound();
};

#endif
