/*
  02_LCD_Menu_System
  Board: Arduino Uno R3

  Menu system on a 16x2 I2C LCD driven by a 4x4 matrix keypad. Menu items:
  live temperature (TMP36), alert limit (typed on the keypad and saved to
  EEPROM), backlight on/off and uptime.

  Keys:  A = up   B = down   # = select / save   * = back / cancel   0-9 = digits

  Libraries (Library Manager): "hd44780" by Bill Perry (finds the I2C address
  by itself), "Keypad" by Mark Stanley and Alexander Brevig.

  Wiring (see README):
    LCD I2C backpack (PCF8574): VCC -> 5V, GND -> GND, SDA -> A4, SCL -> A5
    Keypad rows R1..R4 -> D9, D8, D7, D6   columns C1..C4 -> D5, D4, D3, D2
    TMP36: pin 1 -> 5V, pin 2 (output) -> A0, pin 3 -> GND (flat face towards you)
    Alert LED: D10 -> 220 ohm -> LED -> GND
*/

#include <Wire.h>
#include <hd44780.h>
#include <hd44780ioClass/hd44780_I2Cexp.h>
#include <Keypad.h>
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

hd44780_I2Cexp lcd;

const uint8_t PIN_TMP36 = A0;
const uint8_t PIN_ALERT_LED = 10;

const uint16_t TEMP_INTERVAL_MS = 500;
const int16_t LIMIT_MIN_C = 0;
const int16_t LIMIT_MAX_C = 125;   // TMP36 range ends at 125 C
const float ALERT_HYSTERESIS_C = 1.0f;

enum class Screen : uint8_t { Menu, Temperature, EditLimit, Uptime };
enum class Action : uint8_t { ShowTemperature, EditLimit, ToggleBacklight, ShowUptime };

struct MenuItem {
  const char* label;
  Action action;
};

const MenuItem MENU[] = {
    {"Temperature", Action::ShowTemperature},
    {"Alert limit", Action::EditLimit},
    {"Backlight", Action::ToggleBacklight},
    {"Uptime", Action::ShowUptime},
};
const uint8_t MENU_COUNT = sizeof(MENU) / sizeof(MENU[0]);

struct Settings {
  uint8_t magic;
  int16_t limitC;
  uint8_t backlightOn;
  uint8_t checksum;
};
const uint8_t SETTINGS_MAGIC = 0xC3;
const int EEPROM_ADDR = 0;
Settings settings = {SETTINGS_MAGIC, 30, 1, 0};

Screen screen = Screen::Menu;
uint8_t selected = 0;
bool needsRedraw = true;
char entry[4] = "";
uint8_t entryLen = 0;

float tempC = NAN;
bool alertOn = false;
uint32_t lastTempMs = 0;
uint32_t lastLiveDrawMs = 0;

uint8_t settingsChecksum(const Settings& s) {
  const uint8_t* p = (const uint8_t*)&s;
  uint8_t sum = 0;
  for (size_t i = 0; i < sizeof(Settings) - 1; ++i) sum ^= p[i];
  return sum;
}

void saveSettings() {
  settings.magic = SETTINGS_MAGIC;
  settings.checksum = settingsChecksum(settings);
  EEPROM.put(EEPROM_ADDR, settings);
}

void loadSettings() {
  Settings stored;
  EEPROM.get(EEPROM_ADDR, stored);
  if (stored.magic == SETTINGS_MAGIC && stored.checksum == settingsChecksum(stored) &&
      stored.limitC >= LIMIT_MIN_C && stored.limitC <= LIMIT_MAX_C) {
    settings = stored;
  }
}

// Writes exactly 16 characters so old text is overwritten without clear(),
// which would make the display flicker.
void printRow(uint8_t row, const char* text) {
  char buf[17];
  snprintf(buf, sizeof(buf), "%-16s", text);
  lcd.setCursor(0, row);
  lcd.print(buf);
}

void applyBacklight() {
  if (settings.backlightOn) lcd.backlight();
  else lcd.noBacklight();
}

float readTemperatureC() {
  uint32_t sum = 0;
  for (uint8_t i = 0; i < 16; ++i) sum += analogRead(PIN_TMP36);  // averaging reduces ADC noise
  float volts = (sum / 16.0f) * 5.0f / 1023.0f;  // assumes a 5 V ADC reference
  return (volts - 0.5f) * 100.0f;                // TMP36: 500 mV at 0 C, 10 mV per C
}

