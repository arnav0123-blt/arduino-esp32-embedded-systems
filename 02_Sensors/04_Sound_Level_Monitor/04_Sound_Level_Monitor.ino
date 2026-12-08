/*
  04_Sound_Level_Monitor
  Board: Arduino Uno R3

  Samples an analog microphone module for 50 ms at a time and computes the
  AC RMS amplitude and peak-to-peak value. The DC bias is removed by
  subtracting the window mean, the idle noise floor is subtracted, and the
  result is shown as a level relative to ADC full scale (dBFS-like).

  This is a relative level. It is NOT a calibrated sound pressure level in dB SPL.

  Suitable modules: MAX4466 or MAX9814 breakout (analog out, biased at about
  half of supply), or the analog output of a KY-037 type module.

  Wiring (see README):
    Mic module VCC -> 5V, GND -> GND, OUT (analog) -> A0
    D13 -> onboard LED (loud indicator)

  Output format suits the Arduino Serial Plotter:
    level_dB,peak_dB,threshold_dB
*/

#include "Filters.h"

const uint8_t PIN_MIC = A0;
const uint8_t PIN_LED = 13;

const uint16_t WINDOW_MS = 50;           // 20 windows per second
const uint16_t NOISE_FLOOR_MS = 2000;    // quiet period at start used to measure noise
const float FULL_SCALE_RMS = 362.0f;     // 0 dBFS reference: full scale sine, 512 / sqrt(2) counts
const float THRESHOLD_ABOVE_NOISE_DB = 10.0f;
const float PEAK_DECAY_DB_PER_WINDOW = 0.5f;
const float DB_FLOOR = -70.0f;           // value shown for silence

struct WindowResult {
  float rms;       // AC RMS in ADC counts
  int peakToPeak;  // counts
  uint16_t samples;
};

ExponentialFilter levelFilter(0.3f);
RunningStats noiseStats;

float noiseRms = 0.0f;
bool noiseMeasured = false;
float peakHoldDb = DB_FLOOR;

// Samples the microphone for WINDOW_MS. This loop blocks for 50 ms by design,
// because the ADC must be read back to back to see the waveform. Everything
// else in the sketch is short, so 50 ms is acceptable here.
WindowResult sampleWindow() {
  uint32_t sum = 0;
  uint32_t sumSquares = 0;
  int minVal = 1023;
  int maxVal = 0;
  uint16_t n = 0;

  uint32_t start = millis();
  while ((uint32_t)(millis() - start) < WINDOW_MS) {
    int v = analogRead(PIN_MIC);
    sum += v;
    sumSquares += (uint32_t)v * (uint32_t)v;
    if (v < minVal) minVal = v;
    if (v > maxVal) maxVal = v;
    ++n;
  }

  WindowResult r = {0.0f, 0, n};
  if (n == 0) return r;
  float mean = (float)sum / n;
  float variance = (float)sumSquares / n - mean * mean;  // E[x^2] - mean^2
  r.rms = variance > 0.0f ? sqrtf(variance) : 0.0f;
  r.peakToPeak = maxVal - minVal;
  return r;
}

float toDb(float rms) {
  if (rms < 0.5f) return DB_FLOOR;  // below ADC resolution, report the floor
  float db = 20.0f * log10f(rms / FULL_SCALE_RMS);
  return max(db, DB_FLOOR);
}

// Removes the idle noise in quadrature: noise and signal add as powers,
// so the signal RMS is sqrt(total^2 - noise^2).
float removeNoise(float rms) {
  float s = rms * rms - noiseRms * noiseRms;
  return s > 0.0f ? sqrtf(s) : 0.0f;
}

void measureNoiseFloor() {
  Serial.println(F("Measuring noise floor, keep the room quiet for 2 s..."));
  uint32_t start = millis();
  while ((uint32_t)(millis() - start) < NOISE_FLOOR_MS) {
    WindowResult w = sampleWindow();
    noiseStats.add(w.rms);
  }
  noiseRms = noiseStats.mean();
  noiseMeasured = true;
  Serial.print(F("Noise floor RMS = "));
  Serial.print(noiseRms, 2);
  Serial.print(F(" counts ("));
  Serial.print(toDb(noiseRms), 1);
  Serial.println(F(" dBFS)"));
}

void setup() {
  pinMode(PIN_LED, OUTPUT);
  Serial.begin(115200);
  Serial.println(F("04_Sound_Level_Monitor (relative level, not dB SPL)"));
  measureNoiseFloor();
  peakHoldDb = DB_FLOOR;
}

void loop() {
  WindowResult w = sampleWindow();
  float signalRms = removeNoise(w.rms);
  float levelDb = toDb(levelFilter.update(signalRms));
  float thresholdDb = toDb(noiseRms) + THRESHOLD_ABOVE_NOISE_DB;

  // Peak hold: jumps up immediately, decays slowly.
  if (levelDb > peakHoldDb) peakHoldDb = levelDb;
  else peakHoldDb = max(peakHoldDb - PEAK_DECAY_DB_PER_WINDOW, DB_FLOOR);

  digitalWrite(PIN_LED, levelDb > thresholdDb ? HIGH : LOW);

  Serial.print(levelDb, 1);
  Serial.print(',');
  Serial.print(peakHoldDb, 1);
  Serial.print(',');
  Serial.println(thresholdDb, 1);
}
