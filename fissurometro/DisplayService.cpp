#include "DisplayService.h"
#include <WiFi.h>

static const uint32_t DISPLAY_REFRESH_MS = 1000;
static char    bootNotices[6][22];
static uint8_t bootNoticeCount = 0;
static uint32_t bootNoticeStart = 0;
static bool     mqttConnectedNow = false;
static uint32_t mqttPublishedNow = 0;

void DisplayService::addBootNotice(const char* text) {
  if (text == nullptr || bootNoticeCount >= 6) return;
  strncpy(bootNotices[bootNoticeCount], text, 21);
  bootNotices[bootNoticeCount][21] = '\0';
  ++bootNoticeCount;
}

void DisplayService::setRuntimeNotice(const char* text) {
  bootNoticeCount = 0;
  addBootNotice(text);
  bootNoticeStart = millis();
}

void DisplayService::setMqttStatus(bool connected, uint32_t published) {
  mqttConnectedNow = connected;
  mqttPublishedNow = published;
}

bool DisplayService::i2cAlive(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

bool DisplayService::begin(FissureSensorService* sensors, const FissConfig* cfg) {
  _sensors = sensors;
  _cfg = cfg;

  const uint8_t candidates[] = { OLED_I2C_ADDR_A, OLED_I2C_ADDR_B };
  for (uint8_t i = 0; i < sizeof(candidates); i++) {
    if (i2cAlive(candidates[i])) { _address = candidates[i]; break; }
  }
  if (_address == 0) {
    Serial.println("OLED nao encontrado no I2C (0x3C/0x3D)");
    return false;
  }

  _display = new Adafruit_SSD1306(OLED_WIDTH, OLED_HEIGHT, &Wire, -1);
  if (!_display->begin(SSD1306_SWITCHCAPVCC, _address, false, false)) {
    Serial.println("Falha ao iniciar OLED SSD1306");
    delete _display; _display = nullptr; return false;
  }
  _display->clearDisplay();
  _display->setTextColor(SSD1306_WHITE);
  _display->setTextSize(1);
  _display->setCursor(0, 0);
  _display->print(F("Fissurometro"));
  _display->display();
  Serial.print("OLED SSD1306 em 0x");
  if (_address < 16) Serial.print('0');
  Serial.println(_address, HEX);
  bootNoticeStart = millis();
  return true;
}

void DisplayService::update() {
  if (!_display) return;
  uint32_t now = millis();
  if (_lastUpdateMs != 0 && now - _lastUpdateMs < DISPLAY_REFRESH_MS) return;
  _lastUpdateMs = now;
  render();
}

void DisplayService::render() {
  FissureReading r = _sensors ? _sensors->reading() : FissureReading();
  char line[28];

  _display->clearDisplay();
  _display->setTextColor(SSD1306_WHITE);
  _display->setTextWrap(false);

  _display->setTextSize(1);
  _display->setCursor(0, 0);
  _display->print(F("FISS"));
  _display->setCursor(40, 0);
  _display->print((WiFi.getMode() & WIFI_STA) && WiFi.status() == WL_CONNECTED ? F("STA") : F("AP"));
  _display->setCursor(70, 0);
  _display->print(mqttConnectedNow ? F("M+") : F("M-"));
  _display->setCursor(92, 0);
  _display->print(r.active ? F("ATIVO") : F("ok"));
  _display->drawFastHLine(0, 10, OLED_WIDTH, SSD1306_WHITE);

  _display->setTextSize(2);
  _display->setCursor(0, 14);
  if (isnan(r.relativeMm)) {
    _display->print(F("--.--mm"));
  } else {
    snprintf(line, sizeof(line), "%6.2fmm", r.relativeMm);
    _display->print(line);
  }

  _display->setTextSize(1);
  _display->setCursor(0, 34);
  if (isnan(r.currentMa)) snprintf(line, sizeof(line), "I --.-mA V -.--");
  else snprintf(line, sizeof(line), "I %4.1fmA V%4.2f", r.currentMa, r.voltageV);
  _display->print(line);

  _display->setCursor(0, 45);
  snprintf(line, sizeof(line), "Vib T:%lu D:%lu", (unsigned long)r.vibrationTotal, (unsigned long)r.vibrationDelta);
  _display->print(line);

  _display->setCursor(0, 56);
  const uint32_t noticeElapsed = millis() - bootNoticeStart;
  const uint8_t noticeIndex = noticeElapsed / 3000;
  if (bootNoticeCount > 0 && noticeIndex < bootNoticeCount) {
    _display->print(bootNotices[noticeIndex]);
  } else {
    const char* st = (r.loopStatus == LOOP_OK) ? "LOOP OK" : (r.loopStatus == LOOP_OPEN ? "LOOP ABERTO" : "LOOP SAT");
    snprintf(line, sizeof(line), "%s P%lu", st, (unsigned long)mqttPublishedNow);
    _display->print(line);
  }

  _display->display();
}
