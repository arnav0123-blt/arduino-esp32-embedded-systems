/*
  01_Ultrasonic_Distance_Meter
  Board: Arduino Uno R3 (HC-SR04 is a 5 V part)

  Measures distance with an HC-SR04, rejects bad echoes with a median filter,
  and raises a distance alert. The beep rate rises as an object gets closer.

  Wiring (see README):
    HC-SR04 VCC -> 5V, GND -> GND, TRIG -> D9, ECHO -> D10
    D8  -> active buzzer + (buzzer - to GND)
    D7  -> 220 ohm -> LED anode, cathode to GND (alert LED)

  If you use an ESP32 instead, the ECHO pin outputs 5 V and needs a voltage
  divider (see docs/electronics_notes.md).
*/

#include "Filters.h"

const uint8_t PIN_TRIG = 9;
const uint8_t PIN_ECHO = 10;
const uint8_t PIN_BUZZER = 8;
const uint8_t PIN_LED = 7;

const float AIR_TEMP_C = 20.0f;          // set to the room temperature
const uint32_t ECHO_TIMEOUT_US = 30000;  // about 5 m round trip, beyond sensor range
const float MIN_VALID_CM = 2.0f;         // HC-SR04 datasheet range
const float MAX_VALID_CM = 400.0f;
const uint16_t MEASURE_INTERVAL_MS = 60;  // datasheet advises at least 60 ms between pulses

const float WARN_CM = 50.0f;
const float DANGER_CM = 20.0f;
const float HYSTERESIS_CM = 3.0f;  // stops the alert chattering at a boundary
const uint8_t FAULT_LIMIT = 10;    // consecutive failures before reporting a fault

enum class Zone : uint8_t { Clear, Warning, Danger };

MedianFilter<5> medianFilter;
Zone zone = Zone::Clear;
uint8_t failureCount = 0;
bool faultReported = false;

uint32_t lastMeasureMs = 0;
uint32_t lastBeepMs = 0;
bool buzzerOn = false;
float filteredCm = NAN;

// Speed of sound in dry air: c = 331.3 + 0.606 * T  (m/s, T in degrees C).
float speedOfSoundMps() { return 331.3f + 0.606f * AIR_TEMP_C; }

// Returns the one-way distance in cm, or NAN if no valid echo arrived.
float measureOnceCm() {
  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);  // 10 us trigger pulse required by the sensor
  digitalWrite(PIN_TRIG, LOW);

  uint32_t echoUs = pulseIn(PIN_ECHO, HIGH, ECHO_TIMEOUT_US);
  if (echoUs == 0) return NAN;  // timeout

  // The pulse covers the trip out and back, so halve it.
  // cm per microsecond = (m/s) * 100 / 1e6 = (m/s) / 10000
  float cm = echoUs * speedOfSoundMps() / 20000.0f;
  if (cm < MIN_VALID_CM || cm > MAX_VALID_CM) return NAN;
  return cm;
}

void updateZone(float cm) {
  switch (zone) {
    case Zone::Clear:
      if (cm < WARN_CM) zone = Zone::Warning;
      break;
    case Zone::Warning:
      if (cm < DANGER_CM) zone = Zone::Danger;
      else if (cm > WARN_CM + HYSTERESIS_CM) zone = Zone::Clear;
      break;
    case Zone::Danger:
      if (cm > DANGER_CM + HYSTERESIS_CM) zone = Zone::Warning;
      break;
  }
}

const __FlashStringHelper* zoneName(Zone z) {
  switch (z) {
    case Zone::Warning: return F("WARNING");
    case Zone::Danger: return F("DANGER");
    default: return F("clear");
  }
}

void takeMeasurement() {
  float cm = measureOnceCm();
  if (isnan(cm)) {
    if (failureCount < 255) ++failureCount;
    if (failureCount >= FAULT_LIMIT && !faultReported) {
      Serial.println(F("FAULT: no valid echo. Check wiring and that something is within 4 m."));
      faultReported = true;
    }
    return;
  }
  failureCount = 0;
  faultReported = false;
  medianFilter.add(cm);
  filteredCm = medianFilter.median();
  updateZone(filteredCm);

  Serial.print(F("raw_cm="));
  Serial.print(cm, 1);
  Serial.print(F("  median_cm="));
  Serial.print(filteredCm, 1);
  Serial.print(F("  zone="));
  Serial.println(zoneName(zone));
}

// Beep interval shrinks linearly from 600 ms at WARN_CM to 80 ms near 5 cm.
// In the Danger zone the buzzer stays on. Uses millis(), no delay().
void updateAlert(uint32_t now) {
  if (zone == Zone::Clear || isnan(filteredCm)) {
    digitalWrite(PIN_BUZZER, LOW);
    digitalWrite(PIN_LED, LOW);
    buzzerOn = false;
    return;
  }
  digitalWrite(PIN_LED, HIGH);
  if (zone == Zone::Danger) {
    digitalWrite(PIN_BUZZER, HIGH);
    return;
  }
  float c = constrain(filteredCm, 5.0f, WARN_CM);
  uint16_t interval = (uint16_t)(80.0f + (c - 5.0f) * (600.0f - 80.0f) / (WARN_CM - 5.0f));
  if ((uint32_t)(now - lastBeepMs) >= interval) {
    lastBeepMs = now;
    buzzerOn = !buzzerOn;
    digitalWrite(PIN_BUZZER, buzzerOn ? HIGH : LOW);
  }
}

void setup() {
  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_ECHO, INPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_TRIG, LOW);
  Serial.begin(115200);
  Serial.println(F("01_Ultrasonic_Distance_Meter"));
  Serial.print(F("Speed of sound used: "));
  Serial.print(speedOfSoundMps(), 1);
  Serial.println(F(" m/s"));
}

void loop() {
  uint32_t now = millis();
  if ((uint32_t)(now - lastMeasureMs) >= MEASURE_INTERVAL_MS) {
    lastMeasureMs = now;
    takeMeasurement();
  }
  updateAlert(now);
}
