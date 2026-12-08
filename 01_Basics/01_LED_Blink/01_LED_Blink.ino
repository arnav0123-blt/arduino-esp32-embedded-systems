/*
  01_LED_Blink
  Board: Arduino Uno R3 (also fine on Nano / Mega)

  Non-blocking LED patterns driven by a table, plus a second LED that blinks
  at a fixed rate to show that nothing in the sketch waits on delay().
  A push button cycles through the patterns.

  Wiring (see README):
    D8  -> 220 ohm -> LED A anode, cathode to GND   (pattern LED)
    D7  -> 220 ohm -> LED B anode, cathode to GND   (independent 1 Hz LED)
    D2  -> push button -> GND                       (internal pull-up used)
*/

#include "Debounce.h"

const uint8_t PIN_LED_PATTERN = 8;
const uint8_t PIN_LED_STEADY = 7;
const uint8_t PIN_BUTTON = 2;

// One step = LED on for onMs, then off for offMs.
struct Step {
  uint16_t onMs;
  uint16_t offMs;
};

struct Pattern {
  const char* name;
  const Step* steps;
  uint8_t length;
};

const Step SLOW[] = {{500, 500}};
const Step FAST[] = {{100, 100}};
const Step HEARTBEAT[] = {{80, 120}, {80, 720}};
const Step DOUBLE_FLASH[] = {{60, 100}, {60, 780}};
const Step LONG_SHORT[] = {{600, 200}, {150, 1050}};

const Pattern PATTERNS[] = {
    {"slow blink (1 Hz)", SLOW, 1},
    {"fast blink (5 Hz)", FAST, 1},
    {"heartbeat", HEARTBEAT, 2},
    {"double flash", DOUBLE_FLASH, 2},
    {"long-short", LONG_SHORT, 2},
};
const uint8_t PATTERN_COUNT = sizeof(PATTERNS) / sizeof(PATTERNS[0]);

const uint16_t STEADY_HALF_PERIOD_MS = 500;

Debounced button(PIN_BUTTON, true, 30);

uint8_t patternIndex = 0;
uint8_t stepIndex = 0;
bool patternLedOn = false;
uint32_t phaseStartMs = 0;

bool steadyLedOn = false;
uint32_t steadyStartMs = 0;

void startPattern(uint8_t index, uint32_t now) {
  patternIndex = index;
  stepIndex = 0;
  patternLedOn = true;
  digitalWrite(PIN_LED_PATTERN, HIGH);
  phaseStartMs = now;
  Serial.print(F("Pattern: "));
  Serial.println(PATTERNS[patternIndex].name);
}

// Advances the pattern state machine. Subtracting timestamps as unsigned
// numbers keeps this correct when millis() wraps around after about 49 days.
void updatePatternLed(uint32_t now) {
  const Pattern& p = PATTERNS[patternIndex];
  const Step& s = p.steps[stepIndex];
  uint16_t phaseLength = patternLedOn ? s.onMs : s.offMs;

  if ((uint32_t)(now - phaseStartMs) < phaseLength) return;

  phaseStartMs = now;
  if (patternLedOn) {
    patternLedOn = false;
  } else {
    patternLedOn = true;
    stepIndex = (uint8_t)((stepIndex + 1) % p.length);
  }
  digitalWrite(PIN_LED_PATTERN, patternLedOn ? HIGH : LOW);
}

void updateSteadyLed(uint32_t now) {
  if ((uint32_t)(now - steadyStartMs) >= STEADY_HALF_PERIOD_MS) {
    steadyStartMs = now;
    steadyLedOn = !steadyLedOn;
    digitalWrite(PIN_LED_STEADY, steadyLedOn ? HIGH : LOW);
  }
}

void setup() {
  pinMode(PIN_LED_PATTERN, OUTPUT);
  pinMode(PIN_LED_STEADY, OUTPUT);
  button.begin();
  Serial.begin(115200);
  Serial.println(F("01_LED_Blink: press the button to change pattern"));
  startPattern(0, millis());
}

void loop() {
  uint32_t now = millis();
  button.update();
  if (button.pressed()) {
    startPattern((uint8_t)((patternIndex + 1) % PATTERN_COUNT), now);
  }
  updatePatternLed(now);
  updateSteadyLed(now);
}
