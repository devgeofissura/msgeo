#include "EnvironmentAdvisor.h"

void EnvironmentAdvisor::begin(SensorService* sensors, const MsaConfig* cfg) {
  _sensors = sensors;
  _cfg = cfg;
  _alerts = EnvAlerts();

  _pressureCount = 0;
  _pressureHead = 0;
  _lastTrendMs = 0;
  _tempCount = 0;
  _tempHead = 0;
  _lastTempMs = 0;
}

void EnvironmentAdvisor::update() {
  if (!_sensors) return;

  uint32_t now = millis();
  EnvironmentReading r = _sensors->reading();

  if (!isnan(r.pressureHpa) &&
      (_pressureCount == 0 || now - _lastTrendMs >= ENV_TREND_SAMPLE_MS)) {
    samplePressure(r.pressureHpa, now);
  }
  if (!isnan(r.temperatureC) &&
      (_tempCount == 0 || now - _lastTempMs >= 5000)) {
    sampleTemperature(r.temperatureC, now);
  }

  evaluate(r);
}

void EnvironmentAdvisor::samplePressure(float hpa, uint32_t now) {
  _lastTrendMs = now;
  _pressureHist[_pressureHead] = hpa;
  _pressureHead = (_pressureHead + 1) % ENV_TREND_MINUTES;
  if (_pressureCount < ENV_TREND_MINUTES) _pressureCount++;
}

void EnvironmentAdvisor::sampleTemperature(float tempC, uint32_t now) {
  _lastTempMs = now;
  _tempHist[_tempHead] = tempC;
  _tempHead = (_tempHead + 1) % TEMP_SAMPLES;
  if (_tempCount < TEMP_SAMPLES) _tempCount++;
}

void EnvironmentAdvisor::evaluate(const EnvironmentReading& r) {
  float trend3h = 0.0f;
  float trend30m = 0.0f;
  bool ready3h = false;
  bool ready30m = false;

  if (_pressureCount >= 2) {
    uint8_t newestIdx = (_pressureHead + ENV_TREND_MINUTES - 1) % ENV_TREND_MINUTES;
    float newest = _pressureHist[newestIdx];
    uint8_t oldestIdx = (_pressureHead + ENV_TREND_MINUTES - _pressureCount) % ENV_TREND_MINUTES;
    trend3h = newest - _pressureHist[oldestIdx];
    ready3h = _pressureCount >= 30;

    if (_pressureCount >= 31) {
      uint8_t idx30 = (_pressureHead + ENV_TREND_MINUTES - 31) % ENV_TREND_MINUTES;
      trend30m = newest - _pressureHist[idx30];
      ready30m = true;
    }
  }

  _alerts.trend3hHpa = trend3h;
  _alerts.trend30mHpa = trend30m;
  _alerts.trendReady = ready3h || ready30m;

  float tempRise = 0.0f;
  if (_tempCount >= 2) {
    uint8_t newestIdx = (_tempHead + TEMP_SAMPLES - 1) % TEMP_SAMPLES;
    float newest = _tempHist[newestIdx];
    float lowest = newest;
    for (uint8_t i = 0; i < _tempCount; i++) {
      if (_tempHist[i] < lowest) lowest = _tempHist[i];
    }
    tempRise = newest - lowest;
  }
  _alerts.tempRiseC = tempRise;

  float tempC = r.temperatureC;
  bool fireRaw = (!isnan(tempC) && tempC >= ENV_FIRE_C) || tempRise >= ENV_FIRE_RISE_C;
  if (fireRaw) {
    _alerts.fire = true;
  } else if (_alerts.fire && !isnan(tempC) &&
             tempC < ENV_FIRE_C - 5.0f && tempRise < 1.0f) {
    _alerts.fire = false;
  }

  float hum = r.humidityPct;
  bool humOk = !isnan(hum);
  float rainHum = _cfg ? _cfg->rainHumidityPct : ENV_RAIN_HUM_PCT;
  bool rainRaw =
      (ready3h && humOk && trend3h <= -ENV_RAIN_DROP_3H_HPA && hum >= rainHum) ||
      (ready30m && humOk && trend30m <= -ENV_RAIN_DROP_30M_HPA &&
       hum >= rainHum + 5.0f);

  if (rainRaw) {
    _alerts.rainLikely = true;
  } else if ((_alerts.trend3hHpa > -0.4f || !ready3h) &&
             (trend30m > -0.2f || !ready30m)) {
    _alerts.rainLikely = false;
  }

  float hotC = _cfg ? _cfg->hotC : ENV_HOT_C;
  float coldC = _cfg ? _cfg->coldC : ENV_COLD_C;
  float dryHum = _cfg ? _cfg->dryHumidityPct : ENV_DRY_HUM_PCT;

  if (!isnan(tempC)) {
    if (tempC > hotC) {
      _alerts.hot = true;
    } else if (tempC < hotC - ENV_HYST_C) {
      _alerts.hot = false;
    }
    if (tempC < coldC) {
      _alerts.cold = true;
    } else if (tempC > coldC + ENV_HYST_C) {
      _alerts.cold = false;
    }
  }

  if (humOk) {
    if (hum < dryHum) {
      _alerts.dry = true;
    } else if (hum > dryHum + ENV_HYST_HUM_PCT) {
      _alerts.dry = false;
    }
  }
}

