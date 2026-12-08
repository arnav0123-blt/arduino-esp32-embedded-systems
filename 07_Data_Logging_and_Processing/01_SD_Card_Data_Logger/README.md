# 25 SD Card Data Logger

Status: implemented, hardware test pending. The analysis script was tested on synthetic data only. Board: ESP32 DevKit V1 (core 3.x).

## 1. Overview

Temperature, humidity, pressure and relative light level are written to a CSV file on a microSD card every 10 seconds. A DS3231 real-time clock supplies the timestamps. A Python script reads the CSV and reports statistics, trends and outliers.

## 2. Objective

- Use SPI to talk to an SD card and understand the file system layer.
- Log reliably, with a header, one row per write, and recovery after card removal.
- Analyse the logged data with basic statistics.

## 3. Hardware components

| Qty | Part |
|---|---|
| 1 | ESP32 DevKit V1 |
| 1 | microSD card module (SPI) and FAT32 formatted card (32 GB or less is easiest) |
| 1 | DS3231 RTC module with a CR2032 cell |
| 1 | BME280 breakout |
| 1 | LDR and 10 kohm resistor |

## 4. Wiring and pin configuration

| SD module | ESP32 | Notes |
|---|---|---|
| CS | GPIO5 | |
| SCK | GPIO18 | VSPI clock |
| MOSI | GPIO23 | |
| MISO | GPIO19 | |
| VCC | VIN (5 V) | for modules with an onboard regulator and level shifter, otherwise 3V3 |
| GND | GND | |

| Part | ESP32 |
|---|---|
| BME280 and DS3231 SDA / SCL | GPIO21 / GPIO22 (shared bus) |
| BME280, DS3231 VCC | 3V3 |
| LDR midpoint | GPIO34 (ADC1, input only) |

Voltage check: SD cards work at 3.3 V logic. The common blue SD module has an AMS1117 regulator and a level shifter, so it takes 5 V on VCC and gives the card 3.3 V, and its MISO output is already 3.3 V. Modules without a level shifter must be powered at 3.3 V. If you are not sure, measure the voltage on MISO. Never feed 5 V logic into ESP32 pins. DS3231 modules are fine at 3.3 V (some have a charging circuit for a rechargeable cell and then must not hold a CR2032, so check yours). GPIO5 is a boot strapping pin, but it is held high at boot and is the standard VSPI chip select, so SD modules work on it.

The DS3231 and BME280 must have different I2C addresses (DS3231 is 0x68, BME280 0x76 or 0x77) and the DS3231 breakout may carry an EEPROM at 0x57, which is fine.

## 5. Working principle

SPI uses four wires: a clock, data out (MOSI), data in (MISO), and a chip select that picks the device. Unlike I2C there are no addresses, and speeds are much higher. An SD card in SPI mode speaks a simple command set, and the library mounts the FAT file system on top of it.

Writes are buffered in RAM and only reach the card on `flush()` or `close()`. The sketch opens the file, writes one complete row with a single `printf`, and closes it, so a power loss can damage at most the last row. The cost is slower writing (tens of ms), which is fine at one row per 10 s. Opening and closing every time also makes it safe to remove the card between rows.

The DS3231 is a temperature-compensated RTC with an accuracy of about 2 ppm (roughly one minute a year). It keeps time while the board is off, using the coin cell.

## 6. Software architecture

- `mountSd()`, `maintainSd()` retry mounting every 5 s if the card is missing, so removing and inserting works.
- `appendRow()` creates the file name from the date (one file per day) and writes the header when the file is new.
- Timestamps use the RTC. If the RTC is missing or lost power, rows use uptime seconds and `time_source` says `uptime`, so a bad clock cannot pass for real time.
- `enoughSpace()` stops logging when less than 1 MB is free.
- Serial commands: `status`, `dump`, and `settime YYYY-MM-DD HH:MM:SS` (range checked).
- The LED blinks slowly when logging works and quickly when the SD card is unavailable.

CSV columns: `timestamp,time_source,uptime_s,temp_c,humidity_pct,pressure_hpa,light_pct,simulated`.

## 7. Setup

1. Library Manager: "Adafruit BME280 Library" and "RTClib" (Adafruit). SD, SPI and FS come with the ESP32 core.
2. Format the card as FAT32 and insert it.
3. Upload. If the RTC reports lost power, send `settime 2026-12-08 11:30:00` in the Serial Monitor (line ending Newline).
4. Let it run, then remove the card and copy the CSV to a computer.
5. Analyse: `python3 analysis/analyze_log.py log_20261208.csv --plot` (the plot needs matplotlib, the statistics need only Python 3).

## 8. Code explanation

- Data with `simulated=1` is excluded by the script unless you pass `--include-simulated`, so test rows cannot pollute real analysis.
- The script's trend is a least-squares slope in units per hour. Outliers are points more than 3 scaled median absolute deviations from the median, which is robust to the outliers themselves.
- A truncated last row (power cut during a write) is skipped with a message.

## 9. Testing and expected output

First lines of a log (format only):

```
timestamp,time_source,uptime_s,temp_c,humidity_pct,pressure_hpa,light_pct,simulated
2026-12-08T11:30:10,rtc,10,23.41,49.2,1008.77,62,0
```

1. Check the file appears and rows are added every 10 s.
2. Remove the card while running. The LED should blink fast and the monitor should show write failures. Reinsert and check logging resumes.
3. Pull the power and check the file is not corrupted (at most the last row is incomplete).
4. Run the script on the CSV and check the row count equals the number of seconds divided by 10.
5. Run the script on a file with a bad row and check it is skipped.

The analysis script was verified on a synthetic file (not sensor data) with a known slope of 3.6 degrees C per hour. The reported trend matched the injected value.

## 10. Limitations

- No wear levelling beyond what the card does itself, and cheap cards can fail with frequent opens.
- Timestamps are in whatever time zone you set the RTC to. No daylight saving handling.
- SD cards corrupt if power is lost during a write. One row per write limits but does not remove that risk.

## 11. Possible future improvements

- Buffer several rows in RAM and write in blocks to reduce wear.
- Add a deep sleep schedule for battery operation.
- Add file rotation by size, and upload to a server when Wi-Fi is available.

## Troubleshooting

- `SD card not found`: check wiring, FAT32 format, and that the module's power is right. Try a different card.
- `RTC lost power`: replace the coin cell and set the time again.
- Header repeated mid-file: should not happen. The header is written only when the file does not exist.
