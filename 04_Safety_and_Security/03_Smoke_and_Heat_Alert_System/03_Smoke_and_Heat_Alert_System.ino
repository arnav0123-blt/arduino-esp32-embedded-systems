/*
  03_Smoke_and_Heat_Alert_System
  Board: Arduino Uno R3

  Educational prototype that combines an MQ-2 smoke/combustible gas sensor
  with a DS18B20 temperature sensor. It raises a warning when one indicator
  looks abnormal and an alarm when the evidence is stronger or lasts.

  NOT A CERTIFIED FIRE ALARM. It has not been tested to any fire detection
  standard, the MQ-2 is not a smoke detector in the regulatory sense, and the
  thresholds below are untested example values. Do not use it to protect life
  or property. Do not test it with real fire.

  Libraries (Library Manager): "OneWire" (Paul Stoffregen), "DallasTemperature"
  (Miles Burton).

  Wiring (see README):
    MQ-2   VCC -> 5V, GND -> GND, AO -> A0
    DS18B20  VDD -> 5V, GND -> GND, DQ -> D2 with 4.7 kohm pull-up to 5V
    D10 green LED (normal), D11 yellow LED (warning/fault), D12 red LED (alarm),
        each via 220 ohm to GND
    D8  active buzzer + (buzzer - to GND)
    D3  silence/reset button -> GND

  The MQ-2 heater runs at about 5 V and the sensor gets hot. Keep it away from
  anything flammable and do not touch it while powered.
*/

#include <OneWire.h>
#include <DallasTemperature.h>
#include "Debounce.h"

const uint8_t PIN_GAS = A0;
const uint8_t PIN_ONEWIRE = 2;
const uint8_t PIN_BUTTON = 3;
const uint8_t PIN_BUZZER = 8;
const uint8_t PIN_LED_OK = 10;
const uint8_t PIN_LED_WARN = 11;
const uint8_t PIN_LED_ALARM = 12;

#ifdef QUICK_TEST
const uint32_t WARMUP_MS = 20UL * 1000UL;   // too short for real use
#else
const uint32_t WARMUP_MS = 120UL * 1000UL;  // MQ-2 heater preheat, longer is better
#endif

// Example values only. Tune for your environment after observing the sensor.
const int GAS_WARN_MARGIN = 100;     // ADC counts above the clean-air baseline
const int GAS_ALARM_MARGIN = 250;
const float TEMP_WARN_C = 45.0f;
const float TEMP_ALARM_C = 57.0f;    // value used by common fixed-temperature heat detectors
const float RISE_WARN_C_PER_MIN = 8.3f;  // rate of rise over the last minute
const uint32_t CONFIRM_MS = 3000;    // alarm condition must persist this long
const uint32_t SILENCE_MS = 300000UL;

const uint32_t GAS_SAMPLE_MS = 500;
const uint32_t TEMP_PERIOD_MS = 5000;
const uint32_t TEMP_CONVERSION_MS = 800;  // 12-bit conversion takes up to 750 ms
const uint8_t HISTORY = 13;               // 13 samples at 5 s covers 60 s

enum class AlarmState : uint8_t { Warmup, Normal, Warning, Alarm, Silenced };

OneWire oneWire(PIN_ONEWIRE);
DallasTemperature tempSensor(&oneWire);
Debounced button(PIN_BUTTON, true, 30);

AlarmState state = AlarmState::Warmup;
uint32_t stateStartMs = 0;
uint32_t bootMs = 0;
uint32_t silenceUntilMs = 0;

int gasBaseline = 0;
bool baselineTaken = false;
uint32_t baselineSum = 0;
uint16_t baselineSamples = 0;
float gasAverage = 0.0f;

float tempHistory[HISTORY];
uint8_t tempCount = 0;
uint8_t tempHead = 0;
float tempC = NAN;
bool tempValid = false;
bool conversionPending = false;
uint32_t conversionStartMs = 0;
uint32_t lastTempRequestMs = 0;
uint32_t lastGasMs = 0;
uint32_t lastReportMs = 0;
uint32_t conditionSinceMs = 0;
bool conditionActive = false;

int readGas() {
  return analogRead(PIN_GAS);
}

