#ifndef FISS_CONFIG_MANAGER_H
#define FISS_CONFIG_MANAGER_H

#include "HardwareConfig.h"
#include <Preferences.h>

class ConfigManager {
public:
  ConfigManager();

  bool begin();
  FissConfig load();
  bool save(const FissConfig& config);
  void resetToDefaults();

private:
  Preferences _prefs;
  static const char* NVS_NAMESPACE;
  static const char* NVS_KEY;
};

#endif
