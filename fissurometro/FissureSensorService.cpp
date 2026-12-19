#include "FissureSensorService.h"
#include <esp_adc_cal.h>
#include <math.h>

volatile uint32_t FissureSensorService::_vibrationCount = 0;
volatile uint32_t FissureSensorService::_lastVibrationUs = 0;

void IRAM_ATTR FissureSensorService::vibrationIsr() {
  const uint32_t now = micros();
  const uint32_t dt = now - _lastVibrationUs;
  if (dt < VIBRATION_DEBOUNCE_US) return;
  _lastVibrationUs = now;
  _vibrationCount++;
}

static esp_adc_cal_characteristics_t adcChars;
static bool adcCharsInit = false;

bool FissureSensorService::begin(const FissConfig* cfg) {
  _cfg = cfg;

  analogReadResolution(12);
  analogSetPinAttenuation(ENCODER_ADC_PIN, ADC_11db);

  esp_adc_cal_value_t valType = esp_adc_cal_characterize(
      ADC_UNIT_1, ADC_ATTEN_DB_12, ADC_WIDTH_BIT_12, 1100, &adcChars);
  adcCharsInit = (valType != ESP_ADC_CAL_VAL_DEFAULT_VREF);
  (void)valType;
  Serial.print("ADC calibrado: ");
  Serial.println(adcCharsInit ? "sim (eFuse/TwoPoint)" : "nao (Vref padrao)");

  pinMode(VIBRATION_PIN, INPUT);
  attachInterrupt(digitalPinToInterrupt(VIBRATION_PIN), vibrationIsr, CHANGE);

  uint32_t sumMv = 0;
  for (uint16_t i = 0; i < ENCODER_SAMPLES; i++) {
    sumMv += analogReadMilliVolts(ENCODER_ADC_PIN);
    delay(2);
  }
  _adcMvFiltered = (ENCODER_SAMPLES > 0) ? (sumMv / ENCODER_SAMPLES) : 0;
  _adcCalibrated = true;

  readEncoder();
  _stableRefMm = _reading.rawMm;
  _stableSinceMs = millis();
  _reading.offsetMm = _cfg ? _cfg->offsetMm : 0.0f;
  _reading.relativeMm = isnan(_reading.rawMm) ? NAN : (_reading.rawMm - _reading.offsetMm);
  _reading.active = false;
  _reading.deltaMm = 0.0f;
  _lastSeenVibCount = _vibrationCount;
  _lastConsumedVibCount = _vibrationCount;

  Serial.println("FissureSensorService inicializado");
  return true;
}

void FissureSensorService::update() {
  const uint32_t now = millis();
  const uint32_t interval = (_cfg && _cfg->readIntervalMs >= SENSOR_INTERVAL_MIN_MS)
      ? _cfg->readIntervalMs : SENSOR_INTERVAL_DEFAULT_MS;
  if (_lastSampleMs != 0 && (now - _lastSampleMs) < interval) return;
  _lastSampleMs = now;

  readEncoder();
  evaluateActive(now);
}

void FissureSensorService::readEncoder() {
  uint32_t sumMv = 0;
  for (uint16_t i = 0; i < ENCODER_SAMPLES; i++) {
    sumMv += analogReadMilliVolts(ENCODER_ADC_PIN);
  }
  const uint32_t sampleMv = (ENCODER_SAMPLES > 0) ? (sumMv / ENCODER_SAMPLES) : 0;

  if (!_adcCalibrated) {
    _adcMvFiltered = sampleMv;
    _adcCalibrated = true;
  } else {
    _adcMvFiltered = _adcMvFiltered + ((int32_t)sampleMv - (int32_t)_adcMvFiltered) / (int32_t)(1 << ENCODER_EMA_SHIFT);
  }

  const float voltageV = _adcMvFiltered / 1000.0f;
  const float currentMa = (ENCODER_SHUNT_OHMS > 0.0f) ? (voltageV / ENCODER_SHUNT_OHMS) * 1000.0f : NAN;

  LoopStatus status = LOOP_OK;
  float rawMm = NAN;
  if (isnan(currentMa) || currentMa < 3.5f) {
    status = LOOP_OPEN;
  } else if (currentMa > 20.5f) {
    status = LOOP_SATURATED;
    rawMm = ENCODER_RANGE_MM;
  } else {
    float clamped = currentMa;
    if (clamped < ENCODER_CURRENT_MIN_MA) clamped = ENCODER_CURRENT_MIN_MA;
    if (clamped > ENCODER_CURRENT_MAX_MA) clamped = ENCODER_CURRENT_MAX_MA;
    rawMm = (clamped - ENCODER_CURRENT_MIN_MA) /
            (ENCODER_CURRENT_MAX_MA - ENCODER_CURRENT_MIN_MA) * ENCODER_RANGE_MM;
  }

  const float offset = _cfg ? _cfg->offsetMm : 0.0f;
  _reading.encoderOk = (status == LOOP_OK);
  _reading.rawMm = rawMm;
  _reading.offsetMm = offset;
  _reading.relativeMm = isnan(rawMm) ? NAN : round2(rawMm - offset);
  _reading.currentMa = round2(currentMa);
  _reading.voltageV = round2(voltageV);
  _reading.loopStatus = status;
  _reading.ageMs = 0;
}

