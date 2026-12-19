#ifndef FISS_DISPLAY_SERVICE_H
#define FISS_DISPLAY_SERVICE_H

#include <Arduino.h>
#include <Adafruit_SSD1306.h>
#include "HardwareConfig.h"
#include "FissureSensorService.h"

class DisplayService {
public:
  bool begin(FissureSensorService* sensors, const FissConfig* cfg);
  void update();
  static void addBootNotice(const char* text);
  static void setRuntimeNotice(const char* text);
  static void setMqttStatus(bool connected, uint32_t published);
  bool available() const { return _display != nullptr; }
  uint8_t address() const { return _address; }

private:
  Adafruit_SSD1306* _display = nullptr;
  FissureSensorService* _sensors = nullptr;
  const FissConfig* _cfg = nullptr;
  uint8_t _address = 0;
  uint32_t _lastUpdateMs = 0;
  static bool i2cAlive(uint8_t addr);
  void render();
};

#endif
