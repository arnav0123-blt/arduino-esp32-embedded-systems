# Libraries and board cores

Install libraries through Arduino IDE Library Manager (Sketch, Include Library, Manage Libraries). Versions are not pinned here, so note the versions you use in your testing log.

## Board cores

| Board | Core | Where |
|---|---|---|
| Arduino Uno R3 | Arduino AVR Boards | included with the IDE |
| ESP32 DevKit V1 | "esp32" by Espressif Systems, version 3.x | Boards Manager. Add Espressif's package index URL in Preferences if the IDE does not list it. Select "ESP32 Dev Module". |

## Libraries by project

| Project | Libraries |
|---|---|
| 1 to 3, 5, 6, 9 to 15 | none beyond the core (Wire, EEPROM) |
| 4 Keypad lock | Keypad (Mark Stanley, Alexander Brevig), Servo, EEPROM |
| 7 Ultrasonic | none |
| 8 DHT22 | DHT sensor library (Adafruit), Adafruit Unified Sensor |
| 16, 19, 21, 22, 23, 24, 25 | Adafruit BME280 Library (installs Adafruit BusIO and Adafruit Unified Sensor) |
| 17 Air quality | Preferences (ESP32 core) |
| 18 Smoke and heat | OneWire (Paul Stoffregen), DallasTemperature (Miles Burton) |
| 19, 21 | Adafruit SSD1306, Adafruit GFX Library |
| 20 LCD menu | hd44780 (Bill Perry), Keypad |
| 22 Wi-Fi server | WiFi, WebServer, ESPmDNS (ESP32 core) |
| 23 BLE | BLEDevice and related (ESP32 core) |
| 24 MQTT | PubSubClient (Nick O'Leary) |
| 25 SD logger | SD, SPI, FS (ESP32 core), RTClib (Adafruit) |

## Shared headers

Arduino compiles only the files in a sketch folder, so shared code is copied into each sketch. The canonical copies are in `docs/shared/`.

| File | Content |
|---|---|
| `Filters.h` | MovingAverage, MedianFilter, ExponentialFilter, RunningStats |
| `Debounce.h` | polled input debouncer |
| `EnvSensor.h` | BME280 wrapper with plausibility checks and a labelled simulation mode |

To change one, edit the canonical copy and run `scripts/sync_shared.sh`, which copies it to every sketch that uses it.
