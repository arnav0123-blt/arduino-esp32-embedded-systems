// EnvSensor.h
// Thin wrapper around the BME280 (temperature, humidity, pressure) for ESP32.
//
// Reasons for the wrapper:
//   * one place for address detection (0x76 or 0x77), forced mode and
//     plausibility checks, so every project validates readings the same way
//   * a clearly labelled simulation mode, so wireless and display code can be
//     tested without the sensor. Simulated data is never mistaken for real
//     data because isSimulated() is printed by every sketch that uses it.
//
// Requires: Adafruit BME280 Library (and its dependencies Adafruit Unified
// Sensor and Adafruit BusIO). Call Wire.begin(SDA, SCL) before begin().
//
// Copied into each sketch that uses it. Canonical copy: docs/shared/EnvSensor.h

#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <math.h>
#include <Adafruit_BME280.h>

struct EnvReading {
  float tempC = NAN;
  float humidity = NAN;      // percent relative humidity
  float pressureHpa = NAN;   // station pressure, hPa
  bool valid = false;
};

class EnvSensor {
 public:
  bool begin(bool simulate = false) {
    simulated_ = simulate;
    if (simulated_) return true;
    ok_ = bme_.begin(0x76) || bme_.begin(0x77);
    if (ok_) {
      // Forced mode: the sensor measures once per request and then sleeps.
      // That reduces self-heating compared with normal (continuous) mode.
      bme_.setSampling(Adafruit_BME280::MODE_FORCED,
                       Adafruit_BME280::SAMPLING_X1,   // temperature
                       Adafruit_BME280::SAMPLING_X1,   // pressure
                       Adafruit_BME280::SAMPLING_X1,   // humidity
                       Adafruit_BME280::FILTER_OFF);
    }
    return ok_;
  }

  bool read(EnvReading& out) {
    out.valid = false;
    if (simulated_) {
      float t = millis() / 1000.0f;
      out.tempC = 24.0f + 2.0f * sinf(t / 60.0f);
      out.humidity = 55.0f + 10.0f * sinf(t / 90.0f);
      out.pressureHpa = 1010.0f + 3.0f * sinf(t / 300.0f);
      out.valid = true;
      return true;
    }
    if (!ok_) {
      ++failures_;
      return false;
    }
    if (!bme_.takeForcedMeasurement()) {
      ++failures_;
      return false;
    }
    float t = bme_.readTemperature();
    float h = bme_.readHumidity();
    float p = bme_.readPressure() / 100.0f;  // Pa to hPa
    // Plausibility limits taken from the BME280 operating ranges.
    bool good = !isnan(t) && !isnan(h) && !isnan(p) && t >= -40.0f &&
                t <= 85.0f && h >= 0.0f && h <= 100.0f && p >= 300.0f &&
                p <= 1100.0f;
    if (!good) {
      ++failures_;
      return false;
    }
    out.tempC = t;
    out.humidity = h;
    out.pressureHpa = p;
    out.valid = true;
    return true;
  }

  bool isSimulated() const { return simulated_; }
  bool isPresent() const { return simulated_ || ok_; }
  uint32_t failureCount() const { return failures_; }

 private:
  Adafruit_BME280 bme_;
  bool ok_ = false;
  bool simulated_ = false;
  uint32_t failures_ = 0;
};
