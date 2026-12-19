#include "TimeService.h"

TimeService::TimeService() {}

void TimeService::begin() {
  if (_started) return;
  _started = true;

  // NTP via Wi-Fi. Sem internet (modo AP) o modulo fica marcado como nao sincronizado.
  configTime(MSA_TZ_OFFSET_SEC, MSA_TZ_DST_SEC,
             "pool.ntp.org", "time.google.com", "time.cloudflare.com");
}

void TimeService::loop() {
  if (!_started || _synced) return;
  uint32_t now = millis();
  if (now - _lastCheckMs < 1000) return;
  _lastCheckMs = now;

  struct tm tm;
  if (currentTm(&tm, true) && tm.tm_year >= 120) {
    _synced = true;
    _lastSyncMs = now;
    Serial.print("NTP sincronizado: ");
    Serial.println(isoLocal());
  } else if (++_failedChecks == 20) {
    Serial.println("NTP sem resposta; hora do dispositivo indisponivel");
  }
}

bool TimeService::currentTm(struct tm* out, bool local) {
  if (!_started || !out) return false;
  time_t epoch = time(nullptr);
  if (epoch <= 0) return false;
  if (local) {
    return localtime_r(&epoch, out) != nullptr;
  }
  return gmtime_r(&epoch, out) != nullptr;
}

String TimeService::formatIso(bool local) {
  struct tm tm;
  if (!currentTm(&tm, local)) return "";
  char buf[40];
  size_t len = strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S", &tm);
  if (len == 0) return "";
  if (local) {
    snprintf(buf + len, sizeof(buf) - len, "-03:00");
  } else {
    snprintf(buf + len, sizeof(buf) - len, "Z");
  }
  return String(buf);
}

String TimeService::isoLocal() {
  return formatIso(true);
}

String TimeService::isoUtc() {
  return formatIso(false);
}

uint64_t TimeService::epochUtcMs() const {
  time_t epoch = time(nullptr);
  if (epoch <= 0) return 0;
  return static_cast<uint64_t>(epoch) * 1000ULL + (millis() % 1000ULL);
}

String TimeService::statusJson() {
  DynamicJsonDocument doc(256);
  doc["synced"] = _synced;
  doc["timezone"] = "America/Sao_Paulo";
  doc["offset"] = "-03:00";
  doc["local"] = isoLocal();
  doc["utc"] = isoUtc();
  char epoch[24];
  uint64_t ms = epochUtcMs();
  if (ms) {
    snprintf(epoch, sizeof(epoch), "%llu", static_cast<unsigned long long>(ms));
    doc["epochUtcMs"] = epoch;
  } else {
    doc["epochUtcMs"] = "";
  }
  String out;
  serializeJson(doc, out);
  return out;
}