void FissureSensorService::evaluateActive(uint32_t nowMs) {
  const float deltaLimit = (_cfg && _cfg->activeDeltaMm >= 0.0f) ? _cfg->activeDeltaMm : ACTIVE_DELTA_MM_DEFAULT;
  const uint32_t stableMs = (_cfg && _cfg->activeStableMs >= 1000) ? _cfg->activeStableMs : ACTIVE_STABLE_MS_DEFAULT;

  const float rel = _reading.relativeMm;
  if (isnan(rel)) {
    _reading.active = false;
    _reading.deltaMm = 0.0f;
    _stableRefMm = NAN;
    return;
  }

  if (isnan(_stableRefMm)) {
    _stableRefMm = rel;
    _stableSinceMs = nowMs;
  }

  const float delta = rel - _stableRefMm;
  _reading.deltaMm = round2(delta);

  const uint32_t currentCount = _vibrationCount;
  const bool vibHappened = (currentCount != _lastSeenVibCount);
  _lastSeenVibCount = currentCount;

  const bool moved = fabsf(delta) >= deltaLimit;
  if (moved || vibHappened) {
    _reading.active = true;
    _stableSinceMs = nowMs;
    if (moved) {
      // ancora nova referencia para detectar deslocamento incremental continuo
      _stableRefMm = rel;
      _reading.deltaMm = 0.0f;
    }
    return;
  }

  if (_reading.active && (nowMs - _stableSinceMs >= stableMs)) {
    _reading.active = false;
    _stableRefMm = rel;
    _reading.deltaMm = 0.0f;
  } else if (!_reading.active) {
    _stableRefMm = rel;
    _reading.deltaMm = 0.0f;
  }
}

bool FissureSensorService::setZero() {
  readEncoder();
  if (isnan(_reading.rawMm)) return false;
  if (_cfg == nullptr) return false;
  const_cast<FissConfig*>(_cfg)->offsetMm = _reading.rawMm;
  _reading.offsetMm = _reading.rawMm;
  _reading.relativeMm = 0.0f;
  _stableRefMm = 0.0f;
  _reading.deltaMm = 0.0f;
  _reading.active = false;
  _stableSinceMs = millis();
  Serial.print("Zero definido. offset_mm=");
  Serial.println(_reading.offsetMm, 3);
  return true;
}

bool FissureSensorService::resetZero() {
  if (_cfg == nullptr) return false;
  const_cast<FissConfig*>(_cfg)->offsetMm = 0.0f;
  _reading.offsetMm = 0.0f;
  _reading.relativeMm = isnan(_reading.rawMm) ? NAN : round2(_reading.rawMm);
  _stableRefMm = _reading.relativeMm;
  _reading.deltaMm = 0.0f;
  _reading.active = false;
  _stableSinceMs = millis();
  Serial.println("Offset zerado (reset)");
  return true;
}

FissureReading FissureSensorService::reading() {
  FissureReading out = _reading;
  out.ageMs = millis() - _lastSampleMs;
  out.vibrationTotal = _vibrationCount;
  out.vibrationDelta = _vibrationCount - _lastConsumedVibCount;
  return out;
}

uint32_t FissureSensorService::consumeVibrationDelta() {
  const uint32_t current = _vibrationCount;
  const uint32_t delta = current - _lastConsumedVibCount;
  _lastConsumedVibCount = current;
  _reading.vibrationDelta = delta;
  _reading.vibrationTotal = current;
  return delta;
}

float FissureSensorService::round2(float v) {
  if (isnan(v) || isinf(v)) return v;
  return roundf(v * 100.0f) / 100.0f;
}
