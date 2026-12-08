# Troubleshooting

## Upload and toolchain

| Symptom | Likely cause and fix |
|---|---|
| ESP32: "Failed to connect to ESP32: Wrong boot mode" | hold the BOOT button while "Connecting..." appears, release when upload starts. Check the USB cable carries data. |
| Uno: "avrdude: stk500_getsync" | wrong port or board selected, or a clone needs the "ATmega328P (Old Bootloader)" option for Nano |
| "No such file: Debounce.h" (or Filters.h, EnvSensor.h) | each sketch folder contains its own copy of the shared headers. Open the .ino from its own folder and keep the headers next to it. |
| "secrets.h" not found | copy `secrets.example.h` to `secrets.h` in the same folder and edit it |
| Library not found | install by exact name in Library Manager. The project README lists them. |
| Compile errors only on ESP32 core 2.x | the sketches target core 3.x. Update the core in Boards Manager. |

## Serial output

| Symptom | Fix |
|---|---|
| Garbage characters | set the monitor to 115200 baud |
| Serial commands ignored | set the line ending to "Newline" for the sketches that read lines (Morse, SD logger) |
| ESP32 prints boot text then repeats | brown-out or crash. Check power, then read the exception message. |

## Sensors

| Symptom | Fix |
|---|---|
| I2C device not found | run an I2C scanner. Check SDA and SCL are not swapped, power is 3.3 V for 3.3 V parts, address (BME280 0x76 or 0x77, OLED 0x3C or 0x3D, MPU6050 0x68 or 0x69, DS3231 0x68). Two devices can not share one address. |
| BME280 and DS3231/MPU6050 conflict | DS3231 and MPU6050 both use 0x68, use the MPU6050 AD0 pin to select 0x69 |
| Analog value stuck at 0 or the maximum | wrong pin, floating or shorted wire, or the sensor is not powered |
| Analog values noisy | keep wires short, average samples, add 100 nF to GND at the input, and on the ESP32 use ADC1 pins only |
| ESP32 analog values wrong with Wi-Fi on | ADC2 pins do not work with Wi-Fi, move the sensor to ADC1 (GPIO32 to 39) |
| DHT22 returns nan | missing pull-up, wrong pin, reading faster than every 2 s |
| HC-SR04 never returns | TRIG and ECHO swapped, 5 V missing, or on an ESP32 the divider is wrong |
| Temperature reads high | sensor too close to the board, in sun, or running in continuous mode. Mount it away from heat. |

## Power

| Symptom | Fix |
|---|---|
| Board resets when a servo or buzzer moves | separate supply for the servo with common ground. Add a 100 uF capacitor. |
| ESP32 resets when Wi-Fi starts | weak USB supply or cable |
| Gas sensor readings unstable | needs warm-up and burn-in, see its README |

## Wi-Fi, MQTT, BLE

| Symptom | Fix |
|---|---|
| Wi-Fi never connects | ESP32 supports 2.4 GHz only. Check SSID and password. Avoid special characters in a test network name. |
| MQTT state -2 | broker unreachable. Check address, port, firewall, and that Mosquitto listens on the network interface. |
| MQTT state 5 | not authorised, check user and password |
| BLE device not shown | reset the board, make sure no other client is connected, and scan with nRF Connect |

## General debugging method

1. Check power and ground first.
2. Test the sensor alone with the smallest example from its library.
3. Print raw values before any conversion.
4. Change one thing at a time, and write down what you changed.
