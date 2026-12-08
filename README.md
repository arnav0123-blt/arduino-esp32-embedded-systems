# Arduino and ESP32 Embedded Systems

A collection of 25 embedded systems projects for the Arduino Uno and the ESP32, ordered from basic digital I/O to multi-task, networked sensor nodes. Each project has working source code, a wiring table, an explanation of the electronics and the programming, a test procedure, and a list of limitations.

Status in one line: all code is written and has been syntax-checked on a host computer, but nothing has been run on hardware yet. Section 2 explains exactly what that means. Results, photographs and measurements will be added only after they exist.

## Contents

1. [Motivation](#1-motivation)
2. [Project status and verification](#2-project-status-and-verification)
3. [Repository navigation](#3-repository-navigation)
4. [Hardware and software requirements](#4-hardware-and-software-requirements)
5. [Difficulty levels](#5-difficulty-levels)
6. [Project index](#6-project-index)
7. [Technologies and protocols](#7-technologies-and-protocols)
8. [Skills developed](#8-skills-developed)
9. [Design rules used in the code](#9-design-rules-used-in-the-code)
10. [Progress checklist](#10-progress-checklist)
11. [Roadmap](#11-roadmap)
12. [License](#12-license)

## 1. Motivation

Embedded systems sit where software meets physical measurement. A temperature reading is not a number the computer already has. It is a voltage from a sensor, converted by an ADC with limited resolution and noise, corrected by calibration, and filtered in code. Every project here is built to expose one or more of those steps instead of hiding them behind a library call.

The projects were chosen to teach something specific each time: how an interrupt differs from polling, why `delay()` makes a program unresponsive, why a gas sensor gives a relative number and not a concentration, what a 5 V sensor does to a 3.3 V input. Where a library is used, the README says why and what it does underneath.

<!-- Add a short paragraph in your own words here: what first interested you in embedded systems, and what you learned or want to investigate. -->

## 2. Project status and verification

Status labels used in this repository:

| Label | Meaning |
|---|---|
| Implemented | complete source code and README exist and the code has passed the checks listed below. It has not yet been run on hardware. |
| Built and tested | the circuit was built, the README test procedure was run and the results are recorded in a testing log. No project has this status yet. |
| Planned | listed in the roadmap, no code yet |

No project is simulated in an online simulator. There are no photographs, measurement results or performance figures in this repository because none have been produced. Numbers that appear in READMEs are either design choices (for example a 10 s logging interval) or values quoted from datasheets and standards, and the text says which.

What was checked, and what was not, is set out in [docs/verification.md](docs/verification.md). In short:

- All 25 sketches pass a C++ syntax and type check against stand-in Arduino headers.
- The library calls were compared with the real headers of the libraries (Adafruit BME280, SSD1306, RTClib, PubSubClient, Keypad, DHT, DallasTemperature, hd44780 and the ESP32 core WebServer, SD, Preferences and BLE).
- Morse timing, the filter classes and the log analysis script were run on a host and behaved as intended.
- No sketch has been compiled with the real board toolchain, because the build environment could not download the board packages. Compile each project once in the Arduino IDE before using it, and report anything that fails.

Safety note for projects 17 and 18: they are educational prototypes. They are not calibrated gas analysers or certified fire alarms.

## 3. Repository navigation

```
arduino-esp32-embedded-systems/
  01_Basics/                      LED, timing, interrupts, state machines, PWM
  02_Sensors/                     single-sensor projects, mostly Arduino Uno
  03_Environmental_Monitoring/    weather station and air quality (ESP32)
  04_Safety_and_Security/         keypad lock, motion alarm, smoke and heat alert
  05_Display_and_Interfaces/      OLED dashboard and LCD menu
  06_Wireless_Communication/      Wi-Fi web server, BLE, MQTT (ESP32)
  07_Data_Logging_and_Processing/ SD card logger and Python analysis
  08_Advanced_Projects/           FreeRTOS multi-sensor dashboard
  docs/                           electronics notes, pin reference, troubleshooting
  scripts/                        helper scripts
```

Each project folder holds the sketch (`.ino`), its README, and any headers the sketch needs. The shared headers in `docs/shared/` are copied into each sketch folder because the Arduino build only sees files inside the sketch folder. `scripts/sync_shared.sh` keeps the copies in step.

Documents in `docs/`:

| File | Content |
|---|---|
| [electronics_notes.md](docs/electronics_notes.md) | logic levels, voltage dividers, level shifting, LED resistors, pull-ups, ADC notes |
| [esp32_pin_reference.md](docs/esp32_pin_reference.md) | safe and unsafe ESP32 pins, buses, and pins used per project |
| [libraries.md](docs/libraries.md) | libraries and board cores needed by each project |
| [troubleshooting.md](docs/troubleshooting.md) | common problems and fixes |
| [testing_log_template.md](docs/testing_log_template.md) | template for recording real test results |
| [verification.md](docs/verification.md) | what was checked and what was not |

## 4. Hardware and software requirements

Hardware

| Item | Used by |
|---|---|
| Arduino Uno R3 (or compatible) | projects 1 to 15, 18, 20 and others marked Uno |
| ESP32 DevKit V1 (ESP32-WROOM-32) | projects 16, 17, 19, 21 to 25 |
| Breadboard, jumper wires, resistors, LEDs, buttons | all |
| Sensors and modules | see each project's component table |
| USB cable that carries data | all |

Software

| Item | Notes |
|---|---|
| Arduino IDE 2.x | or arduino-cli |
| Arduino AVR Boards core | included with the IDE |
| esp32 core by Espressif, version 3.x | Boards Manager |
| Libraries | see [docs/libraries.md](docs/libraries.md) |
| Python 3 | only for the log analysis script. matplotlib is optional. |
| MQTT broker such as Mosquitto | only for project 24 |

## 5. Difficulty levels

| Level | Meaning | Projects |
|---|---|---|
| 1 Fundamentals | one concept, no libraries or one simple library | 1, 2, 3, 5, 6, 7, 9 |
| 2 Intermediate | sensor with calibration or a state machine, one or two libraries | 4, 8, 10, 11, 12, 13, 15, 19, 20 |
| 3 Advanced | several subsystems, protocol work, or careful data handling | 14, 16, 17, 18, 22, 23, 24, 25 |
| 4 Systems | concurrency and real-time design | 21 |

## 6. Project index

Every project is Implemented (see section 2) unless noted. Components are the main parts only. Folder links open the project README.

### Fundamentals

| # | Project | Board | Main components | Concepts |
|---|---|---|---|---|
| 1 | [LED Blink](01_Basics/01_LED_Blink) | Uno | 2 LEDs, button | `millis()` timing, table-driven patterns, debouncing, wrap-safe time arithmetic |
| 2 | [LED Binary Counter](01_Basics/02_LED_Binary_Counter) | Uno | 4 LEDs, 2 buttons | binary numbers, bit masks, external interrupts, `volatile` |
| 3 | [Morse Code Communicator](01_Basics/03_Morse_Code_Communicator) | Uno | LED, buzzer | lookup tables, serial parsing, timing state machine, PARIS timing |
| 4 | [Keypad Security System](04_Safety_and_Security/01_Keypad_Security_System) | Uno | 4x4 keypad, servo, LEDs | matrix scanning, state machine, lockout policy, EEPROM, constant-time compare |
| 5 | [Traffic Light Controller](01_Basics/04_Traffic_Light_Controller) | Uno | 5 LEDs, button | table-driven finite state machine, output conflict monitor, fail-safe |
| 6 | [PWM LED Controller](01_Basics/05_PWM_LED_Controller) | Uno | RGB LED, 3 potentiometers | ADC, PWM, gamma correction, exponential filter |

### Sensors

| # | Project | Board | Main components | Concepts |
|---|---|---|---|---|
| 7 | [Ultrasonic Distance Meter](02_Sensors/01_Ultrasonic_Distance_Meter) | Uno | HC-SR04, buzzer | time of flight, speed of sound, median filter, hysteresis |
| 8 | [Temperature and Humidity Monitor](02_Sensors/02_Temperature_Humidity_Monitor) | Uno | DHT22 | single-wire protocol, data validation, running statistics, dew point |
| 9 | [Light Intensity Monitor](02_Sensors/03_Light_Intensity_Monitor) | Uno | LDR, LED | voltage divider, calibration, Schmitt trigger, PWM fade |
| 10 | [Motion Detection System](04_Safety_and_Security/02_Motion_Detection_System) | Uno | HC-SR501 PIR, buzzer | interrupts, alarm state machine, exit delay, ring-buffer log |
| 11 | [Sound Level Monitor](02_Sensors/04_Sound_Level_Monitor) | Uno | analog microphone | DC removal, RMS, noise floor, decibels, sampling limits |
| 12 | [Soil Moisture Monitor](02_Sensors/05_Soil_Moisture_Monitor) | Uno | capacitive soil sensor | two-point calibration, EEPROM with checksum, hysteresis |
| 13 | [Rain Detection System](02_Sensors/06_Rain_Detection_System) | Uno | rain plate and LM393 | power gating, event detection with confirmation delays, ring buffer |
| 14 | [Accelerometer and Gyroscope](02_Sensors/07_Accelerometer_Gyroscope) | Uno | MPU6050 | I2C register access, burst reads, complementary filter, gyro bias |
| 15 | [Infrared Obstacle Detection](02_Sensors/08_Infrared_Obstacle_Detection) | Uno | 2 IR obstacle sensors | sequence detection, bidirectional counting, abnormal-case handling |

### Environmental monitoring and safety

| # | Project | Board | Main components | Concepts |
|---|---|---|---|---|
| 16 | [Weather Monitoring Station](03_Environmental_Monitoring/01_Weather_Monitoring_Station) | ESP32 | BME280, LDR, rain plate | ESP32 ADC calibration, least-squares trend, sea-level pressure |
| 17 | [Air Quality Monitor](03_Environmental_Monitoring/02_Air_Quality_Monitor) | ESP32 | MQ-135, divider | metal-oxide sensors, baseline calibration, relative versus absolute readings, flash storage |
| 18 | [Smoke and Heat Alert System](04_Safety_and_Security/03_Smoke_and_Heat_Alert_System) | Uno | MQ-2, DS18B20 | sensor fusion, rate of rise, latching alarm, non-blocking 1-Wire |

### Displays and interfaces

| # | Project | Board | Main components | Concepts |
|---|---|---|---|---|
| 19 | [OLED Dashboard](05_Display_and_Interfaces/01_OLED_Dashboard) | ESP32 | SSD1306, BME280, LDR | shared I2C bus, frame buffer, auto-scaling graph |
| 20 | [LCD Menu System](05_Display_and_Interfaces/02_LCD_Menu_System) | Uno | 16x2 I2C LCD, keypad, TMP36 | table-driven menus, numeric input validation, persistent settings |
| 21 | [Multi-Sensor Dashboard (FreeRTOS)](08_Advanced_Projects/01_Multi_Sensor_Dashboard_FreeRTOS) | ESP32 | BME280, LDR, HC-SR04, PIR, OLED | tasks, mutex, queue from ISR, voltage divider for 5 V echo |

### Wireless communication and data

| # | Project | Board | Main components | Concepts |
|---|---|---|---|---|
| 22 | [Wi-Fi Weather Server](06_Wireless_Communication/01_WiFi_Weather_Server) | ESP32 | BME280 | HTTP, JSON API, mDNS, non-blocking reconnect |
| 23 | [Bluetooth Sensor Monitor](06_Wireless_Communication/02_Bluetooth_Sensor_Monitor) | ESP32 | BME280 | BLE GATT, standard Environmental Sensing UUIDs, notifications |
| 24 | [MQTT IoT Monitor](06_Wireless_Communication/03_MQTT_IoT_Monitor) | ESP32 | BME280, MQTT broker | publish/subscribe, retained messages, last will, command validation, back-off |
| 25 | [SD Card Data Logger](07_Data_Logging_and_Processing/01_SD_Card_Data_Logger) | ESP32 | microSD, DS3231, BME280, LDR | SPI, FAT files, RTC timestamps, CSV, Python analysis with trend and outliers |

## 7. Technologies and protocols

| Area | Where it appears |
|---|---|
| GPIO configuration, pull-ups | all projects |
| ADC | 6, 9, 11, 12, 13, 16, 17, 18, 20 |
| PWM | 6, 9 and the servo in 4 |
| I2C | 14, 16, 19, 20, 21, 22 to 25 |
| SPI | 25 |
| UART | all (serial monitor), 3 and 25 (commands) |
| 1-Wire and single-wire sensors | 8, 18 |
| Interrupts | 2, 10, 21 |
| Timers and non-blocking code | all |
| Finite state machines | 3, 4, 5, 7, 10, 13, 15, 17, 18 |
| Calibration | 9, 12, 14, 17, 25 and the notes in each sensor README |
| Moving average, median, exponential filter | `docs/shared/Filters.h`, used in 5, 7, 8, 9, 11 and others |
| Data structures | ring buffers (10, 13, 16, 19, 22), structs and tables (1, 5, 20) |
| FreeRTOS | 21 |
| Wi-Fi, HTTP | 22 |
| Bluetooth Low Energy | 23 |
| MQTT | 24 |
| Data logging and statistics | 8, 25 |
| Persistent storage | EEPROM (4, 12, 20), Preferences (17), SD (25) |

Project 15 reads its sensors by polling with debouncing, not interrupts.

## 8. Skills developed

- Reading datasheets to find voltage levels, timing and limits, and designing around them.
- Choosing between polling, interrupts and tasks, and justifying the choice.
- Writing non-blocking firmware so one slow operation does not stall everything.
- Validating sensor data, handling missing sensors, and degrading gracefully.
- Calibrating a sensor against a reference, and stating what an uncalibrated reading means.
- Using filters to trade noise against response time.
- Protecting a 3.3 V system from 5 V signals.
- Designing communication with Wi-Fi, BLE and MQTT, including what is not secured.
- Logging data reliably and analysing it.
- Documenting a project well enough for someone else to build and test it.

## 9. Design rules used in the code

- Functions for each job. `setup()` and `loop()` only coordinate.
- Timing with `millis()` using unsigned subtraction, so it survives the 49 day wrap. `delay()` is used only where noted in a README.
- No dynamic memory in the Uno sketches. Buffers have fixed sizes.
- Every sensor reading is range checked. A failed read is reported and never shown as a value.
- Test data is never mixed with real data. Simulation mode is labelled on every output.
- Credentials live in `secrets.h`, which is ignored by Git. Examples are provided as `secrets.example.h`.

## 10. Progress checklist

Update this table only when you have actually done the step. A step is done when the result is recorded in a testing log.

| Step | Status |
|---|---|
| Repository structure | done |
| Source code for 25 projects | done |
| README for every project | done |
| Host syntax check of every sketch | done |
| Library API comparison with real headers | done |
| Compile every sketch with the real Arduino toolchain | not done |
| Build circuits | not done |
| Run README test procedures and record results | not done |
| Add photographs and measured results | not done |
| Compare sensors against reference instruments | not done |
| Draw schematics (KiCad or Fritzing) | not done |

Circuit information in this version is given as pin tables with some text diagrams. Proper schematics are on the roadmap.

## 11. Roadmap

Planned, not started:

- Compile checks in continuous integration with arduino-cli.
- Schematics for every project, exported as images.
- Calibration experiments: BME280 against a reference thermometer, LDR curve against a lux meter, ultrasonic range error at several distances, with the data and method published.
- Combine the weather station with the SD logger and MQTT in one node, with deep sleep for battery operation.
- TLS for MQTT, and authenticated, encrypted BLE.
- A CO2 measurement with an NDIR sensor (for example SCD40) for comparison with project 17.
- A tipping-bucket rain gauge and anemometer for project 16.
- An ESP32 audio project with an I2S microphone and an FFT.

## 12. License

MIT License, see [LICENSE](LICENSE).
