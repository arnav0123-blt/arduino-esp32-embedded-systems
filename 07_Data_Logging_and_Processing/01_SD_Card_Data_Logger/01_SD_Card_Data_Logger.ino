/*
  01_SD_Card_Data_Logger
  Board: ESP32 DevKit V1 (ESP32-WROOM-32), Arduino-ESP32 core 3.x

  Logs timestamped BME280 and light readings to a CSV file on a microSD
  card. A DS3231 real-time clock supplies the time. Without an RTC the log
  uses seconds since boot and says so in the time_source column. The CSV can
  be analysed with analysis/analyze_log.py.

  Libraries: SD, SPI, FS (ESP32 core), Adafruit BME280 Library, RTClib (Adafruit).

  Wiring (see README), SPI on the default VSPI pins:
    microSD module  CS -> GPIO5, SCK -> GPIO18, MOSI -> GPIO23, MISO -> GPIO19,
                    VCC -> 5V (VIN) for modules with an onboard regulator and level
                    shifter, or 3V3 for bare 3.3 V modules, GND -> GND
    I2C (3.3 V):    BME280 and DS3231 share SDA -> GPIO21, SCL -> GPIO22
    LDR             3V3 -> LDR -> GPIO34 -> 10 kohm -> GND
    Status LED      GPIO2 (onboard): slow blink = logging, fast blink = SD problem

  Serial commands (115200 baud, line ending Newline):
    settime YYYY-MM-DD HH:MM:SS   set the DS3231 (use UTC or your local time, be consistent)
    status                        print card and RTC state
    dump                          print the current log file

  CSV columns:
    timestamp,time_source,uptime_s,temp_c,humidity_pct,pressure_hpa,light_pct,simulated
*/

#include <SD.h>
#include <SPI.h>
#include <Wire.h>
#include <RTClib.h>
#include "EnvSensor.h"
#include "Filters.h"

#ifndef USE_SIMULATED_DATA
#define USE_SIMULATED_DATA 0
#endif

const int PIN_SD_CS = 5;
const int PIN_SDA = 21;
const int PIN_SCL = 22;
const int PIN_LDR = 34;
const int PIN_LED = 2;

const float LIGHT_DARK_MV = 100.0f;   // placeholders, measure your own
const float LIGHT_BRIGHT_MV = 2800.0f;

const uint32_t LOG_INTERVAL_MS = 10000;
const uint32_t SD_RETRY_MS = 5000;
const uint32_t MIN_FREE_BYTES = 1024UL * 1024UL;  // stop logging with less than 1 MB free

EnvSensor env;
RTC_DS3231 rtc;

bool sdOk = false;
bool rtcOk = false;
bool rtcTimeTrusted = false;
char logPath[32] = "/log_uptime.csv";
uint32_t rowsWritten = 0;
uint32_t rowsDropped = 0;
uint32_t lastLogMs = 0;
uint32_t lastSdRetryMs = 0;
uint32_t lastLedMs = 0;
bool ledState = false;
char lineBuf[64];
uint8_t lineLen = 0;

bool mountSd() {
  SD.end();
  if (!SD.begin(PIN_SD_CS)) return false;
  return SD.cardType() != CARD_NONE;
}

// One file per day when the clock is trusted, one fixed file otherwise.
void chooseLogPath() {
  if (rtcTimeTrusted) {
    DateTime t = rtc.now();
    snprintf(logPath, sizeof(logPath), "/log_%04d%02d%02d.csv", t.year(), t.month(), t.day());
  } else {
    strncpy(logPath, "/log_uptime.csv", sizeof(logPath));
  }
}

bool ensureHeader() {
  if (SD.exists(logPath)) return true;
  File f = SD.open(logPath, FILE_WRITE);
  if (!f) return false;
  f.println("timestamp,time_source,uptime_s,temp_c,humidity_pct,pressure_hpa,light_pct,simulated");
  f.close();
  return true;
}

void formatTimestamp(char* out, size_t size, const char*& source) {
  if (rtcTimeTrusted) {
    DateTime t = rtc.now();
    snprintf(out, size, "%04d-%02d-%02dT%02d:%02d:%02d", t.year(), t.month(), t.day(), t.hour(),
             t.minute(), t.second());
    source = "rtc";
  } else {
    snprintf(out, size, "%lu", (unsigned long)(millis() / 1000UL));
    source = "uptime";
  }
}

float readLightPct() {
  uint32_t sum = 0;
  for (uint8_t i = 0; i < 16; ++i) sum += analogReadMilliVolts(PIN_LDR);
  float mv = sum / 16.0f;
  return constrain((mv - LIGHT_DARK_MV) * 100.0f / (LIGHT_BRIGHT_MV - LIGHT_DARK_MV), 0.0f, 100.0f);
}

bool enoughSpace() {
  uint64_t freeBytes = SD.totalBytes() - SD.usedBytes();
  return freeBytes >= MIN_FREE_BYTES;
}

