/*
  02_Air_Quality_Monitor
  Board: ESP32 DevKit V1 (ESP32-WROOM-32), Arduino-ESP32 core 3.x

  Tracks CHANGES in air quality with an MQ-135 gas sensor module. It reports
  the sensor resistance Rs and the ratio Rs/R0, where R0 is the resistance
  measured in clean air on your own sensor. The ratio falls as the amount of
  detectable gas rises.

  This is a relative indicator. It does NOT give ppm or an official air
  quality index. See the README for why.

  Wiring (see README):
    MQ-135 VCC -> 5V (VIN pin of the DevKit, needed by the heater), GND -> GND
    MQ-135 AO  -> 10 kohm -> GPIO32 -> 15 kohm -> GND  (voltage divider, GPIO32 is ADC1)
    Button     GPIO27 -> button -> GND (hold 3 s in clean air to store R0)
    LED        GPIO26 -> 330 ohm -> LED -> GND

  The divider scales 5 V down to 3 V at the pin, because ESP32 pins tolerate
  3.3 V only. Divider ratio = 15 / (10 + 15) = 0.6.
*/

#include <Preferences.h>
#include "Debounce.h"
#include "Filters.h"

const int PIN_MQ = 32;
const int PIN_BUTTON = 27;
const int PIN_LED = 26;

// Electrical constants. Measure the 5 V rail and the module's load resistor
// and edit these so the numbers are as good as the hardware allows.
const float SUPPLY_V = 5.0f;
const float DIVIDER_RATIO = 15.0f / (10.0f + 15.0f);
const float RL_KOHM = 10.0f;  // load resistor on the module (many modules use 1k to 10k)

#ifdef QUICK_TEST
const uint32_t WARMUP_MS = 30UL * 1000UL;  // not enough for real use
#else
const uint32_t WARMUP_MS = 20UL * 60UL * 1000UL;  // heater preheat before readings are stable
#endif
const uint32_t CALIBRATION_MS = 30UL * 1000UL;
const uint32_t HOLD_TO_CALIBRATE_MS = 3000;
const uint32_t SAMPLE_INTERVAL_MS = 1000;

// Category limits for Rs/R0. They are arbitrary demonstration values.
const float RATIO_NEAR_BASELINE = 0.85f;
const float RATIO_ELEVATED = 0.60f;
const float RATIO_HIGH = 0.40f;

enum class Mode : uint8_t { Warmup, Uncalibrated, Monitoring, Calibrating };

Preferences prefs;
Debounced button(PIN_BUTTON, true, 30);
MovingAverage<10> rsAverage;
RunningStats calibrationStats;

Mode mode = Mode::Warmup;
float r0Kohm = NAN;
uint32_t bootMs = 0;
uint32_t calibrationStartMs = 0;
uint32_t holdStartMs = 0;
bool holdHandled = false;
uint32_t lastSampleMs = 0;
uint32_t lastLedMs = 0;
bool ledState = false;
float currentRatio = NAN;

// Returns the sensor resistance in kohm, or NAN if the voltage is out of range.
float readRsKohm() {
  uint32_t sum = 0;
  for (uint8_t i = 0; i < 16; ++i) sum += analogReadMilliVolts(PIN_MQ);
  float pinV = (sum / 16.0f) / 1000.0f;
  float aoV = pinV / DIVIDER_RATIO;  // undo the divider
  if (aoV < 0.05f || aoV > SUPPLY_V - 0.05f) return NAN;  // disconnected or saturated
  // Sensor and load resistor form a divider across the supply:
  //   Vout = Vcc * RL / (Rs + RL)   so   Rs = RL * (Vcc - Vout) / Vout
  return RL_KOHM * (SUPPLY_V - aoV) / aoV;
}

const char* categoryFor(float ratio) {
  if (ratio >= RATIO_NEAR_BASELINE) return "near baseline";
  if (ratio >= RATIO_ELEVATED) return "elevated";
  if (ratio >= RATIO_HIGH) return "high";
  return "very high";
}

void setMode(Mode m) {
  mode = m;
  switch (m) {
    case Mode::Warmup: Serial.println("Mode: warm-up (heater stabilising)"); break;
    case Mode::Uncalibrated: Serial.println("Mode: no baseline stored. Hold the button 3 s in clean air."); break;
    case Mode::Monitoring: Serial.println("Mode: monitoring"); break;
    case Mode::Calibrating: Serial.println("Mode: calibrating, keep the sensor in clean air for 30 s"); break;
  }
}

