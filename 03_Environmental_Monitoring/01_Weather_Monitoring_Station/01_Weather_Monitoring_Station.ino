/*
  01_Weather_Monitoring_Station
  Board: ESP32 DevKit V1 (ESP32-WROOM-32), Arduino-ESP32 core 3.x

  Reads a BME280 (temperature, humidity, pressure), an LDR (light) and a rain
  plate (wetness). Every 5 s it prints a report. Every 15 min it stores the
  pressure and fits a straight line through the last 3 hours to estimate the
  pressure tendency, which is turned into a short plain-language observation.

  The output is an OBSERVATION based on simple rules. It is not a forecast.
  Sensor values are uncalibrated unless you calibrate them (see README).

  Libraries (Library Manager): Adafruit BME280 Library (installs Adafruit
  BusIO and Adafruit Unified Sensor).

  Wiring (see README), all sensors on 3.3 V:
    BME280  SDA -> GPIO21, SCL -> GPIO22, VCC -> 3V3, GND -> GND
    LDR     3V3 -> LDR -> GPIO34 -> 10 kohm -> GND       (ADC1, input only)
    Rain    module VCC -> 3V3, GND -> GND, AO -> GPIO35  (ADC1, input only)

  Build options (put before the includes or set in the IDE):
    USE_SIMULATED_DATA 1   fake BME280 values, for testing without the sensor
    FAST_TEST_MODE         trend sample every 10 s instead of 15 min
*/

#include <Wire.h>
#include "EnvSensor.h"
#include "Filters.h"

#ifndef USE_SIMULATED_DATA
#define USE_SIMULATED_DATA 0
#endif
// #define FAST_TEST_MODE

const int PIN_SDA = 21;
const int PIN_SCL = 22;
const int PIN_LDR = 34;   // ADC1 channel 6, input only
const int PIN_RAIN = 35;  // ADC1 channel 7, input only

// Site settings.
const float ALTITUDE_M = 0.0f;     // set to your height above sea level for sea-level pressure
const float TEMP_OFFSET_C = 0.0f;  // add a correction found against a reference thermometer

// Light calibration in millivolts at the pin (placeholders, measure your own).
const float LIGHT_DARK_MV = 100.0f;
const float LIGHT_BRIGHT_MV = 2800.0f;
// Rain plate calibration in millivolts: reading falls as the plate gets wetter.
const float RAIN_DRY_MV = 3200.0f;
const float RAIN_WET_MV = 1000.0f;

const uint32_t MEASURE_INTERVAL_MS = 5000;
#ifdef FAST_TEST_MODE
const uint32_t TREND_INTERVAL_MS = 10UL * 1000UL;
#else
const uint32_t TREND_INTERVAL_MS = 15UL * 60UL * 1000UL;
#endif
const uint8_t TREND_CAPACITY = 13;   // 13 samples at 15 min = 3 hours
const uint8_t TREND_MIN_SAMPLES = 4; // 45 min needed before a trend is shown
const uint32_t SENSOR_RETRY_MS = 10000;

EnvSensor env;
MovingAverage<6> ldrMv;
MovingAverage<6> rainMv;

float trendPressure[TREND_CAPACITY];
uint8_t trendCount = 0;
uint8_t trendHead = 0;

uint32_t lastMeasureMs = 0;
uint32_t lastTrendMs = 0;
uint32_t lastRetryMs = 0;
EnvReading latest;

// Pressure at sea level from station pressure and altitude (barometric formula).
float seaLevelHpa(float stationHpa, float altitudeM) {
  return stationHpa / powf(1.0f - altitudeM / 44330.0f, 5.255f);
}

float readAveragedMv(int pin) {
  uint32_t sum = 0;
  for (uint8_t i = 0; i < 16; ++i) sum += analogReadMilliVolts(pin);  // factory-calibrated
  return sum / 16.0f;
}

float percentBetween(float value, float low, float high) {
  return constrain((value - low) * 100.0f / (high - low), 0.0f, 100.0f);
}

void storePressureForTrend(float hpa) {
  trendPressure[trendHead] = hpa;
  trendHead = (uint8_t)((trendHead + 1) % TREND_CAPACITY);
  if (trendCount < TREND_CAPACITY) ++trendCount;
}

// Least-squares slope through the stored samples, expressed as the change per
// 3 hours in hPa. A fitted line is less sensitive to one noisy point than the
// simple difference between the first and last sample.
bool pressureChangePer3h(float& change) {
  if (trendCount < TREND_MIN_SAMPLES) return false;
  float n = trendCount, sumX = 0, sumY = 0, sumXY = 0, sumXX = 0;
  for (uint8_t i = 0; i < trendCount; ++i) {
    uint8_t idx = (uint8_t)((trendHead + TREND_CAPACITY - trendCount + i) % TREND_CAPACITY);
    float x = i, y = trendPressure[idx];
    sumX += x;
    sumY += y;
    sumXY += x * y;
    sumXX += x * x;
  }
  float denom = n * sumXX - sumX * sumX;
  if (denom == 0.0f) return false;
  float slopePerSample = (n * sumXY - sumX * sumY) / denom;
  float samplesPer3h = 3.0f * 3600000.0f / TREND_INTERVAL_MS;
  change = slopePerSample * samplesPer3h;
  return true;
}