bool appendRow() {
  EnvReading r;
  if (!env.read(r)) {
    Serial.println("BME280 read failed, row skipped");
    ++rowsDropped;
    return false;
  }
  if (rtcOk && !rtcTimeTrusted && !rtc.lostPower()) rtcTimeTrusted = true;
  chooseLogPath();
  if (!ensureHeader()) return false;

  char stamp[24];
  const char* source = "uptime";
  formatTimestamp(stamp, sizeof(stamp), source);

  File f = SD.open(logPath, FILE_APPEND);
  if (!f) return false;
  // printf-style writes keep a row in one piece, so a power cut loses at most the last row.
  size_t written = f.printf("%s,%s,%lu,%.2f,%.1f,%.2f,%.0f,%d\n", stamp, source,
                            (unsigned long)(millis() / 1000UL), r.tempC, r.humidity, r.pressureHpa,
                            readLightPct(), env.isSimulated() ? 1 : 0);
  f.close();  // close() flushes the data to the card
  if (written == 0) return false;
  ++rowsWritten;
  Serial.printf("Logged row %lu to %s: %s T=%.2f RH=%.1f P=%.2f\n", (unsigned long)rowsWritten, logPath,
                stamp, r.tempC, r.humidity, r.pressureHpa);
  return true;
}

void doLogging(uint32_t now) {
  if ((uint32_t)(now - lastLogMs) < LOG_INTERVAL_MS) return;
  lastLogMs = now;
  if (!sdOk) {
    ++rowsDropped;
    return;
  }
  if (!enoughSpace()) {
    Serial.println("SD card nearly full, logging stopped.");
    sdOk = false;
    return;
  }
  if (!appendRow()) {
    Serial.println("Write failed, card may have been removed. Will try to remount.");
    sdOk = false;
    ++rowsDropped;
  }
}

void maintainSd(uint32_t now) {
  if (sdOk || (uint32_t)(now - lastSdRetryMs) < SD_RETRY_MS) return;
  lastSdRetryMs = now;
  if (mountSd()) {
    sdOk = true;
    Serial.println("SD card mounted");
  }
}

void updateLed(uint32_t now) {
  uint32_t half = sdOk ? 1000 : 150;
  if ((uint32_t)(now - lastLedMs) >= half) {
    lastLedMs = now;
    ledState = !ledState;
    digitalWrite(PIN_LED, ledState);
  }
}

void printStatus() {
  Serial.printf("SD: %s", sdOk ? "ok" : "NOT available");
  if (sdOk) {
    Serial.printf("  size %.1f MB  used %.1f MB", SD.cardSize() / 1048576.0, SD.usedBytes() / 1048576.0);
  }
  Serial.printf("\nRTC: %s, time %s\n", rtcOk ? "found" : "NOT found", rtcTimeTrusted ? "trusted" : "NOT trusted (using uptime)");
  Serial.printf("Rows written %lu, dropped %lu, file %s\n", (unsigned long)rowsWritten,
                (unsigned long)rowsDropped, logPath);
}

void dumpLog() {
  File f = SD.open(logPath, FILE_READ);
  if (!f) {
    Serial.println("No log file yet.");
    return;
  }
  while (f.available()) Serial.write(f.read());
  f.close();
}

void handleCommand(const char* cmd) {
  int y, mo, d, h, mi, s;
  if (strcmp(cmd, "status") == 0) {
    printStatus();
  } else if (strcmp(cmd, "dump") == 0) {
    dumpLog();
  } else if (sscanf(cmd, "settime %d-%d-%d %d:%d:%d", &y, &mo, &d, &h, &mi, &s) == 6) {
    if (!rtcOk) {
      Serial.println("No RTC found, cannot set time.");
    } else if (y < 2024 || y > 2099 || mo < 1 || mo > 12 || d < 1 || d > 31 || h < 0 || h > 23 || mi < 0 || mi > 59 || s < 0 || s > 59) {
      Serial.println("Time out of range.");
    } else {
      rtc.adjust(DateTime(y, mo, d, h, mi, s));
      rtcTimeTrusted = true;
      Serial.println("RTC set.");
    }
  } else {
    Serial.println("Commands: status | dump | settime YYYY-MM-DD HH:MM:SS");
  }
}

void readSerial() {
  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      lineBuf[lineLen] = '\0';
      if (lineLen > 0) handleCommand(lineBuf);
      lineLen = 0;
    } else if (lineLen < sizeof(lineBuf) - 1) {
      lineBuf[lineLen++] = c;
    }
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED, OUTPUT);
  Wire.begin(PIN_SDA, PIN_SCL);
  analogSetAttenuation(ADC_11db);
  Serial.println("01_SD_Card_Data_Logger");

  if (!env.begin(USE_SIMULATED_DATA)) Serial.println("BME280 not found at 0x76 or 0x77. Rows will be skipped.");
  if (env.isSimulated()) Serial.println("WARNING: simulated BME280 data, logged with simulated=1");

  rtcOk = rtc.begin();
  if (!rtcOk) {
    Serial.println("DS3231 not found. Using uptime as the time stamp.");
  } else if (rtc.lostPower()) {
    Serial.println("RTC lost power, time is not valid. Use: settime YYYY-MM-DD HH:MM:SS");
  } else {
    rtcTimeTrusted = true;
  }

  sdOk = mountSd();
  Serial.println(sdOk ? "SD card mounted" : "SD card not found, will keep trying.");
  printStatus();
}

void loop() {
  uint32_t now = millis();
  readSerial();
  maintainSd(now);
  doLogging(now);
  updateLed(now);
}
