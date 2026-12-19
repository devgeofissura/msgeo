#ifndef FISS_TIME_SERVICE_H
#define FISS_TIME_SERVICE_H

#include <Arduino.h>
#include <ArduinoJson.h>
#include <time.h>

// Brasilia: UTC-3, sem horario de verao desde 2019.
static const long MSA_TZ_OFFSET_SEC = -3L * 3600L;
static const int  MSA_TZ_DST_SEC    = 0;

class TimeService {
public:
  TimeService();

  void begin();
  void loop();

  bool synced() const { return _synced; }
  uint32_t lastSyncMs() const { return _lastSyncMs; }

  // ISO-8601 local: 2026-11-30T10:45:12-03:00
  String isoLocal();
  // ISO-8601 UTC: 2026-11-30T13:45:12Z
  String isoUtc();
  // milissegundos Unix UTC (sem RTC externo, usa millis() como fracao)
  uint64_t epochUtcMs() const;

  String statusJson();

private:
  bool _started = false;
  bool _synced = false;
  uint32_t _lastSyncMs = 0;
  uint32_t _lastCheckMs = 0;
  uint32_t _failedChecks = 0;

  bool currentTm(struct tm* out, bool local);
  String formatIso(bool local);
};

#endif

