#ifndef DISPLAY_SERVICE_H
#define DISPLAY_SERVICE_H

#include <Arduino.h>
#include <Adafruit_SSD1306.h>
#include "HardwareConfig.h"
#include "SensorService.h"
#include "EnvironmentAdvisor.h"

class DisplayService {
public:
  bool begin(SensorService* sensors, EnvironmentAdvisor* advisor, const MsaConfig* cfg);
  void update();

  // Avisos da sequencia de Wi-Fi no boot, exibidos na linha de avisos do OLED.
  static void addBootNotice(const char* text);
  // Aviso imediato (por exemplo, perda de Wi-Fi), com a mesma linha de avisos.
  static void setRuntimeNotice(const char* text);
  // Estado do MQTT exibido no cabecalho e na linha dos sensores.
  static void setMqttStatus(bool connected, uint32_t published);

  bool available() const { return _display != nullptr; }
  uint8_t address() const { return _address; }

private:
  Adafruit_SSD1306* _display = nullptr;
  SensorService* _sensors = nullptr;
  EnvironmentAdvisor* _advisor = nullptr;
  const MsaConfig* _cfg = nullptr;
  uint8_t _address = 0;
  uint32_t _lastUpdateMs = 0;

  static bool i2cAlive(uint8_t addr);
  void render();
};

#endif