void startCalibration(uint32_t now) {
  calibrationStats.reset();
  calibrationStartMs = now;
  setMode(Mode::Calibrating);
}

void finishCalibration() {
  if (calibrationStats.count() < 20 || calibrationStats.stddev() > 0.1f * calibrationStats.mean()) {
    Serial.println("Calibration rejected: too few samples or readings not stable. Try again.");
    setMode(isnan(r0Kohm) ? Mode::Uncalibrated : Mode::Monitoring);
    return;
  }
  r0Kohm = calibrationStats.mean();
  prefs.putFloat("r0", r0Kohm);  // survives power off
  Serial.printf("Baseline R0 stored: %.2f kohm\n", r0Kohm);
  setMode(Mode::Monitoring);
}

void handleButton(uint32_t now) {
  button.update();
  if (button.pressed()) {
    holdStartMs = now;
    holdHandled = false;
  }
  if (!button.active()) {
    holdStartMs = 0;
    return;
  }
  bool canCalibrate = (mode == Mode::Uncalibrated || mode == Mode::Monitoring);
  if (canCalibrate && !holdHandled && holdStartMs != 0 && (uint32_t)(now - holdStartMs) >= HOLD_TO_CALIBRATE_MS) {
    holdHandled = true;
    startCalibration(now);
  }
}

// LED: slow blink while warming up, fast blink while calibrating,
// then steady on / slow / fast according to the air quality category.
uint16_t ledPeriodMs() {
  switch (mode) {
    case Mode::Warmup: return 1000;
    case Mode::Calibrating: return 200;
    case Mode::Uncalibrated: return 2000;
    default: break;
  }
  if (isnan(currentRatio) || currentRatio >= RATIO_NEAR_BASELINE) return 0;  // 0 = steady on
  return currentRatio >= RATIO_ELEVATED ? 600 : 150;
}

void updateLed(uint32_t now) {
  uint16_t period = ledPeriodMs();
  if (period == 0) {
    digitalWrite(PIN_LED, HIGH);
    return;
  }
  if ((uint32_t)(now - lastLedMs) >= period / 2) {
    lastLedMs = now;
    ledState = !ledState;
    digitalWrite(PIN_LED, ledState);
  }
}

void sampleOnce(uint32_t now) {
  float rs = readRsKohm();
  if (isnan(rs)) {
    Serial.println("Sensor voltage out of range: check wiring, divider and supply.");
    return;
  }

  if (mode == Mode::Warmup) {
    uint32_t elapsed = now - bootMs;
    Serial.printf("warm-up %lu s of %lu s  Rs=%.2f kohm\n", (unsigned long)(elapsed / 1000UL),
                  (unsigned long)(WARMUP_MS / 1000UL), rs);
    if (elapsed >= WARMUP_MS) setMode(isnan(r0Kohm) ? Mode::Uncalibrated : Mode::Monitoring);
    return;
  }
  if (mode == Mode::Calibrating) {
    calibrationStats.add(rs);
    if ((uint32_t)(now - calibrationStartMs) >= CALIBRATION_MS) finishCalibration();
    return;
  }

  rsAverage.add(rs);
  float rsAvg = rsAverage.average();
  if (isnan(r0Kohm)) {
    Serial.printf("Rs=%.2f kohm (no baseline stored, ratio unavailable)\n", rsAvg);
    return;
  }
  currentRatio = rsAvg / r0Kohm;
  Serial.printf("Rs=%.2f kohm  R0=%.2f kohm  Rs/R0=%.2f  relative level: %s\n", rsAvg, r0Kohm,
                currentRatio, categoryFor(currentRatio));
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED, OUTPUT);
  button.begin();
  analogSetAttenuation(ADC_11db);
  prefs.begin("airq", false);
  r0Kohm = prefs.getFloat("r0", NAN);
  bootMs = millis();
  Serial.println("02_Air_Quality_Monitor (relative readings only, not ppm)");
  if (!isnan(r0Kohm)) Serial.printf("Stored baseline R0 = %.2f kohm\n", r0Kohm);
  setMode(Mode::Warmup);
}

void loop() {
  uint32_t now = millis();
  handleButton(now);
  updateLed(now);
  if ((uint32_t)(now - lastSampleMs) >= SAMPLE_INTERVAL_MS) {
    lastSampleMs = now;
    sampleOnce(now);
  }
}
