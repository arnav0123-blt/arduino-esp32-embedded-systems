/*
  01_Keypad_Security_System
  Board: Arduino Uno R3

  PIN lock with a 4x4 matrix keypad, a servo bolt, status LEDs and a buzzer.
  Features: escalating lockout after wrong attempts, auto re-lock, and PIN
  change from the keypad (stored in EEPROM).

  Keys:
    0-9   enter digits            #  submit        *  clear entry
    A     (when unlocked) change PIN               D  (when unlocked) lock now

  Libraries (Library Manager): "Keypad" by Mark Stanley, Alexander Brevig.
  "Servo" and "EEPROM" are built in.

  Wiring (see README):
    Keypad rows R1..R4 -> D9, D8, D7, D6
    Keypad cols C1..C4 -> D5, D4, D3, D2
    Servo signal -> D10, servo power from an external 5 V supply (shared GND)
    Green LED -> D11, red LED -> D12 (each via 220 ohm to GND)
    Buzzer (active) -> A0 (used as a digital output), other pin to GND

  Security note: this is a teaching project. The PIN is stored in plain text in
  EEPROM and the default PIN is in the source. Do not protect anything valuable.
*/

#include <Keypad.h>
#include <Servo.h>
#include <EEPROM.h>

const byte ROWS = 4;
const byte COLS = 4;
char keys[ROWS][COLS] = {
    {'1', '2', '3', 'A'},
    {'4', '5', '6', 'B'},
    {'7', '8', '9', 'C'},
    {'*', '0', '#', 'D'}};
byte rowPins[ROWS] = {9, 8, 7, 6};
byte colPins[COLS] = {5, 4, 3, 2};
Keypad keypad = Keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS);

const uint8_t PIN_SERVO = 10;
const uint8_t PIN_LED_GREEN = 11;
const uint8_t PIN_LED_RED = 12;
const uint8_t PIN_BUZZER = A0;

const uint8_t SERVO_LOCKED_DEG = 0;
const uint8_t SERVO_UNLOCKED_DEG = 90;
const uint16_t SERVO_TRAVEL_MS = 700;   // time allowed for the servo to arrive

const uint8_t MIN_PIN_LEN = 4;
const uint8_t MAX_PIN_LEN = 8;
const char DEFAULT_PIN[] = "1234";      // change this, or set a new PIN from the keypad

const uint8_t MAX_ATTEMPTS = 3;
const uint32_t LOCKOUT_BASE_MS = 30000UL;  // doubles after each lockout, up to 16x
const uint32_t UNLOCK_HOLD_MS = 8000UL;
const uint32_t ENTRY_TIMEOUT_MS = 15000UL; // clears a half-typed PIN

const int EEPROM_ADDR = 0;
const uint8_t PIN_MAGIC = 0x5A;

enum class State : uint8_t { Locked, Unlocked, SetNewPin, Lockout };

struct StoredPin {
  uint8_t magic;
  uint8_t length;
  char digits[MAX_PIN_LEN + 1];
};

Servo bolt;
State state = State::Locked;

char currentPin[MAX_PIN_LEN + 1];
char entry[MAX_PIN_LEN + 1];
uint8_t entryLen = 0;
uint32_t lastKeyMs = 0;

uint8_t failedAttempts = 0;
uint8_t lockoutCount = 0;
uint32_t stateStartMs = 0;
uint32_t lockoutDurationMs = 0;

bool servoMoving = false;
uint32_t servoMoveStartMs = 0;
uint32_t buzzerOffMs = 0;

void beep(uint16_t ms) {
  digitalWrite(PIN_BUZZER, HIGH);
  buzzerOffMs = millis() + ms;
}

void updateBuzzer(uint32_t now) {
  if (buzzerOffMs != 0 && (int32_t)(now - buzzerOffMs) >= 0) {
    digitalWrite(PIN_BUZZER, LOW);
    buzzerOffMs = 0;
  }
}

// The servo is attached only while it moves. A held servo hums, draws current
// and jitters, and there is nothing to gain from powering it at rest.
void moveBolt(uint8_t degrees) {
  bolt.attach(PIN_SERVO);
  bolt.write(degrees);
  servoMoving = true;
  servoMoveStartMs = millis();
}

void updateServo(uint32_t now) {
  if (servoMoving && (uint32_t)(now - servoMoveStartMs) >= SERVO_TRAVEL_MS) {
    bolt.detach();
    servoMoving = false;
  }
}

void clearEntry() {
  entryLen = 0;
  entry[0] = '\0';
}

void setState(State next, uint32_t now) {
  state = next;
  stateStartMs = now;
  clearEntry();
  digitalWrite(PIN_LED_GREEN, next == State::Unlocked || next == State::SetNewPin ? HIGH : LOW);
  digitalWrite(PIN_LED_RED, next == State::Locked ? HIGH : LOW);
}

void loadPin() {
  StoredPin stored;
  EEPROM.get(EEPROM_ADDR, stored);
  bool valid = stored.magic == PIN_MAGIC && stored.length >= MIN_PIN_LEN && stored.length <= MAX_PIN_LEN;
  if (valid) {
    for (uint8_t i = 0; i < stored.length; ++i) {
      if (stored.digits[i] < '0' || stored.digits[i] > '9') valid = false;
    }
  }
  if (valid) {
    memcpy(currentPin, stored.digits, stored.length);
    currentPin[stored.length] = '\0';
  } else {
    strncpy(currentPin, DEFAULT_PIN, MAX_PIN_LEN);
    currentPin[MAX_PIN_LEN] = '\0';
  }
}

