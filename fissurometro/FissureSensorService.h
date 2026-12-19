#ifndef FISSURE_SENSOR_SERVICE_H
#define FISSURE_SENSOR_SERVICE_H

#include <Arduino.h>
#include "HardwareConfig.h"

enum LoopStatus : uint8_t {
  LOOP_OK = 0,
  LOOP_OPEN,
  LOOP_SATURATED
};

struct FissureReading {
  bool     encoderOk      = false;
  float    rawMm          = NAN;
  float    relativeMm     = NAN;
  float    offsetMm       = 0.0f;
  float    currentMa      = NAN;
  float    voltageV       = NAN;
  LoopStatus loopStatus   = LOOP_OPEN;

  uint32_t vibrationTotal = 0;
  uint32_t vibrationDelta = 0;

  bool     active         = false;
  float    deltaMm        = 0.0f;
  uint32_t ageMs          = 0;
};

class FissureSensorService {
public:
  bool begin(const FissConfig* cfg);
  void update();

  bool setZero();
  bool resetZero();
  float offsetMm() const { return _cfg ? _cfg->offsetMm : 0.0f; }

  FissureReading reading();
  uint32_t consumeVibrationDelta();
  void setConfig(const FissConfig* cfg) { _cfg = cfg; }

private:
  const FissConfig* _cfg = nullptr;
  FissureReading _reading;
  uint32_t _lastSampleMs = 0;

  bool _adcCalibrated = false;
  uint32_t _adcMvFiltered = 0;

  static void IRAM_ATTR vibrationIsr();
  static volatile uint32_t _vibrationCount;
  static volatile uint32_t _lastVibrationUs;

  float _stableRefMm = NAN;
  uint32_t _stableSinceMs = 0;
  uint32_t _lastSeenVibCount = 0;
  uint32_t _lastConsumedVibCount = 0;

  void readEncoder();
  void evaluateActive(uint32_t nowMs);
  static float round2(float v);
};

#endif
