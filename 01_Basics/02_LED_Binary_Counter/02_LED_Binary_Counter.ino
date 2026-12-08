/*
  02_LED_Binary_Counter
  Board: Arduino Uno R3 (INT0 and INT1 are on D2 and D3)

  Shows a 4-bit value on four LEDs. The counter advances on a timer
  (non-blocking). Two buttons use hardware interrupts: one flips the count
  direction, the other pauses and resumes.

  Wiring (see README):
    D4 (bit 0, LSB), D5 (bit 1), D6 (bit 2), D7 (bit 3, MSB)
        each -> 220 ohm -> LED anode, cathode to GND
    D2 -> button -> GND   (direction)
    D3 -> button -> GND   (pause)
*/

const uint8_t LED_PINS[4] = {4, 5, 6, 7};  // index = bit number
const uint8_t PIN_DIRECTION = 2;
const uint8_t PIN_PAUSE = 3;

const uint16_t STEP_INTERVAL_MS = 500;
const uint16_t ISR_LOCKOUT_MS = 200;  // ignores contact bounce

// Shared between the ISRs and loop(). volatile stops the compiler caching
// these in registers. Single-byte reads and writes are atomic on AVR.
volatile bool countingUp = true;
volatile bool paused = false;
volatile uint32_t lastDirectionIsrMs = 0;
volatile uint32_t lastPauseIsrMs = 0;

uint8_t value = 0;
uint32_t lastStepMs = 0;

void isrDirection() {
  uint32_t now = millis();  // millis() can be read inside an ISR, it just does not advance
  if ((uint32_t)(now - lastDirectionIsrMs) > ISR_LOCKOUT_MS) {
    countingUp = !countingUp;
    lastDirectionIsrMs = now;
  }
}

void isrPause() {
  uint32_t now = millis();
  if ((uint32_t)(now - lastPauseIsrMs) > ISR_LOCKOUT_MS) {
    paused = !paused;
    lastPauseIsrMs = now;
  }
}

void showBinary(uint8_t v) {
  for (uint8_t bit = 0; bit < 4; ++bit) {
    digitalWrite(LED_PINS[bit], bitRead(v, bit) ? HIGH : LOW);
  }
}

void printValue(uint8_t v) {
  Serial.print(F("dec "));
  if (v < 10) Serial.print(' ');
  Serial.print(v);
  Serial.print(F("  bin "));
  for (int8_t bit = 3; bit >= 0; --bit) Serial.print(bitRead(v, bit));
  Serial.print(F("  hex 0x"));
  Serial.println(v, HEX);
}

void stepCounter() {
  if (countingUp) value = (value + 1) & 0x0F;   // wraps 15 -> 0
  else value = (value - 1) & 0x0F;              // wraps 0 -> 15
  showBinary(value);
  printValue(value);
}

void setup() {
  for (uint8_t i = 0; i < 4; ++i) pinMode(LED_PINS[i], OUTPUT);
  pinMode(PIN_DIRECTION, INPUT_PULLUP);
  pinMode(PIN_PAUSE, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PIN_DIRECTION), isrDirection, FALLING);
  attachInterrupt(digitalPinToInterrupt(PIN_PAUSE), isrPause, FALLING);
  Serial.begin(115200);
  Serial.println(F("02_LED_Binary_Counter"));
  showBinary(value);
}

void loop() {
  uint32_t now = millis();
  if (!paused && (uint32_t)(now - lastStepMs) >= STEP_INTERVAL_MS) {
    lastStepMs = now;
    stepCounter();
  }
}
