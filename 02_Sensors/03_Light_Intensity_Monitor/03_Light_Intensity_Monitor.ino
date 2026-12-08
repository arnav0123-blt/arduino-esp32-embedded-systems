/*
  03_Light_Intensity_Monitor
  Board: Arduino Uno R3

  Reads an LDR in a voltage divider and reports a relative light level
  (0 to 100 percent). An LED works as an automatic night light: it fades up
  when the room gets dark and fades down when it gets bright. Hysteresis
  stops flicker near the switching level.

  The percentage is relative to a calibration range, not a lux value.

  Wiring (see README):
    5V -> LDR -> A0 -> 10 kohm -> GND         (brighter = higher reading)
    D9 -> 220 ohm -> LED anode, cathode to GND  (PWM pin)

  Serial commands (115200 baud, no line ending needed):
    c   run an 8 second calibration. Cover the sensor, then expose it to
        bright light while it runs.
    p   print current calibration
*/

#include "Filters.h"

const uint8_t PIN_LDR = A0;
const uint8_t PIN_LED = 9;

// Defaults used until you calibrate. They depend on your LDR and resistor.
int adcDark = 80;
int adcBright = 900;

const float NIGHT_ON_PCT = 25.0f;   // below this the light switches on
const float NIGHT_OFF_PCT = 35.0f;  // above this it switches off
const uint8_t MAX_DUTY = 200;       // limits LED brightness (and current)
const uint8_t FADE_STEP = 4;        // PWM counts per fade update
const uint16_t FADE_INTERVAL_MS = 15;
const uint16_t SAMPLE_INTERVAL_MS = 50;
const uint16_t REPORT_INTERVAL_MS = 1000;
const uint16_t CALIBRATION_MS = 8000;

ExponentialFilter lightFilter(0.1f);

bool nightMode = false;
uint8_t duty = 0;
uint8_t targetDuty = 0;

bool calibrating = false;
uint32_t calibrationStartMs = 0;
int calMin = 1023;
int calMax = 0;

uint32_t lastSampleMs = 0;
uint32_t lastFadeMs = 0;
uint32_t lastReportMs = 0;
float lightPct = 0.0f;

float toPercent(float adc) {
  float span = (float)(adcBright - adcDark);
  if (span < 50.0f) return 0.0f;  // calibration unusable
  return constrain((adc - adcDark) * 100.0f / span, 0.0f, 100.0f);
}

void startCalibration(uint32_t now) {
  calibrating = true;
  calibrationStartMs = now;
  calMin = 1023;
  calMax = 0;
  Serial.println(F("Calibrating for 8 s: cover the sensor, then shine a bright light on it."));
}

void updateCalibration(uint32_t now, int raw) {
  if (raw < calMin) calMin = raw;
  if (raw > calMax) calMax = raw;
  if ((uint32_t)(now - calibrationStartMs) < CALIBRATION_MS) return;

  calibrating = false;
  if (calMax - calMin < 100) {
    Serial.println(F("Calibration rejected: range too small. Old values kept."));
    return;
  }
  adcDark = calMin;
  adcBright = calMax;
  lightFilter.reset();
  Serial.print(F("Calibrated: dark="));
  Serial.print(adcDark);
  Serial.print(F(" bright="));
  Serial.println(adcBright);
}

void printCalibration() {
  Serial.print(F("dark="));
  Serial.print(adcDark);
  Serial.print(F(" bright="));
  Serial.println(adcBright);
}

void updateNightMode() {
  // Schmitt-trigger style decision with two thresholds.
  if (!nightMode && lightPct < NIGHT_ON_PCT) nightMode = true;
  else if (nightMode && lightPct > NIGHT_OFF_PCT) nightMode = false;

  if (nightMode) {
    // Darker room, brighter LED. Squaring approximates a gamma curve.
    float darkness = (100.0f - lightPct) / 100.0f;
    targetDuty = (uint8_t)(darkness * darkness * MAX_DUTY);
  } else {
    targetDuty = 0;
  }
}

// Moves duty toward the target in small steps for a smooth fade.
void updateFade(uint32_t now) {
  if ((uint32_t)(now - lastFadeMs) < FADE_INTERVAL_MS) return;
  lastFadeMs = now;
  if (duty < targetDuty) duty = (uint8_t)min((int)targetDuty, duty + FADE_STEP);
  else if (duty > targetDuty) duty = (uint8_t)max((int)targetDuty, (int)duty - FADE_STEP);
  analogWrite(PIN_LED, duty);
}

void handleSerial(uint32_t now) {
  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c == 'c' || c == 'C') startCalibration(now);
    else if (c == 'p' || c == 'P') printCalibration();
  }
}

void setup() {
  pinMode(PIN_LED, OUTPUT);
  Serial.begin(115200);
  Serial.println(F("03_Light_Intensity_Monitor"));
  Serial.println(F("Send 'c' to calibrate, 'p' to print calibration."));
}

void loop() {
  uint32_t now = millis();
  handleSerial(now);

  if ((uint32_t)(now - lastSampleMs) >= SAMPLE_INTERVAL_MS) {
    lastSampleMs = now;
    int raw = analogRead(PIN_LDR);
    if (calibrating) updateCalibration(now, raw);
    lightPct = toPercent(lightFilter.update((float)raw));
    updateNightMode();
  }
  updateFade(now);

  if ((uint32_t)(now - lastReportMs) >= REPORT_INTERVAL_MS) {
    lastReportMs = now;
    Serial.print(F("light="));
    Serial.print(lightPct, 0);
    Serial.print(F(" %  mode="));
    Serial.print(nightMode ? F("night") : F("day"));
    Serial.print(F("  led_duty="));
    Serial.println(duty);
  }
}
