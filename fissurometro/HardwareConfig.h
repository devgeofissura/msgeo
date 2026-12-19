#ifndef FISSUROMETRO_HARDWARE_CONFIG_H
#define FISSUROMETRO_HARDWARE_CONFIG_H

#include <Arduino.h>

// Segredo local: crie fissurometro/local_secrets.h (nao versionado) com:
//   #define FISS_GEO_WIFI_PASS "sua-senha-aqui"
#if __has_include("local_secrets.h")
#include "local_secrets.h"
#endif

#ifndef FISS_GEO_WIFI_SSID
#define FISS_GEO_WIFI_SSID "geoserver"
#endif

#ifndef FISS_GEO_WIFI_PASS
#define FISS_GEO_WIFI_PASS ""
#endif

static const char* FISS_DEVICE_NAME = "Fissurometro";
static const char* FISS_AP_SSID     = "fissurometro";
static const char* FISS_AP_PASS     = "";

static const int8_t   I2C_SDA = 21;
static const int8_t   I2C_SCL = 22;
static const uint32_t I2C_FREQ = 100000;

static const uint8_t OLED_I2C_ADDR_A = 0x3C;
static const uint8_t OLED_I2C_ADDR_B = 0x3D;

static const uint16_t OLED_WIDTH  = 128;
static const uint16_t OLED_HEIGHT = 64;

// Encoder linear RE38-20MA-1M (4-20 mA, 0-1000 mm) via shunt de 150 ohms.
static const int      ENCODER_ADC_PIN        = 34;      // GPIO34 / ADC1_CH6
static const float    ENCODER_SHUNT_OHMS     = 150.0f;
static const float    ENCODER_CURRENT_MIN_MA = 4.0f;
static const float    ENCODER_CURRENT_MAX_MA = 20.0f;
static const float    ENCODER_RANGE_MM       = 1000.0f;
static const uint16_t ENCODER_SAMPLES        = 64;
static const uint8_t  ENCODER_EMA_SHIFT      = 4;       // filtro EMA (1/16)
static const float    ENCODER_MM_EPSILON     = 0.01f;   // resolucao de publicacao

// Sensor de vibracao Var1.5 (digital)
static const int      VIBRATION_PIN              = 4;     // GPIO4 (D4)
static const uint32_t VIBRATION_DEBOUNCE_US      = 2000;  // 2 ms

static const uint16_t SENSOR_INTERVAL_DEFAULT_MS = 1000;
static const uint16_t SENSOR_INTERVAL_MIN_MS     = 200;
static const uint16_t SENSOR_INTERVAL_MAX_MS     = 60000;

static const float    ACTIVE_DELTA_MM_DEFAULT    = 0.02f; // variacao minima p/ ativo
static const uint32_t ACTIVE_STABLE_MS_DEFAULT   = 60000; // janela estavel p/ inativar

static const uint16_t FISS_CONFIG_VERSION = 1;

struct FissConfig {
  uint16_t version         = FISS_CONFIG_VERSION;
  uint16_t readIntervalMs  = SENSOR_INTERVAL_DEFAULT_MS;
  float    offsetMm        = 0.0f;      // ponto 0 (calibracao)
  float    activeDeltaMm   = ACTIVE_DELTA_MM_DEFAULT;
  uint32_t activeStableMs  = ACTIVE_STABLE_MS_DEFAULT;
};

#endif
