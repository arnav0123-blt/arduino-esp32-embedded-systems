/*
  01_OLED_Dashboard
  Board: ESP32 DevKit V1 (ESP32-WROOM-32), Arduino-ESP32 core 3.x
  (an Arduino Uno can drive a 128x32 SSD1306, but 128x64 needs 1 KB of its 2 KB RAM)

  Shows BME280 and LDR readings on a 128x64 SSD1306 OLED over I2C. Three
  pages (overview, light, temperature history) rotate automatically. A button
  switches page by hand and pauses the rotation for 15 s.

  Libraries (Library Manager): "Adafruit SSD1306", "Adafruit GFX Library",
  "Adafruit BME280 Library" (with Adafruit BusIO and Adafruit Unified Sensor).

  Wiring (see README), everything on 3.3 V:
    OLED and BME280 share the I2C bus: SDA -> GPIO21, SCL -> GPIO22,
        VCC -> 3V3, GND -> GND  (OLED at 0x3C, BME280 at 0x76 or 0x77)
    LDR     3V3 -> LDR -> GPIO34 -> 10 kohm -> GND   (ADC1, input only)
    Button  GPIO27 -> button -> GND

  Set USE_SIMULATED_DATA to 1 to test the display without the BME280.
*/

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "EnvSensor.h"
#include "Debounce.h"
#include "Filters.h"

#ifndef USE_SIMULATED_DATA
#define USE_SIMULATED_DATA 0
#endif

const int PIN_SDA = 21;
const int PIN_SCL = 22;
const int PIN_LDR = 34;
const int PIN_BUTTON = 27;

const uint8_t SCREEN_W = 128;
const uint8_t SCREEN_H = 64;
const uint8_t OLED_ADDR = 0x3C;

const float LIGHT_DARK_MV = 100.0f;    // placeholders, measure your own
const float LIGHT_BRIGHT_MV = 2800.0f;

const uint32_t SAMPLE_INTERVAL_MS = 2000;
const uint32_t HISTORY_INTERVAL_MS = 5000;
const uint32_t DRAW_INTERVAL_MS = 250;
const uint32_t PAGE_ROTATE_MS = 4000;
const uint32_t MANUAL_HOLD_MS = 15000;
const uint8_t HISTORY_SIZE = 64;

enum Page : uint8_t { PAGE_OVERVIEW, PAGE_LIGHT, PAGE_HISTORY, PAGE_COUNT };

Adafruit_SSD1306 display(SCREEN_W, SCREEN_H, &Wire, -1);  // -1: no reset pin
EnvSensor env;
Debounced button(PIN_BUTTON, true, 30);
ExponentialFilter lightFilter(0.3f);

bool displayOk = false;
EnvReading latest;
float lightPct = 0.0f;

float history[HISTORY_SIZE];
uint8_t historyCount = 0;
uint8_t historyHead = 0;

Page page = PAGE_OVERVIEW;
uint32_t lastSampleMs = 0;
uint32_t lastHistoryMs = 0;
uint32_t lastDrawMs = 0;
uint32_t lastPageChangeMs = 0;
uint32_t manualUntilMs = 0;

void sampleSensors() {
  env.read(latest);  // latest.valid tells the display whether to trust it
  uint32_t sum = 0;
  for (uint8_t i = 0; i < 8; ++i) sum += analogReadMilliVolts(PIN_LDR);
  float mv = lightFilter.update(sum / 8.0f);
  lightPct = constrain((mv - LIGHT_DARK_MV) * 100.0f / (LIGHT_BRIGHT_MV - LIGHT_DARK_MV), 0.0f, 100.0f);
}

void storeHistory() {
  if (!latest.valid) return;
  history[historyHead] = latest.tempC;
  historyHead = (uint8_t)((historyHead + 1) % HISTORY_SIZE);
  if (historyCount < HISTORY_SIZE) ++historyCount;
}

void drawHeader(const char* title) {
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.print(title);
  if (env.isSimulated()) {
    display.setCursor(86, 0);
    display.print("SIMULATED");
  }
  display.drawFastHLine(0, 10, SCREEN_W, SSD1306_WHITE);
}

