/*
  05_Soil_Moisture_Monitor
  Board: Arduino Uno R3

  Reads a capacitive soil moisture sensor, converts the reading to a
  percentage using a two-point calibration saved in EEPROM, and shows the
  state on the Serial Monitor and two LEDs.

  Use a CAPACITIVE sensor (for example "v1.2"). Resistive fork sensors
  corrode within weeks because DC current flows through the soil.

  Wiring (see README):
    Sensor VCC -> 5V (the v1.2 board has a 3.3 V regulator and accepts 3.3 to 5.5 V)
    Sensor GND -> GND, AOUT -> A0
    D8 -> 220 ohm -> red LED (too dry), D7 -> 220 ohm -> green LED (OK)

  Serial commands (115200 baud):
    d   store the current reading as DRY  (sensor in air)
    w   store the current reading as WET  (sensor in water up to the line)
    p   print calibration
    r   reset to defaults
*/

#include <EEPROM.h>
#include "Filters.h"

const uint8_t PIN_SENSOR = A0;
const uint8_t PIN_LED_DRY = 8;
const uint8_t PIN_LED_OK = 7;

const uint16_t SAMPLE_INTERVAL_MS = 200;
const uint16_t REPORT_INTERVAL_MS = 2000;

const float DRY_BELOW_PCT = 30.0f;  // below this the soil is "dry"
const float DRY_CLEAR_PCT = 35.0f;  // hysteresis: must rise above this to leave "dry"
const float WET_ABOVE_PCT = 80.0f;
const float WET_CLEAR_PCT = 75.0f;
const int MIN_CAL_SPAN = 50;        // counts between dry and wet readings

struct Calibration {
  uint8_t magic;
  int16_t dryRaw;
  int16_t wetRaw;
  uint8_t checksum;
};

const uint8_t CAL_MAGIC = 0xA5;
const int EEPROM_ADDR = 0;

// Typical but unverified starting values. Always calibrate your own sensor.
Calibration cal = {CAL_MAGIC, 520, 260, 0};

enum class Soil : uint8_t { Dry, Ok, Wet };
Soil soil = Soil::Ok;

MovingAverage<16> rawAverage;
uint32_t lastSampleMs = 0;
uint32_t lastReportMs = 0;
float moisturePct = 0.0f;
float rawMean = 0.0f;

uint8_t calChecksum(const Calibration& c) {
  const uint8_t* p = (const uint8_t*)&c;
  uint8_t sum = 0;
  for (size_t i = 0; i < sizeof(Calibration) - 1; ++i) sum ^= p[i];
  return sum;
}

bool calibrationUsable() {
  return abs(cal.dryRaw - cal.wetRaw) >= MIN_CAL_SPAN;
}

void saveCalibration() {
  cal.magic = CAL_MAGIC;
  cal.checksum = calChecksum(cal);
  EEPROM.put(EEPROM_ADDR, cal);  // put() only writes bytes that changed
}

void loadCalibration() {
  Calibration stored;
  EEPROM.get(EEPROM_ADDR, stored);
  if (stored.magic == CAL_MAGIC && stored.checksum == calChecksum(stored)) {
    cal = stored;
    Serial.println(F("Calibration loaded from EEPROM."));
  } else {
    Serial.println(F("No valid calibration in EEPROM, using defaults. Calibrate with 'd' and 'w'."));
  }
}

void printCalibration() {
  Serial.print(F("dry="));
  Serial.print(cal.dryRaw);
  Serial.print(F(" wet="));
  Serial.println(cal.wetRaw);
}

// Linear map between the two calibration points. Works whichever way round
// the sensor reads (capacitive sensors read lower when wetter).
float rawToPercent(float raw) {
  float p = 100.0f * (raw - cal.dryRaw) / (float)(cal.wetRaw - cal.dryRaw);
  return constrain(p, 0.0f, 100.0f);
}

void updateState() {
  switch (soil) {
    case Soil::Dry:
      if (moisturePct > DRY_CLEAR_PCT) soil = Soil::Ok;
      break;
    case Soil::Wet:
      if (moisturePct < WET_CLEAR_PCT) soil = Soil::Ok;
      break;
    case Soil::Ok:
      if (moisturePct < DRY_BELOW_PCT) soil = Soil::Dry;
      else if (moisturePct > WET_ABOVE_PCT) soil = Soil::Wet;
      break;
  }
  digitalWrite(PIN_LED_DRY, soil == Soil::Dry ? HIGH : LOW);
  digitalWrite(PIN_LED_OK, soil == Soil::Ok ? HIGH : LOW);
}

void printBar(float pct) {
  const uint8_t width = 20;
  uint8_t filled = (uint8_t)(pct * width / 100.0f + 0.5f);
  Serial.print('[');
  for (uint8_t i = 0; i < width; ++i) Serial.print(i < filled ? '#' : '-');
  Serial.print(']');
}

void report() {
  Serial.print(F("raw="));
  Serial.print(rawMean, 0);
  Serial.print(F("  moisture="));
  Serial.print(moisturePct, 0);
  Serial.print(F("% "));
  printBar(moisturePct);
  Serial.print(F("  state="));
  switch (soil) {
    case Soil::Dry: Serial.println(F("DRY")); break;
    case Soil::Wet: Serial.println(F("WET")); break;
    default: Serial.println(F("OK")); break;
  }
}

void handleSerial() {
  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    switch (c) {
      case 'd': case 'D':
        cal.dryRaw = (int16_t)rawMean;
        saveCalibration();
        Serial.print(F("Dry point stored: "));
        Serial.println(cal.dryRaw);
        break;
      case 'w': case 'W':
        cal.wetRaw = (int16_t)rawMean;
        saveCalibration();
        Serial.print(F("Wet point stored: "));
        Serial.println(cal.wetRaw);
        break;
      case 'p': case 'P':
        printCalibration();
        break;
      case 'r': case 'R':
        cal = {CAL_MAGIC, 520, 260, 0};
        saveCalibration();
        Serial.println(F("Calibration reset."));
        break;
      default:
        break;
    }
    if (!calibrationUsable()) {
      Serial.println(F("Warning: dry and wet points are too close together."));
    }
  }
}

void setup() {
  pinMode(PIN_LED_DRY, OUTPUT);
  pinMode(PIN_LED_OK, OUTPUT);
  Serial.begin(115200);
  Serial.println(F("05_Soil_Moisture_Monitor"));
  loadCalibration();
  printCalibration();
}

void loop() {
  uint32_t now = millis();
  handleSerial();

  if ((uint32_t)(now - lastSampleMs) >= SAMPLE_INTERVAL_MS) {
    lastSampleMs = now;
    int raw = analogRead(PIN_SENSOR);
    if (raw <= 5 || raw >= 1018) {
      // A reading stuck at either end of the ADC range usually means a
      // disconnected or shorted sensor.
      Serial.println(F("Warning: sensor reading at ADC limit, check wiring."));
      return;
    }
    rawAverage.add((float)raw);
    rawMean = rawAverage.average();
    if (calibrationUsable()) {
      moisturePct = rawToPercent(rawMean);
      updateState();
    }
  }

  if ((uint32_t)(now - lastReportMs) >= REPORT_INTERVAL_MS) {
    lastReportMs = now;
    report();
  }
}
