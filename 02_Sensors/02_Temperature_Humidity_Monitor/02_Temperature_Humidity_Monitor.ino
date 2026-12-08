/*
  02_Temperature_Humidity_Monitor
  Board: Arduino Uno R3 (an ESP32 also works, DHT22 runs from 3.3 V to 5 V)

  Reads a DHT22 every 2 s, validates each reading, smooths it with a moving
  average, tracks min / max / mean since power-on and computes the dew point.

  Libraries (Library Manager):
    "DHT sensor library" by Adafruit
    "Adafruit Unified Sensor" by Adafruit (dependency)

  Wiring (see README):
    DHT22 pin 1 (VCC) -> 5V, pin 2 (DATA) -> D2, pin 4 (GND) -> GND
    10 kohm pull-up from DATA to VCC (already on 3-pin breakout modules)
*/

#include <DHT.h>
#include "Filters.h"

const uint8_t PIN_DHT = 2;
const uint8_t DHT_TYPE = DHT22;

const uint16_t SAMPLE_INTERVAL_MS = 2000;  // DHT22 cannot be read faster than 0.5 Hz
const float MAX_TEMP_STEP_C = 8.0f;        // larger jumps between reads are rejected
const float MAX_RH_STEP = 25.0f;
const uint8_t FAULT_LIMIT = 5;

DHT dht(PIN_DHT, DHT_TYPE);

MovingAverage<10> avgTemp;
MovingAverage<10> avgHum;
RunningStats statsTemp;
RunningStats statsHum;

uint32_t lastSampleMs = 0;
uint8_t consecutiveFailures = 0;
uint32_t totalFailures = 0;
float lastTemp = NAN;
float lastHum = NAN;

// Magnus formula for dew point, valid for roughly -45 to 60 degrees C.
// Dew point is the temperature at which the air would be saturated.
float dewPointC(float tempC, float rh) {
  const float a = 17.62f;
  const float b = 243.12f;
  float gamma = logf(rh / 100.0f) + (a * tempC) / (b + tempC);
  return (b * gamma) / (a - gamma);
}

bool plausible(float t, float h) {
  if (isnan(t) || isnan(h)) return false;
  if (t < -40.0f || t > 80.0f || h < 0.0f || h > 100.0f) return false;  // DHT22 ranges
  if (!isnan(lastTemp) && fabsf(t - lastTemp) > MAX_TEMP_STEP_C) return false;
  if (!isnan(lastHum) && fabsf(h - lastHum) > MAX_RH_STEP) return false;
  return true;
}

void printStatus(float t, float h) {
  Serial.print(F("T="));
  Serial.print(t, 1);
  Serial.print(F(" C (avg "));
  Serial.print(avgTemp.average(), 1);
  Serial.print(F(")  RH="));
  Serial.print(h, 1);
  Serial.print(F(" % (avg "));
  Serial.print(avgHum.average(), 1);
  Serial.print(F(")  dew point="));
  Serial.print(dewPointC(t, h), 1);
  Serial.println(F(" C"));
}

void printSummary() {
  Serial.print(F("  since boot: n="));
  Serial.print(statsTemp.count());
  Serial.print(F("  T min/mean/max = "));
  Serial.print(statsTemp.minimum(), 1);
  Serial.print('/');
  Serial.print(statsTemp.mean(), 1);
  Serial.print('/');
  Serial.print(statsTemp.maximum(), 1);
  Serial.print(F("  RH min/max = "));
  Serial.print(statsHum.minimum(), 1);
  Serial.print('/');
  Serial.print(statsHum.maximum(), 1);
  Serial.print(F("  failed reads="));
  Serial.println(totalFailures);
}

void sampleSensor() {
  float h = dht.readHumidity();
  float t = dht.readTemperature();  // Celsius
  if (!plausible(t, h)) {
    ++totalFailures;
    if (consecutiveFailures < 255) ++consecutiveFailures;
    if (consecutiveFailures == FAULT_LIMIT) {
      Serial.println(F("FAULT: repeated bad readings. Check wiring and pull-up."));
    }
    return;
  }
  consecutiveFailures = 0;
  lastTemp = t;
  lastHum = h;
  avgTemp.add(t);
  avgHum.add(h);
  statsTemp.add(t);
  statsHum.add(h);
  printStatus(t, h);
  if (statsTemp.count() % 10 == 0) printSummary();
}

void setup() {
  Serial.begin(115200);
  Serial.println(F("02_Temperature_Humidity_Monitor (DHT22)"));
  dht.begin();
}

void loop() {
  uint32_t now = millis();
  if ((uint32_t)(now - lastSampleMs) >= SAMPLE_INTERVAL_MS) {
    lastSampleMs = now;
    sampleSensor();
  }
}
