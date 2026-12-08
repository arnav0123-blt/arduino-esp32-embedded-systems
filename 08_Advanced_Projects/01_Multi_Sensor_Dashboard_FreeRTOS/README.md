# 21 Multi-Sensor Dashboard with FreeRTOS

Status: implemented, hardware test pending. Board: ESP32 DevKit V1 (core 3.x).

## 1. Overview

A BME280, an LDR, an HC-SR04 ultrasonic sensor and a PIR sensor are sampled at different rates and shown together on an SSD1306 OLED. The sketch is split into FreeRTOS tasks so the slow, blocking ultrasonic read does not delay the display.

## 2. Objective

- Use FreeRTOS tasks, a mutex and a queue, and know why each is needed.
- Move an interrupt event into a task safely.
- Work with a 5 V sensor on a 3.3 V board, using a voltage divider.

## 3. Hardware components

| Qty | Part |
|---|---|
| 1 | ESP32 DevKit V1 |
| 1 | SSD1306 128x64 I2C OLED |
| 1 | BME280 breakout |
| 1 | LDR and 10 kohm resistor |
| 1 | HC-SR04 ultrasonic sensor |
| 1 | HC-SR501 PIR sensor |
| 1 | 1 kohm and 2 kohm resistor (voltage divider for ECHO) |

## 4. Wiring and pin configuration

| Part | ESP32 pin | Notes |
|---|---|---|
| OLED and BME280 SDA | GPIO21 | shared I2C bus |
| OLED and BME280 SCL | GPIO22 | |
| LDR midpoint | GPIO34 | ADC1, input only |
| HC-SR04 TRIG | GPIO25 | 3.3 V output is above the sensor's input threshold |
| HC-SR04 ECHO | divider to GPIO26 | see below |
| PIR OUT | GPIO27 | PIR output is 3.3 V |
| HC-SR04 VCC, PIR VCC | VIN (5 V) | |
| OLED, BME280, LDR | 3V3 | |

```
HC-SR04 ECHO ---[1 kohm]---+---[2 kohm]--- GND
                           |
                        GPIO26
```

The ECHO output is 5 V. With the divider the pin sees 5 V x 2 / (1 + 2) = 3.33 V. ESP32 GPIO is not 5 V tolerant and could be damaged without it. TRIG needs only a 3.3 V high, which meets the HC-SR04 input threshold in practice, but you can check on your module.

## 5. Working principle

A real-time operating system divides CPU time among tasks. Each task runs its own loop and calls a delay function that yields the processor, so another task can run. The FreeRTOS scheduler on the ESP32 is pre-emptive and priority-based: a higher priority task that is ready always runs first.

Problems that appear when tasks share data:

| Problem | Tool used here |
|---|---|
| Two tasks write and read a struct at once, so a reader sees half-updated data | a mutex around the shared snapshot |
| An interrupt must hand an event to a task | a queue, filled with `xQueueSendFromISR()` |
| A task uses the whole CPU | `vTaskDelay()` and `vTaskDelayUntil()` so it sleeps between runs |

The display task uses `vTaskDelayUntil()` to refresh at a fixed 4 Hz, free of drift from the drawing time.

## 6. Software architecture

- `sensorTask` (priority 2, core 0) reads each sensor on its own period: BME280 every 2 s, light every 200 ms, distance every 100 ms. It drains the PIR queue, then publishes the results into `shared` while holding the mutex.
- `displayTask` (priority 1, core 0) copies the snapshot under the mutex, then draws without holding it.
- `loop()` (core 1) prints a serial line each second, including the free stack of the loop task.
- `isrPir()` runs in IRAM and only sends a timestamp to the queue.
- Distance goes through a 5-sample median filter. After 10 consecutive failed reads, the value is shown as missing instead of showing a stale number.

## 7. Setup

1. Libraries: "Adafruit SSD1306", "Adafruit GFX Library", "Adafruit BME280 Library".
2. Select ESP32 core 3.x, board "ESP32 Dev Module". Upload and open the Serial Monitor.
3. Without the BME280, set `USE_SIMULATED_DATA` to 1 at the top. The OLED then shows "SIM".

## 8. Code explanation

- Locks are kept short: work is done first, and only the copy is under the mutex.
- A task is never allowed to return from its function, so each runs an infinite loop.
- The speed of sound is fixed at 20 degrees C. The earlier ultrasonic project shows the temperature-corrected version.

## 9. Testing and expected output

Serial example (format only): `T=23.4 C RH=49 % P=1008.8 hPa light=62 % dist=35.2 cm motion=3 stack_free=2820`.

1. The OLED and serial values should agree.
2. Wave a hand in front of the PIR and check the motion count and "Motion YES" for 5 s.
3. Move an object toward the HC-SR04 and check the distance, comparing with a ruler.
4. Cover the HC-SR04 and check the distance shows `--` after about a second.
5. Watch `stack_free` for the loop task. If any task's stack gets close to zero, increase its size.

## 10. Limitations

- Uncalibrated sensors and relative light level.
- Ultrasonic distance ignores temperature and has a cone-shaped field of view.
- `pulseIn()` blocks its task for up to 30 ms. A fully interrupt-driven measurement would avoid that.
- No watchdog handling beyond the defaults.

## 11. Possible future improvements

- Measure echo time with the RMT peripheral or an input-capture interrupt.
- Add Wi-Fi and publish the same snapshot over MQTT using a third task.
- Use `uxTaskGetStackHighWaterMark()` for each task and tune stack sizes.

## Troubleshooting

- The ESP32 resets in a loop: a stack overflow, increase the task stack size.
- No distance reading: check the divider and that TRIG and ECHO are not swapped.
- OLED blank: see project 19 troubleshooting.
