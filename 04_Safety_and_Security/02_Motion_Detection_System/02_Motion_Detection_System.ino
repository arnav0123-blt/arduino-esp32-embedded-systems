/*
  02_Motion_Detection_System
  Board: Arduino Uno R3

  PIR motion alarm with an interrupt-driven sensor input, an exit delay when
  arming, an alarm state and a log of the most recent events.

  PIR module: HC-SR501 (or similar). Output is 3.3 V HIGH when motion is
  seen, which an Uno reads as HIGH. The module needs about 30 to 60 s to
  stabilise after power on.

  Wiring (see README):
    PIR VCC -> 5V, GND -> GND, OUT -> D2 (INT0)
    D4  -> arm/disarm button -> GND
    D8  -> 220 ohm -> LED anode, cathode to GND (armed indicator)
    D9  -> active buzzer + (buzzer - to GND)

  Serial commands: a = arm, d = disarm, l = list events, s = status
*/

#include "Debounce.h"

const uint8_t PIN_PIR = 2;
const uint8_t PIN_BUTTON = 4;
const uint8_t PIN_LED = 8;
const uint8_t PIN_BUZZER = 9;

const uint32_t PIR_WARMUP_MS = 30000UL;
const uint32_t EXIT_DELAY_MS = 10000UL;
const uint32_t ALARM_DURATION_MS = 10000UL;
const uint32_t RETRIGGER_LOCKOUT_MS = 2000UL;  // ignore repeat triggers right after one

enum class State : uint8_t { Warmup, Disarmed, ExitDelay, Armed, Alarm };

enum class EventType : uint8_t { Motion, Armed, Disarmed, AlarmStart, AlarmEnd };

struct Event {
  uint32_t timeMs;
  EventType type;
};

const uint8_t LOG_SIZE = 10;
Event eventLog[LOG_SIZE];
uint8_t logCount = 0;
uint8_t logHead = 0;

// Written by the ISR, read by loop().
volatile bool motionFlag = false;
volatile uint32_t motionTimeMs = 0;

Debounced button(PIN_BUTTON, true, 30);
State state = State::Warmup;
uint32_t stateStartMs = 0;
uint32_t lastAcceptedMotionMs = 0;
uint32_t motionCount = 0;

void isrPir() {
  motionTimeMs = millis();
  motionFlag = true;
}

void logEvent(EventType type, uint32_t now) {
  eventLog[logHead] = {now, type};
  logHead = (logHead + 1) % LOG_SIZE;
  if (logCount < LOG_SIZE) ++logCount;
}

const __FlashStringHelper* eventName(EventType t) {
  switch (t) {
    case EventType::Motion: return F("motion");
    case EventType::Armed: return F("armed");
    case EventType::Disarmed: return F("disarmed");
    case EventType::AlarmStart: return F("ALARM start");
    default: return F("alarm end");
  }
}

void printTime(uint32_t ms) {
  uint32_t s = ms / 1000;
  if (s / 3600 < 10) Serial.print('0');
  Serial.print(s / 3600);
  Serial.print(':');
  if ((s / 60) % 60 < 10) Serial.print('0');
  Serial.print((s / 60) % 60);
  Serial.print(':');
  if (s % 60 < 10) Serial.print('0');
  Serial.print(s % 60);
}

void printLog() {
  Serial.print(F("Motion events seen: "));
  Serial.println(motionCount);
  for (uint8_t i = 0; i < logCount; ++i) {  // oldest first
    uint8_t idx = (uint8_t)((logHead + LOG_SIZE - logCount + i) % LOG_SIZE);
    Serial.print(F("  uptime "));
    printTime(eventLog[idx].timeMs);
    Serial.print(F("  "));
    Serial.println(eventName(eventLog[idx].type));
  }
}

