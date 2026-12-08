/*
  01_Multi_Sensor_Dashboard_FreeRTOS
  Board: ESP32 DevKit V1 (ESP32-WROOM-32), Arduino-ESP32 core 3.x

  Real-time multi-sensor dashboard built on FreeRTOS tasks. Four sensors
  are sampled at different rates and shown together on an SSD1306 OLED, with
  the same data printed to the serial port.

  Tasks:
    sensorTask   (priority 2)  reads BME280, LDR and HC-SR04, handles PIR events
    displayTask  (priority 1)  draws the OLED at 4 Hz from a snapshot
    loop()       prints a serial line once per second

  Why tasks: the HC-SR04 read blocks for up to 30 ms. In its own task that
  does not delay the display. A mutex protects the shared data, and a queue
  carries PIR events from the interrupt to the task, which is the safe way to
  pass data out of an ISR.

  Libraries: Adafruit SSD1306, Adafruit GFX, Adafruit BME280 Library.

  Wiring (see README), 3.3 V logic:
    I2C bus: SDA -> GPIO21, SCL -> GPIO22 (OLED 0x3C and BME280 0x76/0x77)
    LDR:     3V3 -> LDR -> GPIO34 -> 10 kohm -> GND
    HC-SR04: VCC -> 5V (VIN), GND -> GND, TRIG -> GPIO25 (3.3 V output is enough
             to trigger it), ECHO -> divider -> GPIO26:
               ECHO --[1 kohm]--+--[2 kohm]-- GND, GPIO26 at the junction
             The echo pin outputs 5 V and must not go straight to the ESP32.
    PIR:     HC-SR501 VCC -> 5V (VIN), GND -> GND, OUT -> GPIO27 (3.3 V output)
*/

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "EnvSensor.h"
#include "Filters.h"

#ifndef USE_SIMULATED_DATA
#define USE_SIMULATED_DATA 0
#endif

const int PIN_SDA = 21;
const int PIN_SCL = 22;
const int PIN_LDR = 34;
const int PIN_TRIG = 25;
const int PIN_ECHO = 26;
const int PIN_PIR = 27;

const float LIGHT_DARK_MV = 100.0f;
const float LIGHT_BRIGHT_MV = 2800.0f;
const float SPEED_OF_SOUND_CM_PER_US = 0.0343f;  // at 20 degrees C
const uint32_t ECHO_TIMEOUT_US = 30000;

const uint32_t ENV_PERIOD_MS = 2000;
const uint32_t LIGHT_PERIOD_MS = 200;
const uint32_t DIST_PERIOD_MS = 100;
const uint32_t DISPLAY_PERIOD_MS = 250;
const uint32_t PIR_HOLD_MS = 5000;  // how long the display shows "motion"

struct Snapshot {
  EnvReading env;
  float lightPct = 0.0f;
  float distanceCm = NAN;
  uint32_t motionCount = 0;
  uint32_t lastMotionMs = 0;
  uint32_t distFailures = 0;
};

Snapshot shared;                       // written by sensorTask, read by others
SemaphoreHandle_t sharedMutex = nullptr;
QueueHandle_t pirQueue = nullptr;

Adafruit_SSD1306 display(128, 64, &Wire, -1);
EnvSensor envSensor;
bool displayOk = false;

// The ISR only sends a timestamp. IRAM_ATTR keeps it in internal RAM so it
// can run even while flash is busy.
void IRAM_ATTR isrPir() {
  uint32_t t = millis();
  BaseType_t woken = pdFALSE;
  xQueueSendFromISR(pirQueue, &t, &woken);
  if (woken) portYIELD_FROM_ISR();
}

float readDistanceCm() {
  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);
  uint32_t us = pulseIn(PIN_ECHO, HIGH, ECHO_TIMEOUT_US);
  if (us == 0) return NAN;
  float cm = us * SPEED_OF_SOUND_CM_PER_US / 2.0f;
  return (cm >= 2.0f && cm <= 400.0f) ? cm : NAN;
}

float readLightPct() {
  uint32_t sum = 0;
  for (uint8_t i = 0; i < 8; ++i) sum += analogReadMilliVolts(PIN_LDR);
  float mv = sum / 8.0f;
  return constrain((mv - LIGHT_DARK_MV) * 100.0f / (LIGHT_BRIGHT_MV - LIGHT_DARK_MV), 0.0f, 100.0f);
}