// DS18B20 conversions take hundreds of ms, so the request and the read are
// separated in time and loop() keeps running in between.
void updateTemperature(uint32_t now) {
  if (!conversionPending && (uint32_t)(now - lastTempRequestMs) >= TEMP_PERIOD_MS) {
    tempSensor.requestTemperatures();  // returns at once (wait for conversion is off)
    conversionPending = true;
    conversionStartMs = now;
    lastTempRequestMs = now;
  } else if (conversionPending && (uint32_t)(now - conversionStartMs) >= TEMP_CONVERSION_MS) {
    float t = tempSensor.getTempCByIndex(0);
    conversionPending = false;
    if (t == DEVICE_DISCONNECTED_C || t < -55.0f || t > 125.0f || t == 85.0f) {
      // 85.0 is the power-on reset value, which means a conversion did not complete.
      tempValid = false;
    } else {
      tempValid = true;
      tempC = t;
      tempHistory[tempHead] = t;
      tempHead = (tempHead + 1) % HISTORY;
      if (tempCount < HISTORY) ++tempCount;
    }
  }
}

// Temperature change over the stored history, scaled to degrees per minute.
bool riseCPerMin(float& rate) {
  if (tempCount < HISTORY) return false;  // need a full minute of history
  float newest = tempHistory[(tempHead + HISTORY - 1) % HISTORY];
  float oldest = tempHistory[tempHead];   // when full, head points at the oldest sample
  rate = (newest - oldest) * 60000.0f / ((HISTORY - 1) * (float)TEMP_PERIOD_MS);
  return true;
}

void updateGas(uint32_t now) {
  if ((uint32_t)(now - lastGasMs) < GAS_SAMPLE_MS) return;
  lastGasMs = now;
  int raw = readGas();
  gasAverage = baselineTaken ? 0.8f * gasAverage + 0.2f * raw : raw;
  if (!baselineTaken && (uint32_t)(now - bootMs) >= WARMUP_MS - 10000UL) {
    // Baseline is the average of the last 10 s of the warm-up in clean air.
    baselineSum += raw;
    ++baselineSamples;
  }
}

struct Assessment {
  bool warn;
  bool alarm;
};

Assessment assess() {
  Assessment a = {false, false};
  bool gasWarn = baselineTaken && gasAverage > gasBaseline + GAS_WARN_MARGIN;
  bool gasAlarm = baselineTaken && gasAverage > gasBaseline + GAS_ALARM_MARGIN;
  float rate = 0.0f;
  bool haveRate = riseCPerMin(rate);
  bool heatWarn = tempValid && (tempC >= TEMP_WARN_C || (haveRate && rate >= RISE_WARN_C_PER_MIN));
  bool heatAlarm = tempValid && tempC >= TEMP_ALARM_C;
  a.warn = gasWarn || heatWarn;
  // Two independent indicators together, or one at its alarm level.
  a.alarm = gasAlarm || heatAlarm || (gasWarn && heatWarn);
  return a;
}

void setState(AlarmState next, uint32_t now) {
  state = next;
  stateStartMs = now;
  const __FlashStringHelper* name = F("");
  switch (next) {
    case AlarmState::Warmup: name = F("WARMUP"); break;
    case AlarmState::Normal: name = F("NORMAL"); break;
    case AlarmState::Warning: name = F("WARNING"); break;
    case AlarmState::Alarm: name = F("ALARM"); break;
    case AlarmState::Silenced: name = F("SILENCED"); break;
  }
  Serial.print(F("State: "));
  Serial.println(name);
}

