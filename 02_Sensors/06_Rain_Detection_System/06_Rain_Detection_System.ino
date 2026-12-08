/*
  06_Rain_Detection_System
  Board: Arduino Uno R3

  Detects rain with a rain-plate + LM393 comparator module. The module is
  powered from a GPIO pin and only switched on briefly for each reading,
  which greatly reduces the electrolytic corrosion of the plate traces.
  A debounced event detector with separate start and end delays records
  rain events (start time, duration, peak wetness).

  Wiring (see README):
    Module VCC -> D7  (powered only while sampling, see note)
    Module GND -> GND
    Module AO  -> A0  (analog output, lower reading = wetter)
    Module DO  -> not used here (the module's own threshold is bypassed)
    D8 -> 220 ohm -> LED anode, cathode to GND  (rain indicator)

  Power note: the module draws roughly 10 to 20 mA. That is within the
  20 mA recommended per Uno pin, but check yours. If it draws more, switch
  its supply with a transistor instead.

  Serial commands: e = print event log, s = print status
*/

#include "Filters.h"

const uint8_t PIN_POWER = 7;
const uint8_t PIN_SENSOR = A0;
const uint8_t PIN_LED = 8;

const uint16_t SAMPLE_INTERVAL_MS = 1000;
const uint16_t POWER_SETTLE_MS = 20;

// Calibration points (ADC counts). Measure your own: dry plate and a wet plate.
const int ADC_DRY = 1000;
const int ADC_WET = 300;

const float RAIN_START_PCT = 20.0f;  // wetness needed to count as raining
const float RAIN_END_PCT = 8.0f;     // must fall below this to count as dry
const uint32_t START_CONFIRM_MS = 3000;   // wet this long before rain is declared
const uint32_t END_CONFIRM_MS = 20000;    // dry this long before rain is over

const uint8_t MAX_EVENTS = 5;

struct RainEvent {
  uint32_t startMs;
  uint32_t durationMs;
  uint8_t peakPct;
};

RainEvent events[MAX_EVENTS];
uint8_t eventCount = 0;   // total stored, up to MAX_EVENTS
uint8_t eventHead = 0;    // next slot to write (ring buffer)
uint32_t totalEvents = 0;

enum class RainState : uint8_t { Dry, PendingStart, Raining, PendingEnd };
RainState rainState = RainState::Dry;

ExponentialFilter wetnessFilter(0.3f);
float wetnessPct = 0.0f;
uint32_t pendingSinceMs = 0;
uint32_t currentStartMs = 0;
uint8_t currentPeak = 0;
uint32_t lastSampleMs = 0;

// Powers the module, waits for it to settle and reads the analog output.
// The 20 ms wait is the only blocking delay and it happens once per second.
int readRainRaw() {
  digitalWrite(PIN_POWER, HIGH);
  delay(POWER_SETTLE_MS);
  int raw = analogRead(PIN_SENSOR);
  digitalWrite(PIN_POWER, LOW);
  return raw;
}

float rawToWetness(int raw) {
  float p = 100.0f * (ADC_DRY - raw) / (float)(ADC_DRY - ADC_WET);
  return constrain(p, 0.0f, 100.0f);
}

void recordEvent(uint32_t endMs) {
  RainEvent& e = events[eventHead];
  e.startMs = currentStartMs;
  e.durationMs = endMs - currentStartMs;
  e.peakPct = currentPeak;
  eventHead = (eventHead + 1) % MAX_EVENTS;
  if (eventCount < MAX_EVENTS) ++eventCount;
  ++totalEvents;
}

void updateRainState(uint32_t now) {
  switch (rainState) {
    case RainState::Dry:
      if (wetnessPct >= RAIN_START_PCT) {
        rainState = RainState::PendingStart;
        pendingSinceMs = now;
      }
      break;
    case RainState::PendingStart:
      if (wetnessPct < RAIN_START_PCT) {
        rainState = RainState::Dry;  // short splash, ignore
      } else if ((uint32_t)(now - pendingSinceMs) >= START_CONFIRM_MS) {
        rainState = RainState::Raining;
        currentStartMs = pendingSinceMs;
        currentPeak = (uint8_t)wetnessPct;
        Serial.println(F("RAIN STARTED"));
      }
      break;
    case RainState::Raining:
      if ((uint8_t)wetnessPct > currentPeak) currentPeak = (uint8_t)wetnessPct;
      if (wetnessPct < RAIN_END_PCT) {
        rainState = RainState::PendingEnd;
        pendingSinceMs = now;
      }
      break;
    case RainState::PendingEnd:
      if (wetnessPct >= RAIN_END_PCT) {
        rainState = RainState::Raining;  // plate got wet again
      } else if ((uint32_t)(now - pendingSinceMs) >= END_CONFIRM_MS) {
        recordEvent(pendingSinceMs);
        rainState = RainState::Dry;
        Serial.println(F("RAIN ENDED"));
      }
      break;
  }
  digitalWrite(PIN_LED, (rainState == RainState::Raining || rainState == RainState::PendingEnd) ? HIGH : LOW);
}

void printUptime(uint32_t ms) {
  uint32_t s = ms / 1000;
  Serial.print(s / 3600);
  Serial.print('h');
  Serial.print((s / 60) % 60);
  Serial.print('m');
  Serial.print(s % 60);
  Serial.print('s');
}

void printEvents() {
  Serial.print(F("Total rain events since boot: "));
  Serial.println(totalEvents);
  // Oldest first.
  for (uint8_t i = 0; i < eventCount; ++i) {
    uint8_t idx = (uint8_t)((eventHead + MAX_EVENTS - eventCount + i) % MAX_EVENTS);
    Serial.print(F("  start at "));
    printUptime(events[idx].startMs);
    Serial.print(F(", lasted "));
    printUptime(events[idx].durationMs);
    Serial.print(F(", peak wetness "));
    Serial.print(events[idx].peakPct);
    Serial.println('%');
  }
}

void printStatus(int raw) {
  Serial.print(F("raw="));
  Serial.print(raw);
  Serial.print(F("  wetness="));
  Serial.print(wetnessPct, 0);
  Serial.print(F("%  state="));
  switch (rainState) {
    case RainState::Dry: Serial.println(F("dry")); break;
    case RainState::PendingStart: Serial.println(F("wet, confirming")); break;
    case RainState::Raining: Serial.println(F("RAINING")); break;
    case RainState::PendingEnd: Serial.println(F("drying, confirming")); break;
  }
}

void setup() {
  pinMode(PIN_POWER, OUTPUT);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_POWER, LOW);
  Serial.begin(115200);
  Serial.println(F("06_Rain_Detection_System  (e = events, s = status)"));
}

void loop() {
  uint32_t now = millis();
  static int lastRaw = 0;

  if ((uint32_t)(now - lastSampleMs) >= SAMPLE_INTERVAL_MS) {
    lastSampleMs = now;
    lastRaw = readRainRaw();
    wetnessPct = wetnessFilter.update(rawToWetness(lastRaw));
    updateRainState(now);
    printStatus(lastRaw);
  }

  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c == 'e' || c == 'E') printEvents();
    else if (c == 's' || c == 'S') printStatus(lastRaw);
  }
}
