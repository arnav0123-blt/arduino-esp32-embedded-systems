/*
  05_PWM_LED_Controller
  Board: Arduino Uno R3

  Three potentiometers set the red, green and blue brightness of an RGB LED
  through PWM. A button switches gamma correction on and off so the
  difference between linear and perceptually corrected brightness can be seen.

  Wiring (see README):
    RGB LED (common cathode): cathode -> GND
        red   -> 220 ohm -> D9
        green -> 220 ohm -> D10
        blue  -> 220 ohm -> D11
    Potentiometers (10 k): outer pins to 5V and GND, wiper to
        A0 (red), A1 (green), A2 (blue)
    D2 -> button -> GND (gamma on/off)

  For a common-anode LED set COMMON_ANODE to true and connect the common
  pin to 5V instead of GND.
*/

#include "Debounce.h"
#include "Filters.h"

const uint8_t PIN_PWM[3] = {9, 10, 11};     // R, G, B (all 490 Hz PWM pins)
const uint8_t PIN_POT[3] = {A0, A1, A2};
const uint8_t PIN_BUTTON = 2;
const bool COMMON_ANODE = false;

const float GAMMA = 2.2f;
const uint16_t UPDATE_INTERVAL_MS = 10;
const uint16_t REPORT_INTERVAL_MS = 500;

Debounced button(PIN_BUTTON, true, 30);
ExponentialFilter smoothing[3] = {ExponentialFilter(0.2f),
                                  ExponentialFilter(0.2f),
                                  ExponentialFilter(0.2f)};

uint8_t gammaTable[256];
bool gammaEnabled = true;
uint8_t lastDuty[3] = {0, 0, 0};
uint32_t lastUpdateMs = 0;
uint32_t lastReportMs = 0;

// A lookup table is built once so the loop does not call pow() on every pass.
// It costs 256 bytes of RAM, which is acceptable on an Uno (2 KB).
void buildGammaTable() {
  for (uint16_t i = 0; i < 256; ++i) {
    float corrected = powf(i / 255.0f, GAMMA) * 255.0f;
    gammaTable[i] = (uint8_t)(corrected + 0.5f);
  }
}

void writeChannel(uint8_t channel, uint8_t duty) {
  lastDuty[channel] = duty;
  analogWrite(PIN_PWM[channel], COMMON_ANODE ? 255 - duty : duty);
}

void updateChannels() {
  for (uint8_t ch = 0; ch < 3; ++ch) {
    // 10-bit ADC reading (0..1023) smoothed, then scaled to 8-bit PWM (0..255).
    float filtered = smoothing[ch].update((float)analogRead(PIN_POT[ch]));
    uint8_t level = (uint8_t)constrain((int)(filtered / 4.0f + 0.5f), 0, 255);
    writeChannel(ch, gammaEnabled ? gammaTable[level] : level);
  }
}

void report() {
  Serial.print(F("gamma="));
  Serial.print(gammaEnabled ? F("on ") : F("off"));
  Serial.print(F("  duty R/G/B = "));
  for (uint8_t ch = 0; ch < 3; ++ch) {
    Serial.print(lastDuty[ch]);
    Serial.print(ch < 2 ? '/' : '\n');
  }
}

void setup() {
  for (uint8_t ch = 0; ch < 3; ++ch) pinMode(PIN_PWM[ch], OUTPUT);
  button.begin();
  buildGammaTable();
  Serial.begin(115200);
  Serial.println(F("05_PWM_LED_Controller: button toggles gamma correction"));
}

void loop() {
  uint32_t now = millis();
  button.update();
  if (button.pressed()) {
    gammaEnabled = !gammaEnabled;
    Serial.println(gammaEnabled ? F("Gamma correction ON") : F("Gamma correction OFF"));
  }
  if ((uint32_t)(now - lastUpdateMs) >= UPDATE_INTERVAL_MS) {
    lastUpdateMs = now;
    updateChannels();
  }
  if ((uint32_t)(now - lastReportMs) >= REPORT_INTERVAL_MS) {
    lastReportMs = now;
    report();
  }
}
