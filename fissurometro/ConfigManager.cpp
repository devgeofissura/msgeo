#include "ConfigManager.h"

const char* ConfigManager::NVS_NAMESPACE = "fiss";
const char* ConfigManager::NVS_KEY       = "fiss_cfg";

ConfigManager::ConfigManager() {}

bool ConfigManager::begin() {
  return _prefs.begin(NVS_NAMESPACE, false) == true;
}

FissConfig ConfigManager::load() {
  FissConfig cfg;
  if (!_prefs.begin(NVS_NAMESPACE, true)) {
    return cfg;
  }

  size_t len = _prefs.getBytesLength(NVS_KEY);
  if (len == sizeof(FissConfig)) {
    _prefs.getBytes(NVS_KEY, &cfg, sizeof(FissConfig));
    if (cfg.version != FISS_CONFIG_VERSION) {
      cfg = FissConfig();
    }
  }
  _prefs.end();
  // sanidade
  if (cfg.readIntervalMs < SENSOR_INTERVAL_MIN_MS) cfg.readIntervalMs = SENSOR_INTERVAL_MIN_MS;
  if (cfg.readIntervalMs > SENSOR_INTERVAL_MAX_MS) cfg.readIntervalMs = SENSOR_INTERVAL_MAX_MS;
  if (isnan(cfg.offsetMm)) cfg.offsetMm = 0.0f;
  if (isnan(cfg.activeDeltaMm) || cfg.activeDeltaMm < 0.0f) cfg.activeDeltaMm = ACTIVE_DELTA_MM_DEFAULT;
  if (cfg.activeStableMs < 1000) cfg.activeStableMs = ACTIVE_STABLE_MS_DEFAULT;
  return cfg;
}

bool ConfigManager::save(const FissConfig& config) {
  if (!_prefs.begin(NVS_NAMESPACE, false)) {
    return false;
  }
  bool ok = _prefs.putBytes(NVS_KEY, &config, sizeof(FissConfig)) == sizeof(FissConfig);
  _prefs.end();
  return ok;
}

void ConfigManager::resetToDefaults() {
  if (!_prefs.begin(NVS_NAMESPACE, false)) {
    return;
  }
  _prefs.remove(NVS_KEY);
  _prefs.end();
}