void updateTemperature(uint32_t now) {
  if ((uint32_t)(now - lastTempMs) < TEMP_INTERVAL_MS) return;
  lastTempMs = now;
  tempC = readTemperatureC();
  if (!alertOn && tempC >= settings.limitC) alertOn = true;
  else if (alertOn && tempC < settings.limitC - ALERT_HYSTERESIS_C) alertOn = false;
  digitalWrite(PIN_ALERT_LED, alertOn ? HIGH : LOW);
}

void drawScreen(uint32_t now) {
  char line[17];
  char num[8];
  switch (screen) {
    case Screen::Menu:
      snprintf(line, sizeof(line), "> %s", MENU[selected].label);
      printRow(0, line);
      snprintf(line, sizeof(line), "  %s", MENU[(selected + 1) % MENU_COUNT].label);
      printRow(1, line);
      break;
    case Screen::Temperature:
      dtostrf(tempC, 5, 1, num);  // avr-libc snprintf has no %f, so format the float separately
      snprintf(line, sizeof(line), "Temp:%s C", num);
      printRow(0, line);
      snprintf(line, sizeof(line), "Limit:%d C %s", settings.limitC, alertOn ? "ALERT" : "ok");
      printRow(1, line);
      break;
    case Screen::EditLimit:
      printRow(0, "Alert limit (C)");
      snprintf(line, sizeof(line), "New:%-3s #ok *esc", entry);
      printRow(1, line);
      break;
    case Screen::Uptime: {
      uint32_t s = now / 1000UL;
      printRow(0, "Uptime");
      snprintf(line, sizeof(line), "%02lu:%02lu:%02lu", (unsigned long)(s / 3600UL),
               (unsigned long)((s / 60UL) % 60UL), (unsigned long)(s % 60UL));
      printRow(1, line);
      break;
    }
  }
}

void goTo(Screen next) {
  screen = next;
  needsRedraw = true;
  entryLen = 0;
  entry[0] = '\0';
}

void runMenuAction(Action action) {
  switch (action) {
    case Action::ShowTemperature: goTo(Screen::Temperature); break;
    case Action::EditLimit: goTo(Screen::EditLimit); break;
    case Action::ShowUptime: goTo(Screen::Uptime); break;
    case Action::ToggleBacklight:
      settings.backlightOn = !settings.backlightOn;
      applyBacklight();
      saveSettings();
      needsRedraw = true;
      break;
  }
}

void commitLimit() {
  int value = atoi(entry);
  if (entryLen == 0 || value < LIMIT_MIN_C || value > LIMIT_MAX_C) {
    printRow(1, "Range 0 to 125");
    delay(800);  // short message, acceptable for this rare error path
    goTo(Screen::EditLimit);
    return;
  }
  settings.limitC = (int16_t)value;
  saveSettings();
  goTo(Screen::Menu);
}

void handleKey(char key) {
  switch (screen) {
    case Screen::Menu:
      if (key == 'A') selected = (selected + MENU_COUNT - 1) % MENU_COUNT;
      else if (key == 'B') selected = (selected + 1) % MENU_COUNT;
      else if (key == '#') {
        runMenuAction(MENU[selected].action);
        return;
      }
      needsRedraw = true;
      break;
    case Screen::EditLimit:
      if (key >= '0' && key <= '9' && entryLen < 3) {
        entry[entryLen++] = key;
        entry[entryLen] = '\0';
        needsRedraw = true;
      } else if (key == '#') {
        commitLimit();
      } else if (key == '*') {
        goTo(Screen::Menu);
      }
      break;
    default:
      if (key == '*') goTo(Screen::Menu);
      break;
  }
}

void setup() {
  pinMode(PIN_ALERT_LED, OUTPUT);
  Serial.begin(115200);
  int status = lcd.begin(16, 2);
  if (status) {
    Serial.print(F("LCD init failed, code "));
    Serial.println(status);
    while (true) {  // nothing useful can be done without the display
      digitalWrite(PIN_ALERT_LED, !digitalRead(PIN_ALERT_LED));
      delay(200);
    }
  }
  keypad.setDebounceTime(30);
  loadSettings();
  applyBacklight();
  Serial.println(F("02_LCD_Menu_System"));
  tempC = readTemperatureC();
}

void loop() {
  uint32_t now = millis();
  char key = keypad.getKey();
  if (key != NO_KEY) handleKey(key);
  updateTemperature(now);

  // Live screens refresh twice a second, other screens only when something changed.
  bool live = (screen == Screen::Temperature || screen == Screen::Uptime);
  if (live && (uint32_t)(now - lastLiveDrawMs) >= 500) {
    lastLiveDrawMs = now;
    needsRedraw = true;
  }
  if (needsRedraw) {
    needsRedraw = false;
    drawScreen(now);
  }
}
