# What has and has not been verified

This file states plainly what checking was done on this repository, so the status labels in the main README can be trusted.

## Done

| Check | Method | Result |
|---|---|---|
| Syntax and type check of all 25 sketches | compiled with `g++ -fsyntax-only` against stand-in Arduino and library headers (kept outside the repository), with `-Wall -Wextra` | passed after fixes. The check was confirmed to catch an injected error. |
| Library API signatures | compared with the real library headers from GitHub: Adafruit BME280, SSD1306, RTClib, PubSubClient, Keypad, DHT, DallasTemperature, hd44780, and Arduino-ESP32 (WebServer, ESPmDNS, SD, Preferences, BLE in core 3.1.0 and 3.3.0) | the calls used exist with the signatures used |
| Morse timing | the sketch was run on a host with a simulated clock for the message `SOS` at 12 WPM | dot 100 ms, dash 300 ms, element gap 100 ms, letter gap 300 ms, as intended |
| Filter classes | host test with known values | moving average, median, standard deviation and exponential filter gave the expected results |
| Analysis script | run on a synthetic CSV with a known temperature slope and a truncated last row | the trend matched the injected slope and the bad row was skipped. This found and fixed one crash. |
| Include and header consistency | scripted check that every `#include "..."` exists in the sketch folder and every shared header copy equals `docs/shared/` | passed |
| Wiring and pin consistency | pins in each README table were compared with the constants in each sketch | done by reading, see the review notes in the main README |

## Not done

- No sketch has been compiled with the real Arduino toolchain, because the build environment could not download the board cores. The stand-in headers only prove that the code is internally consistent and that the library calls match the headers read. They do not reproduce every real overload or link-time problem.
- No sketch has been run on hardware. No sensor has been calibrated or compared against a reference.
- No performance, accuracy, range or power numbers are given in this repository because none were measured. Numbers quoted from datasheets are marked as such in the READMEs.
- Library versions are not pinned. Check each library's current release.

## Before relying on any project

1. Compile it in Arduino IDE 2.x with the board and core named in its README.
2. Build the circuit as in its wiring table and run the tests in its README.
3. Record results in a testing log (`testing_log_template.md`).
4. Change a project's status in the main README only after you have done step 2.