void setState(State next, uint32_t now) {
  state = next;
  stateStartMs = now;
  switch (next) {
    case State::Disarmed: Serial.println(F("State: DISARMED")); break;
    case State::ExitDelay: Serial.println(F("State: arming, leave the area")); break;
    case State::Armed: Serial.println(F("State: ARMED")); break;
    case State::Alarm: Serial.println(F("State: ALARM")); break;
    default: break;
  }
  if (next != State::Alarm) digitalWrite(PIN_BUZZER, LOW);
  if (next == State::Disarmed || next == State::Warmup) digitalWrite(PIN_LED, LOW);
}

void arm(uint32_t now) {
  if (state == State::Disarmed) {
    logEvent(EventType::Armed, now);
    setState(State::ExitDelay, now);
  }
}

void disarm(uint32_t now) {
  if (state == State::Armed || state == State::ExitDelay || state == State::Alarm) {
    if (state == State::Alarm) logEvent(EventType::AlarmEnd, now);
    logEvent(EventType::Disarmed, now);
    setState(State::Disarmed, now);
  }
}

void handleMotion(uint32_t now) {
  if (!motionFlag) return;
  noInterrupts();  // copy the 32-bit timestamp without the ISR changing it halfway
  uint32_t t = motionTimeMs;
  motionFlag = false;
  interrupts();

  if ((uint32_t)(t - lastAcceptedMotionMs) < RETRIGGER_LOCKOUT_MS && motionCount > 0) return;
  if (state == State::Warmup) return;  // output is unreliable while warming up
  lastAcceptedMotionMs = t;
  ++motionCount;
  logEvent(EventType::Motion, t);
  Serial.print(F("Motion at "));
  printTime(t);
  Serial.println();
  if (state == State::Armed) {
    logEvent(EventType::AlarmStart, now);
    setState(State::Alarm, now);
  }
}

void updateState(uint32_t now) {
  uint32_t elapsed = now - stateStartMs;
  switch (state) {
    case State::Warmup:
      digitalWrite(PIN_LED, ((now / 1000) % 2) == 0 ? HIGH : LOW);  // slow blink
      if (elapsed >= PIR_WARMUP_MS) {
        motionFlag = false;
        setState(State::Disarmed, now);
      }
      break;
    case State::ExitDelay:
      digitalWrite(PIN_LED, ((now / 200) % 2) == 0 ? HIGH : LOW);  // fast blink
      if (elapsed >= EXIT_DELAY_MS) {
        motionFlag = false;  // discard motion caused by leaving
        setState(State::Armed, now);
      }
      break;
    case State::Armed:
      digitalWrite(PIN_LED, HIGH);
      break;
    case State::Alarm:
      digitalWrite(PIN_LED, ((now / 100) % 2) == 0 ? HIGH : LOW);
      digitalWrite(PIN_BUZZER, ((now / 250) % 2) == 0 ? HIGH : LOW);
      if (elapsed >= ALARM_DURATION_MS) {
        logEvent(EventType::AlarmEnd, now);
        setState(State::Armed, now);  // keeps watching
      }
      break;
    case State::Disarmed:
      break;
  }
}

void handleSerial(uint32_t now) {
  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c == 'a' || c == 'A') arm(now);
    else if (c == 'd' || c == 'D') disarm(now);
    else if (c == 'l' || c == 'L') printLog();
    else if (c == 's' || c == 'S') {
      Serial.print(F("State code "));
      Serial.println((uint8_t)state);
    }
  }
}

void setup() {
  pinMode(PIN_PIR, INPUT);
  pinMode(PIN_LED, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  button.begin();
  Serial.begin(115200);
  Serial.println(F("02_Motion_Detection_System"));
  Serial.println(F("PIR warming up for 30 s..."));
  attachInterrupt(digitalPinToInterrupt(PIN_PIR), isrPir, RISING);
  setState(State::Warmup, millis());
}

void loop() {
  uint32_t now = millis();
  button.update();
  if (button.pressed()) {
    if (state == State::Disarmed) arm(now);
    else disarm(now);
  }
  handleSerial(now);
  handleMotion(now);
  updateState(now);
}
