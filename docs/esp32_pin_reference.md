# ESP32 DevKit V1 pin reference and pins used in this repository

Applies to the 30 or 38 pin ESP32-WROOM-32 DevKit boards. Always check the pinout printed for your exact board and the Espressif datasheet.

## Pins to avoid or treat with care

| GPIO | Issue |
|---|---|
| 6, 7, 8, 9, 10, 11 | connected to the on-module flash. Never use them. |
| 0, 2, 5, 12, 15 | strapping pins, sampled at reset to select boot mode. Do not pull them to the wrong level at boot. GPIO12 must be LOW at boot on most modules (selects flash voltage), and a pull-up on it can prevent boot. GPIO0 LOW at reset enters download mode. |
| 1, 3 | UART0 TX and RX, used by the USB serial and `Serial`. Avoid. |
| 34, 35, 36, 39 | input only, no internal pull-up or pull-down. Good for analog sensors. |
| 25, 26, 27, 32 to 39 and others | ADC pins. ADC1 is GPIO32 to 39. ADC2 (GPIO0, 2, 4, 12 to 15, 25 to 27) cannot be read while Wi-Fi is active. |
| 2 | wired to the onboard LED on most DevKit boards, which is convenient for output. |

Rule used in this repository: analog sensors use ADC1 pins (GPIO32 to GPIO39). Strapping pins are not used as inputs with external pull-ups. GPIO5 is used only as the SPI chip select, which idles HIGH.

## Default buses

| Bus | Pins |
|---|---|
| I2C (`Wire`) | SDA GPIO21, SCL GPIO22 |
| SPI (VSPI) | SCK GPIO18, MISO GPIO19, MOSI GPIO23, CS GPIO5 |
| UART0 | TX GPIO1, RX GPIO3 |

## Pin assignment per project

| Project | Pins |
|---|---|
| 16 Weather station | I2C 21/22, LDR 34, rain AO 35 |
| 17 Air quality | MQ-135 through divider to 32, button 27, LED 26 |
| 19 OLED dashboard | I2C 21/22, LDR 34, button 27 |
| 21 Multi-sensor dashboard | I2C 21/22, LDR 34, TRIG 25, ECHO 26 (divider), PIR 27 |
| 22 Wi-Fi server | I2C 21/22 |
| 23 BLE monitor | I2C 21/22, LED 2 |
| 24 MQTT monitor | I2C 21/22, LED 2 |
| 25 SD logger | SPI 18/19/23/5, I2C 21/22, LDR 34, LED 2 |

No pin is used by two functions inside one project.

## Wi-Fi and BLE together

Both radios share one antenna and the ESP32 time-shares them. Using both at the same time works but throughput suffers. This repository uses one at a time.

## Current

Keep GPIO current to a few milliamps for indicator LEDs, and use a transistor for anything larger. Consult the datasheet section on DC characteristics for the limits of your module.