// Bands are modelled on the pressure tendency wording used in marine
// forecasts. Check them against an official source before relying on them.
const char* tendencyName(float c) {
  if (c >= 6.0f) return "rising very rapidly";
  if (c >= 3.6f) return "rising quickly";
  if (c >= 1.6f) return "rising";
  if (c >= 0.1f) return "rising slowly";
  if (c > -0.1f) return "steady";
  if (c > -1.6f) return "falling slowly";
  if (c > -3.6f) return "falling";
  if (c > -6.0f) return "falling quickly";
  return "falling very rapidly";
}

const char* rainClass(float wetPct) {
  if (wetPct < 10.0f) return "dry";
  if (wetPct < 40.0f) return "damp";
  return "wet / rain";
}

const char* lightClass(float lightPct) {
  if (lightPct < 10.0f) return "dark";
  if (lightPct < 40.0f) return "dim";
  if (lightPct < 80.0f) return "bright";
  return "very bright";
}

void printObservation(float humidity, float wetPct, bool haveTrend, float change) {
  Serial.print("  observation: ");
  if (wetPct >= 40.0f) {
    Serial.println("water is on the rain plate right now.");
  } else if (!haveTrend) {
    Serial.printf("collecting pressure history (%u of %u samples).\n", trendCount, TREND_MIN_SAMPLES);
  } else if (change <= -3.6f) {
    Serial.println("pressure is falling quickly, unsettled weather is possible.");
  } else if (change <= -1.6f && humidity >= 80.0f) {
    Serial.println("pressure falling with high humidity, rain is more likely.");
  } else if (change >= 1.6f) {
    Serial.println("pressure is rising, conditions may be improving.");
  } else {
    Serial.println("no strong change signal.");
  }
}

void measureAndReport() {
  if (!env.read(latest)) {
    Serial.println("BME280 read failed (check wiring)");
    return;
  }
  latest.tempC += TEMP_OFFSET_C;
  ldrMv.add(readAveragedMv(PIN_LDR));
  rainMv.add(readAveragedMv(PIN_RAIN));

  float lightPct = percentBetween(ldrMv.average(), LIGHT_DARK_MV, LIGHT_BRIGHT_MV);
  float wetPct = percentBetween(RAIN_DRY_MV - rainMv.average(), 0.0f, RAIN_DRY_MV - RAIN_WET_MV);
  float seaLevel = seaLevelHpa(latest.pressureHpa, ALTITUDE_M);

  float change = 0.0f;
  bool haveTrend = pressureChangePer3h(change);

  Serial.printf("T=%.1f C  RH=%.0f %%  P=%.1f hPa (sea level %.1f)%s\n", latest.tempC,
                latest.humidity, latest.pressureHpa, seaLevel,
                env.isSimulated() ? "  [SIMULATED]" : "");
  Serial.printf("  light=%.0f %% (%s, %.0f mV)  rain plate=%.0f %% (%s, %.0f mV)\n", lightPct,
                lightClass(lightPct), ldrMv.average(), wetPct, rainClass(wetPct), rainMv.average());
  if (haveTrend) {
    Serial.printf("  pressure tendency: %s (%+.1f hPa per 3 h)\n", tendencyName(change), change);
  }
  printObservation(latest.humidity, wetPct, haveTrend, change);
}

void setup() {
  Serial.begin(115200);
  Wire.begin(PIN_SDA, PIN_SCL);
  analogSetAttenuation(ADC_11db);  // full 0 to about 3.1 V input range
  Serial.println("01_Weather_Monitoring_Station");
  if (!env.begin(USE_SIMULATED_DATA)) {
    Serial.println("BME280 not found at 0x76 or 0x77. Will keep retrying.");
  }
  if (env.isSimulated()) Serial.println("WARNING: simulated BME280 data");
#ifdef FAST_TEST_MODE
  Serial.println("FAST_TEST_MODE: trend samples every 10 s, observations are not meaningful");
#endif
}

void loop() {
  uint32_t now = millis();

  if (!env.isPresent() && (uint32_t)(now - lastRetryMs) >= SENSOR_RETRY_MS) {
    lastRetryMs = now;
    if (env.begin(USE_SIMULATED_DATA)) Serial.println("BME280 found.");
  }

  if (env.isPresent() && (uint32_t)(now - lastMeasureMs) >= MEASURE_INTERVAL_MS) {
    lastMeasureMs = now;
    measureAndReport();
  }

  if (env.isPresent() && latest.valid && (uint32_t)(now - lastTrendMs) >= TREND_INTERVAL_MS) {
    lastTrendMs = now;
    storePressureForTrend(latest.pressureHpa);
  }
}