Snapshot takeSnapshot() {
  Snapshot copy;
  if (xSemaphoreTake(sharedMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    copy = shared;
    xSemaphoreGive(sharedMutex);
  }
  return copy;
}

void sensorTask(void*) {
  MedianFilter<5> distFilter;
  ExponentialFilter lightFilter(0.2f);
  uint32_t lastEnv = 0, lastLight = 0, lastDist = 0;

  for (;;) {
    uint32_t now = millis();

    // Work out new values first, then publish them under the mutex.
    EnvReading env;
    bool envTried = false;
    if ((uint32_t)(now - lastEnv) >= ENV_PERIOD_MS) {
      lastEnv = now;
      envTried = true;
      envSensor.read(env);  // env.valid is false when the read fails
    }
    float light = NAN;
    if ((uint32_t)(now - lastLight) >= LIGHT_PERIOD_MS) {
      lastLight = now;
      light = lightFilter.update(readLightPct());
    }
    float dist = NAN;
    bool distTried = false;
    if ((uint32_t)(now - lastDist) >= DIST_PERIOD_MS) {
      lastDist = now;
      distTried = true;
      float cm = readDistanceCm();
      if (!isnan(cm)) {
        distFilter.add(cm);
        dist = distFilter.median();
      }
    }
    uint32_t pirTime;
    uint32_t newMotion = 0;
    uint32_t lastMotion = 0;
    while (xQueueReceive(pirQueue, &pirTime, 0) == pdTRUE) {
      ++newMotion;
      lastMotion = pirTime;
    }

    if (xSemaphoreTake(sharedMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
      if (envTried) shared.env = env;
      if (!isnan(light)) shared.lightPct = light;
      if (distTried) {
        if (isnan(dist)) {
          ++shared.distFailures;
          if (shared.distFailures >= 10) shared.distanceCm = NAN;  // stale after 1 s of failures
        } else {
          shared.distFailures = 0;
          shared.distanceCm = dist;
        }
      }
      if (newMotion) {
        shared.motionCount += newMotion;
        shared.lastMotionMs = lastMotion;
      }
      xSemaphoreGive(sharedMutex);
    }
    vTaskDelay(pdMS_TO_TICKS(10));  // yields the CPU, never busy-waits
  }
}

void displayTask(void*) {
  TickType_t lastWake = xTaskGetTickCount();
  for (;;) {
    if (displayOk) {
      Snapshot s = takeSnapshot();
      uint32_t now = millis();
      display.clearDisplay();
      display.setTextColor(SSD1306_WHITE);
      display.setTextSize(1);
      display.setCursor(0, 0);
      display.print(s.env.valid ? "" : "BME280 no data");
      if (s.env.valid) {
        display.printf("T %.1fC  RH %.0f%%", s.env.tempC, s.env.humidity);
        display.setCursor(0, 12);
        display.printf("P %.1f hPa", s.env.pressureHpa);
        if (envSensor.isSimulated()) display.print(" SIM");
      }
      display.setCursor(0, 24);
      display.printf("Light %.0f%%", s.lightPct);
      display.drawRect(70, 24, 58, 8, SSD1306_WHITE);
      display.fillRect(72, 26, (int)(s.lightPct * 54.0f / 100.0f), 4, SSD1306_WHITE);
      display.setCursor(0, 38);
      if (isnan(s.distanceCm)) display.print("Dist  --");
      else display.printf("Dist %.1f cm", s.distanceCm);
      display.setCursor(0, 52);
      bool recent = s.lastMotionMs != 0 && (uint32_t)(now - s.lastMotionMs) < PIR_HOLD_MS;
      display.printf("Motion %s  n=%lu", recent ? "YES" : "no", (unsigned long)s.motionCount);
      display.display();
    }
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(DISPLAY_PERIOD_MS));  // fixed rate, no drift
  }
}

void setup() {
  Serial.begin(115200);
  Serial.println("01_Multi_Sensor_Dashboard_FreeRTOS");
  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_ECHO, INPUT);
  pinMode(PIN_PIR, INPUT);
  digitalWrite(PIN_TRIG, LOW);
  Wire.begin(PIN_SDA, PIN_SCL);
  analogSetAttenuation(ADC_11db);

  displayOk = display.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  if (!displayOk) Serial.println("SSD1306 not found at 0x3C, continuing with serial output only.");
  if (!envSensor.begin(USE_SIMULATED_DATA)) Serial.println("BME280 not found, environment values will be missing.");
  if (envSensor.isSimulated()) Serial.println("WARNING: simulated BME280 data");

  sharedMutex = xSemaphoreCreateMutex();
  pirQueue = xQueueCreate(16, sizeof(uint32_t));
  if (sharedMutex == nullptr || pirQueue == nullptr) {
    Serial.println("Out of memory creating RTOS objects. Halting.");
    while (true) delay(1000);
  }
  attachInterrupt(digitalPinToInterrupt(PIN_PIR), isrPir, RISING);

  // The Arduino loop() runs on core 1. The two worker tasks are pinned to
  // core 0 so they do not compete with it.
  xTaskCreatePinnedToCore(sensorTask, "sensor", 4096, nullptr, 2, nullptr, 0);
  xTaskCreatePinnedToCore(displayTask, "display", 4096, nullptr, 1, nullptr, 0);
}

void loop() {
  static uint32_t lastPrint = 0;
  uint32_t now = millis();
  if ((uint32_t)(now - lastPrint) >= 1000) {
    lastPrint = now;
    Snapshot s = takeSnapshot();
    Serial.printf("T=%.1f C RH=%.0f %% P=%.1f hPa light=%.0f %% dist=%.1f cm motion=%lu stack_free=%u\n",
                  s.env.tempC, s.env.humidity, s.env.pressureHpa, s.lightPct, s.distanceCm,
                  (unsigned long)s.motionCount, (unsigned)uxTaskGetStackHighWaterMark(nullptr));
  }
  vTaskDelay(pdMS_TO_TICKS(20));
}