void drawOverview() {
  drawHeader("Environment");
  if (!latest.valid) {
    display.setTextSize(2);
    display.setCursor(0, 24);
    display.print("BME280");
    display.setCursor(0, 44);
    display.print("no data");
    return;
  }
  display.setTextSize(2);
  display.setCursor(0, 16);
  display.print(latest.tempC, 1);
  display.print(" C");
  display.setTextSize(1);
  display.setCursor(0, 40);
  display.print("Humidity ");
  display.print(latest.humidity, 0);
  display.print(" %");
  display.setCursor(0, 52);
  display.print("Pressure ");
  display.print(latest.pressureHpa, 1);
  display.print(" hPa");
}

void drawLight() {
  drawHeader("Light (relative)");
  display.setTextSize(2);
  display.setCursor(0, 18);
  display.print(lightPct, 0);
  display.print(" %");
  display.drawRect(0, 44, SCREEN_W, 14, SSD1306_WHITE);
  int fill = (int)(lightPct * (SCREEN_W - 4) / 100.0f);
  display.fillRect(2, 46, fill, 10, SSD1306_WHITE);
}

void drawHistory() {
  drawHeader("Temp history");
  if (historyCount < 2) {
    display.setCursor(0, 28);
    display.print("collecting data...");
    return;
  }
  float mn = 1e9f, mx = -1e9f;
  for (uint8_t i = 0; i < historyCount; ++i) {
    uint8_t idx = (uint8_t)((historyHead + HISTORY_SIZE - historyCount + i) % HISTORY_SIZE);
    mn = min(mn, history[idx]);
    mx = max(mx, history[idx]);
  }
  if (mx - mn < 1.0f) {  // avoid a flat line filling the graph with noise
    float mid = (mx + mn) / 2.0f;
    mn = mid - 0.5f;
    mx = mid + 0.5f;
  }
  display.setCursor(70, 0);
  display.print(mn, 1);
  display.print('-');
  display.print(mx, 1);

  const int top = 14, bottom = 63;
  int prevX = 0, prevY = 0;
  for (uint8_t i = 0; i < historyCount; ++i) {
    uint8_t idx = (uint8_t)((historyHead + HISTORY_SIZE - historyCount + i) % HISTORY_SIZE);
    int x = i * (SCREEN_W - 1) / (historyCount - 1);
    int y = bottom - (int)((history[idx] - mn) / (mx - mn) * (bottom - top));
    if (i > 0) display.drawLine(prevX, prevY, x, y, SSD1306_WHITE);
    prevX = x;
    prevY = y;
  }
}

void draw() {
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  switch (page) {
    case PAGE_OVERVIEW: drawOverview(); break;
    case PAGE_LIGHT: drawLight(); break;
    default: drawHistory(); break;
  }
  display.display();  // sends the frame buffer over I2C
}

void updatePage(uint32_t now) {
  button.update();
  if (button.pressed()) {
    page = (Page)((page + 1) % PAGE_COUNT);
    lastPageChangeMs = now;
    manualUntilMs = now + MANUAL_HOLD_MS;
    lastDrawMs = 0;  // redraw immediately
  } else if ((int32_t)(now - manualUntilMs) >= 0 && (uint32_t)(now - lastPageChangeMs) >= PAGE_ROTATE_MS) {
    page = (Page)((page + 1) % PAGE_COUNT);
    lastPageChangeMs = now;
  }
}

void setup() {
  Serial.begin(115200);
  Wire.begin(PIN_SDA, PIN_SCL);
  analogSetAttenuation(ADC_11db);
  button.begin();

  displayOk = display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR);
  if (!displayOk) Serial.println("SSD1306 not found at 0x3C. Check wiring and address (0x3D on some boards).");
  if (!env.begin(USE_SIMULATED_DATA)) Serial.println("BME280 not found at 0x76 or 0x77.");
  if (env.isSimulated()) Serial.println("WARNING: simulated BME280 data");
  Serial.println("01_OLED_Dashboard");
  sampleSensors();
}

void loop() {
  uint32_t now = millis();
  updatePage(now);

  if ((uint32_t)(now - lastSampleMs) >= SAMPLE_INTERVAL_MS) {
    lastSampleMs = now;
    sampleSensors();
    if (latest.valid) {
      Serial.printf("T=%.1f C  RH=%.0f %%  P=%.1f hPa  light=%.0f %%\n", latest.tempC,
                    latest.humidity, latest.pressureHpa, lightPct);
    }
  }
  if ((uint32_t)(now - lastHistoryMs) >= HISTORY_INTERVAL_MS) {
    lastHistoryMs = now;
    storeHistory();
  }
  if (displayOk && (uint32_t)(now - lastDrawMs) >= DRAW_INTERVAL_MS) {
    lastDrawMs = now;
    draw();
  }
}
