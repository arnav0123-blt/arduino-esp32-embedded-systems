/*
  08_Infrared_Obstacle_Detection
  Board: Arduino Uno R3

  Two IR obstacle sensors mounted side by side turn into a bidirectional
  object counter. The order in which the beams are broken gives the
  direction of travel (A then B = "in", B then A = "out"). Each sensor
  signal is debounced, and a state machine tracks the passage.

  Sensor modules: FC-51 style (IR LED + photodiode + LM393). The output goes
  LOW when an obstacle is detected. Range is set with the on-board trimmer.

  Wiring (see README):
    Sensor A: VCC -> 5V, GND -> GND, OUT -> D2
    Sensor B: VCC -> 5V, GND -> GND, OUT -> D3
    D13 -> onboard LED (blinks on each count), D8 -> active buzzer + (optional)

  Mount the sensors 3 to 5 cm apart so that an object breaks them one after
  the other, and angle them slightly apart so they do not see each other's
  light.
*/

#include "Debounce.h"

const uint8_t PIN_SENSOR_A = 2;
const uint8_t PIN_SENSOR_B = 3;
const uint8_t PIN_LED = 13;
const uint8_t PIN_BUZZER = 8;

const uint16_t DEBOUNCE_MS = 15;
const uint32_t PASS_TIMEOUT_MS = 3000;   // object parked in the beam longer than this is ignored
const uint16_t FEEDBACK_MS = 120;

Debounced sensorA(PIN_SENSOR_A, true, DEBOUNCE_MS);
Debounced sensorB(PIN_SENSOR_B, true, DEBOUNCE_MS);

enum class Pass : uint8_t {
  Idle,
  EnteringA,   // A broke first, B not yet
  EnteringB,   // B broke first, A not yet
  BothFromA,   // both broken, A was first
  BothFromB,   // both broken, B was first
  WaitClear    // timed out, wait until both beams are clear
};

Pass pass = Pass::Idle;
uint32_t passStartMs = 0;
uint32_t countIn = 0;
uint32_t countOut = 0;
uint32_t aborted = 0;
uint32_t feedbackUntilMs = 0;

void startFeedback(uint32_t now) {
  feedbackUntilMs = now + FEEDBACK_MS;
  digitalWrite(PIN_LED, HIGH);
  digitalWrite(PIN_BUZZER, HIGH);
}

void updateFeedback(uint32_t now) {
  if (feedbackUntilMs != 0 && (int32_t)(now - feedbackUntilMs) >= 0) {
    digitalWrite(PIN_LED, LOW);
    digitalWrite(PIN_BUZZER, LOW);
    feedbackUntilMs = 0;
  }
}

void setPass(Pass next, uint32_t now) {
  pass = next;
  passStartMs = now;
}

void printCounts() {
  Serial.print(F("in="));
  Serial.print(countIn);
  Serial.print(F("  out="));
  Serial.print(countOut);
  Serial.print(F("  inside="));
  Serial.print((long)countIn - (long)countOut);
  Serial.print(F("  aborted="));
  Serial.println(aborted);
}

void updatePass(uint32_t now) {
  bool a = sensorA.active();  // true = beam broken
  bool b = sensorB.active();
  bool timedOut = (uint32_t)(now - passStartMs) > PASS_TIMEOUT_MS;

  switch (pass) {
    case Pass::Idle:
      if (a && b) setPass(Pass::WaitClear, now);  // both at once: cannot tell direction
      else if (a) setPass(Pass::EnteringA, now);
      else if (b) setPass(Pass::EnteringB, now);
      break;

    case Pass::EnteringA:
      if (b) setPass(Pass::BothFromA, now);
      else if (!a) { ++aborted; setPass(Pass::Idle, now); }  // backed out
      else if (timedOut) setPass(Pass::WaitClear, now);
      break;

    case Pass::EnteringB:
      if (a) setPass(Pass::BothFromB, now);
      else if (!b) { ++aborted; setPass(Pass::Idle, now); }
      else if (timedOut) setPass(Pass::WaitClear, now);
      break;

    case Pass::BothFromA:
      if (!a && !b) {
        ++countIn;
        startFeedback(now);
        Serial.print(F("IN   "));
        printCounts();
        setPass(Pass::Idle, now);
      } else if (timedOut) {
        setPass(Pass::WaitClear, now);
      }
      break;

    case Pass::BothFromB:
      if (!a && !b) {
        ++countOut;
        startFeedback(now);
        Serial.print(F("OUT  "));
        printCounts();
        setPass(Pass::Idle, now);
      } else if (timedOut) {
        setPass(Pass::WaitClear, now);
      }
      break;

    case Pass::WaitClear:
      if (!a && !b) setPass(Pass::Idle, now);
      break;
  }
}

void setup() {
  pinMode(PIN_LED, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  sensorA.begin();
  sensorB.begin();
  Serial.begin(115200);
  Serial.println(F("08_Infrared_Obstacle_Detection: A then B = IN, B then A = OUT"));
}

void loop() {
  uint32_t now = millis();
  sensorA.update();
  sensorB.update();
  updatePass(now);
  updateFeedback(now);
}