void updateStateMachine(uint32_t now) {
  // Read the button every pass so an old press cannot be applied later.
  bool buttonPressed = button.pressed();

  if (state == AlarmState::Warmup) {
    if ((uint32_t)(now - bootMs) >= WARMUP_MS) {
      if (baselineSamples > 0) {
        gasBaseline = (int)(baselineSum / baselineSamples);
        baselineTaken = true;
        gasAverage = (float)gasBaseline;
        Serial.print(F("Gas baseline = "));
        Serial.println(gasBaseline);
      } else {
        gasBaseline = readGas();
        baselineTaken = true;
      }
      setState(AlarmState::Normal, now);
    }
    return;
  }

  Assessment a = assess();

  // Alarm condition must persist for CONFIRM_MS, which filters brief spikes.
  if (a.alarm) {
    if (!conditionActive) {
      conditionActive = true;
      conditionSinceMs = now;
    }
  } else {
    conditionActive = false;
  }
  bool confirmedAlarm = conditionActive && (uint32_t)(now - conditionSinceMs) >= CONFIRM_MS;

  switch (state) {
    case AlarmState::Normal:
      if (confirmedAlarm) setState(AlarmState::Alarm, now);
      else if (a.warn) setState(AlarmState::Warning, now);
      break;
    case AlarmState::Warning:
      if (confirmedAlarm) setState(AlarmState::Alarm, now);
      else if (!a.warn) setState(AlarmState::Normal, now);
      break;
    case AlarmState::Alarm:
      // Latched: stays in alarm until the button is pressed.
      if (buttonPressed) {
        if (a.alarm || a.warn) {
          silenceUntilMs = now + SILENCE_MS;
          setState(AlarmState::Silenced, now);
        } else {
          setState(AlarmState::Normal, now);
        }
      }
      break;
    case AlarmState::Silenced:
      if (!a.alarm && !a.warn) {
        setState(AlarmState::Normal, now);
      } else if ((int32_t)(now - silenceUntilMs) >= 0) {
        setState(a.alarm ? AlarmState::Alarm : AlarmState::Warning, now);
      }
      break;
    default:
      break;
  }
}

// Alarm tone follows the temporal-3 pattern used by smoke alarms: three 0.5 s
// beeps with 0.5 s gaps, then a 1.5 s pause. One cycle lasts 4 s.
bool temporal3(uint32_t t) {
  uint32_t phase = t % 4000UL;
  if (phase >= 3000UL) return false;
  return (phase % 1000UL) < 500UL;
}

void updateOutputs(uint32_t now) {
  bool ledOk = false, ledWarn = false, ledAlarm = false, buzzer = false;
  switch (state) {
    case AlarmState::Warmup:
      ledWarn = ((now / 500) % 2) == 0;
      break;
    case AlarmState::Normal:
      ledOk = true;
      ledWarn = !tempValid && ((now / 250) % 8) == 0;  // brief blink flags a temperature sensor fault
      break;
    case AlarmState::Warning:
      ledWarn = true;
      buzzer = ((now / 100) % 20) == 0;                // short chirp every 2 s
      break;
    case AlarmState::Alarm:
      ledAlarm = true;
      buzzer = temporal3(now - stateStartMs);
      break;
    case AlarmState::Silenced:
      ledAlarm = ((now / 1000) % 2) == 0;
      break;
  }
  digitalWrite(PIN_LED_OK, ledOk);
  digitalWrite(PIN_LED_WARN, ledWarn);
  digitalWrite(PIN_LED_ALARM, ledAlarm);
  digitalWrite(PIN_BUZZER, buzzer);
}

void report(uint32_t now) {
  if ((uint32_t)(now - lastReportMs) < 2000) return;
  lastReportMs = now;
  Serial.print(F("gas="));
  Serial.print(gasAverage, 0);
  Serial.print(F(" (base "));
  Serial.print(gasBaseline);
  Serial.print(F(")  temp="));
  if (tempValid) {
    Serial.print(tempC, 1);
    Serial.print(F(" C"));
  } else {
    Serial.print(F("SENSOR FAULT"));
  }
  float rate;
  if (riseCPerMin(rate)) {
    Serial.print(F("  rise="));
    Serial.print(rate, 1);
    Serial.print(F(" C/min"));
  }
  Serial.println();
}

void setup() {
  const uint8_t outputs[] = {PIN_BUZZER, PIN_LED_OK, PIN_LED_WARN, PIN_LED_ALARM};
  for (uint8_t i = 0; i < sizeof(outputs); ++i) pinMode(outputs[i], OUTPUT);
  button.begin();
  Serial.begin(115200);
  Serial.println(F("03_Smoke_and_Heat_Alert_System (educational prototype, not a fire alarm)"));
  tempSensor.begin();
  tempSensor.setResolution(12);
  tempSensor.setWaitForConversion(false);
  bootMs = millis();
  lastTempRequestMs = bootMs - TEMP_PERIOD_MS;  // request straight away
  setState(AlarmState::Warmup, bootMs);
}

void loop() {
  uint32_t now = millis();
  button.update();
  updateTemperature(now);
  updateGas(now);
  updateStateMachine(now);
  updateOutputs(now);
  report(now);
}