void savePin(const char* pin) {
  StoredPin stored;
  memset(&stored, 0, sizeof(stored));
  stored.magic = PIN_MAGIC;
  stored.length = (uint8_t)strlen(pin);
  memcpy(stored.digits, pin, stored.length);
  EEPROM.put(EEPROM_ADDR, stored);
  strncpy(currentPin, pin, MAX_PIN_LEN);
  currentPin[MAX_PIN_LEN] = '\0';
}

// Compares every character instead of stopping at the first difference, so
// the time taken does not reveal how many leading digits were right.
bool pinMatches(const char* candidate) {
  size_t lenA = strlen(candidate);
  size_t lenB = strlen(currentPin);
  uint8_t diff = (uint8_t)(lenA ^ lenB);
  for (uint8_t i = 0; i < MAX_PIN_LEN; ++i) {
    char a = i < lenA ? candidate[i] : 0;
    char b = i < lenB ? currentPin[i] : 0;
    diff |= (uint8_t)(a ^ b);
  }
  return diff == 0;
}

void unlock(uint32_t now) {
  failedAttempts = 0;
  lockoutCount = 0;
  moveBolt(SERVO_UNLOCKED_DEG);
  setState(State::Unlocked, now);
  beep(150);
  Serial.println(F("UNLOCKED"));
}

void lockNow(uint32_t now) {
  moveBolt(SERVO_LOCKED_DEG);
  setState(State::Locked, now);
  Serial.println(F("LOCKED"));
}

void registerFailure(uint32_t now) {
  ++failedAttempts;
  beep(600);
  Serial.print(F("Wrong PIN ("));
  Serial.print(failedAttempts);
  Serial.print('/');
  Serial.print(MAX_ATTEMPTS);
  Serial.println(')');
  if (failedAttempts >= MAX_ATTEMPTS) {
    uint8_t shift = lockoutCount < 4 ? lockoutCount : 4;
    lockoutDurationMs = LOCKOUT_BASE_MS << shift;
    if (lockoutCount < 255) ++lockoutCount;
    failedAttempts = 0;
    setState(State::Lockout, now);
    Serial.print(F("LOCKOUT for "));
    Serial.print(lockoutDurationMs / 1000UL);
    Serial.println(F(" s"));
  }
}

void handleKey(char key, uint32_t now) {
  if (state == State::Lockout) return;  // keys are ignored during lockout
  lastKeyMs = now;
  if (key >= '0' && key <= '9') {
    if (entryLen < MAX_PIN_LEN) {
      entry[entryLen++] = key;
      entry[entryLen] = '\0';
      Serial.print('*');  // never echo the digits
      beep(30);
    }
    return;
  }
  if (key == '*') {
    clearEntry();
    Serial.println(F(" (cleared)"));
    return;
  }

  switch (state) {
    case State::Locked:
      if (key == '#' && entryLen > 0) {
        Serial.println();
        if (pinMatches(entry)) unlock(now);
        else registerFailure(now);
        clearEntry();
      }
      break;

    case State::Unlocked:
      if (key == 'D') {
        lockNow(now);
      } else if (key == 'A') {
        setState(State::SetNewPin, now);
        Serial.println(F("Enter new PIN (4 to 8 digits), then #. * cancels."));
      }
      break;

    case State::SetNewPin:
      if (key == '#') {
        Serial.println();
        if (entryLen >= MIN_PIN_LEN) {
          savePin(entry);
          Serial.println(F("PIN changed."));
          beep(200);
          setState(State::Unlocked, now);
        } else {
          Serial.println(F("PIN too short."));
          beep(600);
          clearEntry();
        }
      }
      break;

    case State::Lockout:
      break;  // keys are ignored during lockout
  }
}

void updateState(uint32_t now) {
  switch (state) {
    case State::Unlocked:
      if ((uint32_t)(now - stateStartMs) >= UNLOCK_HOLD_MS) lockNow(now);
      break;
    case State::Lockout:
      // Red LED blinks while locked out.
      digitalWrite(PIN_LED_RED, ((now / 250) % 2) == 0 ? HIGH : LOW);
      if ((uint32_t)(now - stateStartMs) >= lockoutDurationMs) {
        setState(State::Locked, now);
        Serial.println(F("Lockout over."));
      }
      break;
    case State::Locked:
    case State::SetNewPin:
      if (entryLen > 0 && (uint32_t)(now - lastKeyMs) >= ENTRY_TIMEOUT_MS) {
        clearEntry();
        Serial.println(F(" (entry timed out)"));
      }
      break;
  }
}

void setup() {
  pinMode(PIN_LED_GREEN, OUTPUT);
  pinMode(PIN_LED_RED, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  Serial.begin(115200);
  keypad.setDebounceTime(30);
  loadPin();
  Serial.println(F("01_Keypad_Security_System"));
  lockNow(millis());  // start from a known, locked state
}

void loop() {
  uint32_t now = millis();
  char key = keypad.getKey();  // non-blocking, returns NO_KEY (0) when idle
  if (key != NO_KEY) handleKey(key, now);
  updateState(now);
  updateServo(now);
  updateBuzzer(now);
}
