/*
  04_Traffic_Light_Controller
  Board: Arduino Uno R3

  Pedestrian-actuated traffic light built as a table-driven finite state
  machine. Cars have a green light until a pedestrian presses the button and
  the minimum green time has passed. A conflict monitor refuses to show car
  green and pedestrian green together and drops into a flashing red fail-safe.

  Wiring (see README):
    Cars:        D8 red, D9 yellow, D10 green    (each via 220 ohm to GND)
    Pedestrians: D11 red, D12 green              (each via 220 ohm to GND)
    D2  -> pedestrian button -> GND
    D13 -> onboard LED, lit while a request is waiting
*/

#include "Debounce.h"

const uint8_t PIN_CAR_RED = 8;
const uint8_t PIN_CAR_YELLOW = 9;
const uint8_t PIN_CAR_GREEN = 10;
const uint8_t PIN_PED_RED = 11;
const uint8_t PIN_PED_GREEN = 12;
const uint8_t PIN_BUTTON = 2;
const uint8_t PIN_REQUEST_LED = 13;

enum State : uint8_t {
  CAR_GREEN,
  CAR_YELLOW,
  ALL_RED_BEFORE_PED,
  PED_WALK,
  PED_FLASH,
  ALL_RED_BEFORE_CARS,
  CAR_RED_AMBER,
  STATE_COUNT
};

struct StateDef {
  const char* name;
  bool carRed, carYellow, carGreen;
  bool pedRed, pedGreen;
  uint16_t durationMs;  // for CAR_GREEN this is the minimum green time
};

// Order must match the State enum.
const StateDef STATES[STATE_COUNT] = {
    {"CAR_GREEN",           false, false, true,  true,  false, 8000},
    {"CAR_YELLOW",          false, true,  false, true,  false, 3000},
    {"ALL_RED_BEFORE_PED",  true,  false, false, true,  false, 1500},
    {"PED_WALK",            true,  false, false, false, true,  6000},
    {"PED_FLASH",           true,  false, false, false, true,  4000},
    {"ALL_RED_BEFORE_CARS", true,  false, false, true,  false, 1500},
    {"CAR_RED_AMBER",       true,  true,  false, true,  false, 1500},
};

const uint16_t PED_FLASH_HALF_PERIOD_MS = 400;

Debounced button(PIN_BUTTON, true, 30);

State state = CAR_GREEN;
uint32_t stateStartMs = 0;
bool pedRequest = false;
bool faulted = false;

void writeLights(bool carR, bool carY, bool carG, bool pedR, bool pedG) {
  // Conflict monitor: these two outputs must never be on together.
  if (carG && pedG) {
    faulted = true;
  }
  if (faulted) {
    // Fail-safe: everything off except the red lights.
    carY = carG = pedG = false;
    carR = pedR = true;
  }
  digitalWrite(PIN_CAR_RED, carR);
  digitalWrite(PIN_CAR_YELLOW, carY);
  digitalWrite(PIN_CAR_GREEN, carG);
  digitalWrite(PIN_PED_RED, pedR);
  digitalWrite(PIN_PED_GREEN, pedG);
}

void enterState(State next, uint32_t now) {
  state = next;
  stateStartMs = now;
  if (next == PED_WALK) pedRequest = false;  // request is being served
  const StateDef& s = STATES[next];
  writeLights(s.carRed, s.carYellow, s.carGreen, s.pedRed, s.pedGreen);
  Serial.print(F("State: "));
  Serial.println(s.name);
}

// Decides whether the current state is finished and which state follows.
void updateStateMachine(uint32_t now) {
  uint32_t elapsed = now - stateStartMs;
  const StateDef& s = STATES[state];

  switch (state) {
    case CAR_GREEN:
      if (pedRequest && elapsed >= s.durationMs) enterState(CAR_YELLOW, now);
      break;
    case CAR_YELLOW:
      if (elapsed >= s.durationMs) enterState(ALL_RED_BEFORE_PED, now);
      break;
    case ALL_RED_BEFORE_PED:
      if (elapsed >= s.durationMs) enterState(PED_WALK, now);
      break;
    case PED_WALK:
      if (elapsed >= s.durationMs) enterState(PED_FLASH, now);
      break;
    case PED_FLASH: {
      // Flash the pedestrian green to warn that the crossing time is ending.
      bool on = ((elapsed / PED_FLASH_HALF_PERIOD_MS) % 2) == 0;
      writeLights(true, false, false, false, on);
      if (elapsed >= s.durationMs) enterState(ALL_RED_BEFORE_CARS, now);
      break;
    }
    case ALL_RED_BEFORE_CARS:
      if (elapsed >= s.durationMs) enterState(CAR_RED_AMBER, now);
      break;
    case CAR_RED_AMBER:
      if (elapsed >= s.durationMs) enterState(CAR_GREEN, now);
      break;
    default:
      break;
  }
}

void runFailSafe(uint32_t now) {
  bool on = ((now / 500) % 2) == 0;
  digitalWrite(PIN_CAR_RED, on);
  digitalWrite(PIN_PED_RED, on);
  digitalWrite(PIN_CAR_YELLOW, LOW);
  digitalWrite(PIN_CAR_GREEN, LOW);
  digitalWrite(PIN_PED_GREEN, LOW);
}

void setup() {
  const uint8_t outputs[] = {PIN_CAR_RED, PIN_CAR_YELLOW, PIN_CAR_GREEN,
                             PIN_PED_RED, PIN_PED_GREEN, PIN_REQUEST_LED};
  for (uint8_t i = 0; i < sizeof(outputs); ++i) pinMode(outputs[i], OUTPUT);
  button.begin();
  Serial.begin(115200);
  Serial.println(F("04_Traffic_Light_Controller"));
  enterState(CAR_GREEN, millis());
}

void loop() {
  uint32_t now = millis();

  if (faulted) {
    runFailSafe(now);
    return;
  }

  button.update();
  // Requests are latched except while pedestrians are already crossing.
  if (button.pressed() && state != PED_WALK && state != PED_FLASH) {
    if (!pedRequest) Serial.println(F("Pedestrian request latched"));
    pedRequest = true;
  }
  digitalWrite(PIN_REQUEST_LED, pedRequest ? HIGH : LOW);

  updateStateMachine(now);
}
