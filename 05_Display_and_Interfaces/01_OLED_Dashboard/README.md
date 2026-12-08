# 19 OLED Dashboard (SSD1306)

Status: implemented, hardware test pending. Board: ESP32 DevKit V1 (core 3.x).

## 1. Overview

Three pages on a 128x64 SSD1306 OLED: an overview of BME280 values, a light level with a bar, and a graph of the last 64 temperature samples. Pages rotate every 4 s. A button changes page by hand and pauses rotation for 15 s.

## 2. Objective

- Share one I2C bus between two devices with different addresses.
- Draw text and graphics into a frame buffer and push it to the display.
- Scale a graph automatically and handle missing data on screen.

## 3. Hardware components

| Qty | Part |
|---|---|
| 1 | ESP32 DevKit V1 |
| 1 | SSD1306 128x64 I2C OLED (3.3 V) |
| 1 | BME280 breakout |
| 1 | LDR and 10 kohm resistor |
| 1 | Push button |

## 4. Wiring and pin configuration

| Part | ESP32 pin |
|---|---|
| OLED and BME280 SDA | GPIO21 |
| OLED and BME280 SCL | GPIO22 |
| OLED and BME280 VCC / GND | 3V3 / GND |
| LDR divider midpoint | GPIO34 (ADC1, input only) |
| Button | GPIO27 to GND |

I2C addresses: OLED 0x3C (some boards use 0x3D), BME280 0x76 or 0x77. They differ, so both can share the two wires. Most breakout boards carry pull-up resistors, and two boards in parallel make the pull-up stronger, which is fine at this bus length.

## 5. Working principle

The SSD1306 is a controller for an OLED panel. The library keeps a 1 KB frame buffer (128 x 64 bits) in RAM, draws into it, and `display()` sends the whole buffer over I2C. OLED pixels emit their own light, so no backlight is needed, but static images can leave burn-in on long runs, which page rotation reduces.

I2C is a shared bus with open-drain lines pulled up by resistors. Each device has an address. Standard speed is 100 kHz, and the default of 400 kHz is common for displays.

## 6. Software architecture

- `sampleSensors()` every 2 s reads the BME280 (through `EnvSensor`) and the filtered light.
- `storeHistory()` every 5 s writes into a 64-entry ring buffer.
- `draw()` every 250 ms draws the current page. Drawing is separate from sampling, so the display refresh rate is independent of sensor timing.
- `drawHistory()` finds min and max and scales to the plot area, with a minimum 1 degree span so noise does not fill the graph.
- If the display or sensor is not found, the sketch says so and keeps running.

## 7. Setup

1. Library Manager: "Adafruit SSD1306", "Adafruit GFX Library", "Adafruit BME280 Library".
2. Set `OLED_ADDR` to 0x3D if the display is not found at 0x3C.
3. Without the BME280 define `USE_SIMULATED_DATA` as 1 at the top of the sketch. The display shows "SIMULATED".

## 8. Code explanation

- `display.begin(SSD1306_SWITCHCAPVCC, 0x3C)` powers the display charge pump from 3.3 V.
- Manual page changes set `manualUntilMs`, and the auto-rotate test uses a signed time difference so it still works after `millis()` wraps.
- Light is read in millivolts with `analogReadMilliVolts()`, which uses the ESP32's factory calibration.

## 9. Testing and expected output

1. The overview page should show temperature, humidity and pressure that match the serial output.
2. Cover the LDR and check the light bar drops.
3. Wait a minute with a hand warming the sensor and check the history graph moves.
4. Press the button and check the page changes and stays for 15 s.
5. Unplug the BME280. The overview shows "BME280 no data" instead of old numbers.

## 10. Limitations

- Light shown is relative, not lux. Temperature is not calibrated.
- An Arduino Uno can only drive a 128x32 version because of RAM, so this sketch targets the ESP32.
- The 4 Hz redraw sends 1 KB each time, which is about 20 to 25 ms at 400 kHz, acceptable here.

## 11. Possible future improvements

- Redraw only on change, or on a timer interrupt, to reduce I2C traffic.
- Add a night mode that dims the display with an LDR.
- Use SPI display for faster redraw.

## Troubleshooting

- Blank display: wrong address or SDA and SCL swapped.
- Garbled output: two devices at the same address, or too long wires.