FishingAdvice EnvironmentAdvisor::fishingAdvice() const {
  FishingAdvice advice;
  advice.trend = "estavel";
  advice.activity = "bom";
  advice.recommendation = "Pescaria normal.";

  float pressaoAtual = 1013.0f;
  if (_pressureCount > 0) {
    uint8_t newestIdx = (_pressureHead + ENV_TREND_MINUTES - 1) % ENV_TREND_MINUTES;
    pressaoAtual = _pressureHist[newestIdx];
  }

  // Sem historico suficiente: recomenda com base na pressao absoluta atual.
  if (!_alerts.trendReady) {
    advice.trend = "sem dados";
    if (pressaoAtual < 1000.0f) {
      advice.activity = "ruim";
      advice.recommendation = "Pressao baixa (tempestade). Peixes menos ativos.";
    } else if (pressaoAtual >= 1012.0f && pressaoAtual <= 1018.0f) {
      advice.activity = "bom";
      advice.recommendation = "Pressao ideal (1012-1018 hPa). Boa pescaria.";
    } else if (pressaoAtual > 1018.0f && pressaoAtual <= 1030.0f) {
      advice.activity = "regular";
      advice.recommendation = "Pressao alta. Peixes podem estar menos ativos.";
    } else {
      advice.activity = "ruim";
      advice.recommendation = "Pressao muito alta ou baixa. Mau momento.";
    }
    return advice;
  }

  float trend3h = _alerts.trend3hHpa;
  float trend30m = _alerts.trend30mHpa;
  float trend = _alerts.trend30mHpa != 0.0f ? _alerts.trend30mHpa : trend3h;

  if (trend < -0.2f) advice.trend = "caindo";
  else if (trend > 0.2f) advice.trend = "subindo";
  else advice.trend = "estavel";

  // Regras baseadas em tendencia + pressao absoluta (estudo de barometria aplicada a pesca):
  // - Pressao caindo (frente se aproximando): peixes alimentam-se intensamente antes da tempestade.
  // - Pressao estavel e faixa ideal (1012-1018 hPa): pescaria normal/boa.
  // - Pressao subindo (pos-frente): peixes lentos, precisam de iscas pequenas e apresentacao devagar.
  // - Pressao muito baixa (< 1000 hPa): tempestade, peixes no fundo, mau momento.
  // - Pressao muito alta (> 1030 hPa): ceu azul, peixes letargicos e em aguas profundas.

  if (pressaoAtual < 1000.0f && advice.trend == "caindo") {
    // Pressao baixa caindo rapidamente: tempestade se aproximando, peixes podem parar de alimentar.
    advice.activity = "ruim";
    advice.recommendation = "Pressao baixa caindo (tempestade). Peixes no fundo; espere estabilizar.";
  } else if (pressaoAtual < 1000.0f) {
    advice.activity = "ruim";
    advice.recommendation = "Pressao baixa (tempestade). Peixes no fundo; mau momento.";
  } else if (trend < -1.0f) {
    // Queda rapida: frenesi alimentar pre-frontal.
    advice.activity = "otimo";
    advice.recommendation = "Pressao caindo rapido (frente proxima). Frenesi alimentar: iscas rapidas, areas rasas.";
  } else if (advice.trend == "caindo") {
    advice.activity = "otimo";
    advice.recommendation = "Pressao caindo (chuva/frente). Cenario ideal: peixes ativos em aguas rasas.";
  } else if (advice.trend == "estavel" && pressaoAtual >= 1012.0f && pressaoAtual <= 1018.0f) {
    advice.activity = "bom";
    advice.recommendation = "Pressao estavel, tempo firme. Peixes ativos. Teste iscas e profundidades.";
  } else if (advice.trend == "estavel") {
    advice.activity = "regular";
    advice.recommendation = "Pressao estavel fora da faixa ideal. Condicoes razoaveis.";
  } else if (trend > 1.0f) {
    advice.activity = "ruim";
    advice.recommendation = "Pressao subindo rapido (pos-frente forte). Peixes letargicos; aguas fundas.";
  } else if (advice.trend == "subindo") {
    advice.activity = "dificil";
    advice.recommendation = "Pressao subindo (pos-frente). Peixes lentos. Iscas pequenas, naturais, devagar, aguas fundas.";
  } else if (pressaoAtual > 1030.0f) {
    advice.activity = "ruim";
    advice.recommendation = "Pressao muito alta (ceu azul). Peixes letargicos e em aguas profundas.";
  } else {
    advice.activity = "bom";
    advice.recommendation = "Condicoes razoaveis. Acompanhe a tendencia.";
  }

  return advice;
}
