# 20 LCD Menu System (16x2 with keypad)

Status: implemented, hardware test pending. Board: Arduino Uno R3.

## 1. Overview

A menu on a 16x2 character LCD (I2C backpack) controlled with a 4x4 keypad. Items: live temperature from a TMP36 sensor, an alert limit entered with the keypad and saved in EEPROM, backlight on and off, and uptime. An LED lights when the temperature reaches the limit.

## 2. Objective

- Structure a user interface as data (a menu table) and screens.
- Take numeric input with validation.
- Persist settings safely.

## 3. Hardware components

| Qty | Part |
|---|---|
| 1 | Arduino Uno R3 |
| 1 | 16x2 LCD with PCF8574 I2C backpack |
| 1 | 4x4 matrix keypad |
| 1 | TMP36 temperature sensor |
| 1 | LED and 220 ohm resistor |

## 4. Wiring and pin configuration

| Part | Uno pin |
|---|---|
| LCD VCC / GND | 5V / GND |
| LCD SDA / SCL | A4 / A5 |
| Keypad rows R1 to R4 | D9, D8, D7, D6 |
| Keypad columns C1 to C4 | D5, D4, D3, D2 |
| TMP36 pin 1 / pin 3 | 5V / GND (flat face towards you) |
| TMP36 pin 2 (output) | A0 |
| Alert LED | D10 via 220 ohm |

The I2C backpack for a 5 V LCD is a 5 V device, which is fine for the Uno. Do not connect it directly to an ESP32 without level shifting.

## 5. Working principle

The HD44780 LCD controller normally needs 6 or more data and control lines. A PCF8574 I/O expander on the backpack converts them to two I2C wires. The `hd44780` library scans for the expander address and detects the wiring, so no address needs to be configured.

The TMP36 outputs 500 mV at 0 degrees C and 10 mV per degree, so `T = (V - 0.5) x 100`. The Uno ADC compares against its 5 V supply, so the result follows any supply error, which is typically the dominant error here. Accuracy is about 2 degrees C at best.

## 6. Software architecture

- `MENU[]` maps labels to actions, and `drawScreen()` renders by screen.
- `handleKey()` is a switch on the current screen: menu navigation with `A` and `B`, select with `#`, back with `*`.
- `printRow()` writes exactly 16 padded characters so old text is overwritten without `clear()`, which causes flicker.
- `Settings` (magic byte, limit, backlight, XOR checksum) is saved with `EEPROM.put()`.
- The limit is range-checked (0 to 125 degrees C, the TMP36 range). The alert has 1 degree of hysteresis.

## 7. Setup

1. Library Manager: "hd44780" (Bill Perry) and "Keypad".
2. Upload. The menu appears. `A` and `B` scroll, `#` selects.

## 8. Code explanation

- `dtostrf()` formats the float, since AVR `snprintf` does not support `%f`.
- Live screens update twice a second and static screens redraw only when needed.
- The only blocking call is an 800 ms error message for an out-of-range limit.

## 9. Testing and expected output

1. Power on: `> Temperature` on row 1. `B` moves to the next item.
2. Select Temperature: row 1 shows `Temp: 24.3 C` (value will vary) and row 2 shows the limit and `ok`.
3. Select Alert limit, type `2`, `5`, `#`. Select Temperature again. Warm the sensor with your fingers beyond 25 degrees and `ALERT` plus the LED should appear, and clear 1 degree below the limit.
4. Enter `200` as a limit. The message "Range 0 to 125" should appear and the old limit remain.
5. Reset the board. The limit and backlight setting must persist.

## 10. Limitations

- TMP36 accuracy depends on the supply voltage. A reference voltage would improve it.
- Only 16 characters per row, so menu text is short.
- EEPROM wear: a change of settings writes only changed bytes, but do not write in a loop.

## 11. Possible future improvements

- Use a rotary encoder with a push button.
- Add a Min/Max screen with `RunningStats`.
- Add scrolling for longer menus.

## Troubleshooting

- LCD init fails (LED blinks, code printed): wrong wiring or no I2C backpack. Run an I2C scanner.
- Blank but lit: contrast trimmer on the backpack needs adjusting.
