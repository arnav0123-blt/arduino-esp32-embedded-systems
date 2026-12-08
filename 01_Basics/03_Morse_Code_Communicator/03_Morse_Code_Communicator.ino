/*
  03_Morse_Code_Communicator
  Board: Arduino Uno R3

  Type text in the Serial Monitor (115200 baud, "Newline" line ending) and the
  sketch plays it as Morse code on an LED and a buzzer. Playback is a small
  state machine driven by millis(), so loop() never waits and the serial port
  stays responsive while a message plays.

  Commands:
    !<number>   set speed in words per minute, e.g. !15  (range 5 to 30)
    anything else is treated as text to send (A-Z, 0-9 and spaces)

  Timing (PARIS standard), one unit = 1200 / WPM milliseconds:
    dot 1 unit, dash 3 units, gap between elements 1 unit,
    gap between letters 3 units, gap between words 7 units

  Wiring (see README):
    D13 -> 220 ohm -> LED anode, cathode to GND
    D8  -> passive buzzer +, buzzer - to GND
           (for an active buzzer set BUZZER_PASSIVE to false)
*/

const uint8_t PIN_LED = 13;
const uint8_t PIN_BUZZER = 8;
const bool BUZZER_PASSIVE = true;
const uint16_t TONE_HZ = 700;

const uint8_t MAX_TEXT = 32;
// Worst case is 6 symbols per character (5 elements plus a gap marker).
const uint16_t MAX_SYMBOLS = MAX_TEXT * 6 + 1;

uint8_t wpm = 12;

// International Morse code for A-Z and 0-9.
const char* const LETTERS[26] = {
    ".-",   "-...", "-.-.", "-..",  ".",    "..-.", "--.",  "....", "..",
    ".---", "-.-",  ".-..", "--",   "-.",   "---",  ".--.", "--.-", ".-.",
    "...",  "-",    "..-",  "...-", ".--",  "-..-", "-.--", "--.."};
const char* const DIGITS[10] = {"-----", ".----", "..---", "...--", "....-",
                                ".....", "-....", "--...", "---..", "----."};

// The message is expanded once into a flat symbol string so the player only
// has to walk along it:
//   '.' dot    '-' dash
//   ' ' extra gap between letters (2 units)
//   '/' extra gap between words   (6 units)
// A dot or dash is always followed by a 1 unit gap, which brings the totals
// to 3 units between letters and 7 units between words.
char symbols[MAX_SYMBOLS];
uint16_t symbolCount = 0;
uint16_t symbolIndex = 0;

enum class Phase : uint8_t { Idle, On, ElementGap, MarkerGap };
Phase phase = Phase::Idle;
uint32_t phaseStartMs = 0;
uint16_t phaseDurationMs = 0;

char inputBuffer[MAX_TEXT + 1];
uint8_t inputLength = 0;

uint16_t unitMs() { return 1200 / wpm; }

const char* codeFor(char c) {
  if (c >= 'A' && c <= 'Z') return LETTERS[c - 'A'];
  if (c >= 'a' && c <= 'z') return LETTERS[c - 'a'];
  if (c >= '0' && c <= '9') return DIGITS[c - '0'];
  return nullptr;
}

// Builds the symbol string. Returns false if nothing playable was found.
bool encodeMessage(const char* text) {
  symbolCount = 0;
  for (uint8_t i = 0; text[i] != '\0'; ++i) {
    char c = text[i];
    if (c == ' ') {
      // Ignore leading and repeated spaces. A word gap replaces the letter gap.
      if (symbolCount > 0 && symbols[symbolCount - 1] != '/') {
        if (symbols[symbolCount - 1] == ' ') --symbolCount;
        symbols[symbolCount++] = '/';
      }
      continue;
    }
    const char* code = codeFor(c);
    if (code == nullptr) {
      Serial.print(F("Skipping unsupported character '"));
      Serial.print(c);
      Serial.println('\'');
      continue;
    }
    for (const char* p = code; *p; ++p) symbols[symbolCount++] = *p;
    symbols[symbolCount++] = ' ';  // letter gap
  }
  // Trailing gaps are not needed.
  while (symbolCount > 0 &&
         (symbols[symbolCount - 1] == ' ' || symbols[symbolCount - 1] == '/')) {
    --symbolCount;
  }
  return symbolCount > 0;
}

void setOutputs(bool on) {
  digitalWrite(PIN_LED, on ? HIGH : LOW);
  if (BUZZER_PASSIVE) {
    if (on) tone(PIN_BUZZER, TONE_HZ);
    else noTone(PIN_BUZZER);
  } else {
    digitalWrite(PIN_BUZZER, on ? HIGH : LOW);
  }
}

// Starts the symbol at symbolIndex, or finishes the message.
void beginSymbol(uint32_t now) {
  if (symbolIndex >= symbolCount) {
    phase = Phase::Idle;
    setOutputs(false);
    Serial.println(F("Done."));
    return;
  }
  phaseStartMs = now;
  switch (symbols[symbolIndex]) {
    case '.':
      setOutputs(true);
      phase = Phase::On;
      phaseDurationMs = unitMs();
      break;
    case '-':
      setOutputs(true);
      phase = Phase::On;
      phaseDurationMs = 3 * unitMs();
      break;
    case ' ':
      phase = Phase::MarkerGap;
      phaseDurationMs = 2 * unitMs();
      break;
    default:  // '/'
      phase = Phase::MarkerGap;
      phaseDurationMs = 6 * unitMs();
      break;
  }
}

void updatePlayer(uint32_t now) {
  if (phase == Phase::Idle) return;
  if ((uint32_t)(now - phaseStartMs) < phaseDurationMs) return;

  if (phase == Phase::On) {
    setOutputs(false);
    phase = Phase::ElementGap;  // 1 unit of silence after every dot or dash
    phaseStartMs = now;
    phaseDurationMs = unitMs();
  } else {
    // ElementGap or MarkerGap finished: move on to the next symbol.
    ++symbolIndex;
    beginSymbol(now);
  }
}

void handleLine(const char* line) {
  if (line[0] == '!') {
    int requested = atoi(line + 1);
    if (requested >= 5 && requested <= 30) {
      wpm = (uint8_t)requested;
      Serial.print(F("Speed set to "));
      Serial.print(wpm);
      Serial.println(F(" WPM"));
    } else {
      Serial.println(F("Speed must be 5 to 30 WPM"));
    }
    return;
  }
  if (phase != Phase::Idle) {
    Serial.println(F("Still sending, try again when it says Done."));
    return;
  }
  if (!encodeMessage(line)) {
    Serial.println(F("Nothing to send."));
    return;
  }
  Serial.print(F("Sending: "));
  for (uint16_t i = 0; i < symbolCount; ++i) Serial.print(symbols[i]);
  Serial.println();
  symbolIndex = 0;
  beginSymbol(millis());
}

// Collects characters until a newline without ever blocking.
void readSerial() {
  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      inputBuffer[inputLength] = '\0';
      if (inputLength > 0) handleLine(inputBuffer);
      inputLength = 0;
    } else if (inputLength < MAX_TEXT) {
      inputBuffer[inputLength++] = c;
    }  // characters beyond MAX_TEXT are dropped
  }
}

void setup() {
  pinMode(PIN_LED, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  setOutputs(false);
  Serial.begin(115200);
  Serial.println(F("03_Morse_Code_Communicator"));
  Serial.println(F("Type text and press Enter. Use !<wpm> to change speed."));
}

void loop() {
  readSerial();
  updatePlayer(millis());
}
