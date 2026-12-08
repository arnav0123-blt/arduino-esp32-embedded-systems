# 07 Ultrasonic Distance Meter (HC-SR04)

Status: implemented, hardware test pending. Board: Arduino Uno R3.

## 1. Overview

An HC-SR04 measures distance by timing an ultrasonic echo. The sketch filters out bad echoes with a median filter, classifies the distance as clear, warning or danger, and sounds a buzzer whose beep rate increases as an object comes closer.

## 2. Objective

- Turn a time measurement into a physical distance and understand each term in the formula.
- Reject spikes with a median filter.
- Use hysteresis so an alert does not chatter at a threshold.

## 3. Hardware components

| Qty | Part |
|---|---|
| 1 | Arduino Uno R3 |
| 1 | HC-SR04 ultrasonic module |
| 1 | Active buzzer (5 V) |
| 1 | LED and 220 ohm resistor |
| 1 | Breadboard and wires |

## 4. Wiring and pin configuration

| HC-SR04 pin | Uno pin |
|---|---|
| VCC | 5V |
| TRIG | D9 |
| ECHO | D10 |
| GND | GND |

| Output | Uno pin |
|---|---|
| Buzzer + | D8 (buzzer - to GND) |
| Alert LED | D7 via 220 ohm (cathode to GND) |

The HC-SR04 is a 5 V device and its ECHO output is 5 V. That is fine for an Uno. If this project is moved to an ESP32 (3.3 V GPIO, not 5 V tolerant), ECHO must go through a voltage divider, for example 1 kohm from ECHO to the GPIO and 2 kohm from the GPIO to GND, which gives 5 V x 2/3 = 3.3 V. See `docs/electronics_notes.md`.

## 5. Working principle

The module sends a burst of 40 kHz sound when TRIG receives a 10 microsecond pulse. ECHO then goes HIGH for as long as the sound takes to go out, reflect and return. Distance is half of speed times time:

```
distance = speed_of_sound x echo_time / 2
speed_of_sound = 331.3 + 0.606 x T   (m/s, T in degrees C, dry air)
```

At 20 degrees C the speed is about 343.4 m/s, which is 0.0343 cm per microsecond. A 1 ms echo therefore means 17.2 cm. Ignoring a 10 degree temperature error causes about 1.7 percent error in distance, which matters at longer range, so `AIR_TEMP_C` is a constant that can be set (or fed from a temperature sensor).

Soft or angled surfaces reflect poorly. Narrow objects can be missed because the beam is a cone of about 15 degrees.

## 6. Software architecture

- `measureOnceCm()` triggers the sensor and returns a distance or `NAN`.
- `MedianFilter<5>` (from `Filters.h`) keeps the last five readings and returns the middle one. A single wrong echo is discarded instead of averaged in.
- `updateZone()` is a three-state machine with hysteresis.
- `updateAlert()` turns the buzzer on and off using `millis()`.
- `takeMeasurement()` runs every 60 ms, which the datasheet recommends as a minimum cycle.

`pulseIn()` blocks until the echo ends or the 30 ms timeout expires. That is the only blocking call and is bounded. A fully non-blocking version would timestamp the echo edges in a pin-change interrupt (listed under future improvements).

## 7. Setup

1. Select Arduino Uno and upload. Only `Filters.h` is needed (already in the folder).
2. Open the Serial Monitor at 115200 baud.

## 8. Code explanation

- Timeouts return `NAN` and are counted. Ten failures in a row print a fault message once.
- Readings outside 2 to 400 cm (the datasheet range) are rejected.
- The beep interval is a linear map from 600 ms at 50 cm to 80 ms at 5 cm.
- Hysteresis: the sketch leaves "warning" only above 53 cm, but enters it below 50 cm.

## 9. Testing and expected output

Output format: `raw_cm=35.2  median_cm=35.1  zone=WARNING`.

1. Point the sensor at a wall at a known distance (use a ruler). The reading should be close to the ruler value. Record the error at several distances in your own test log.
2. Move a book toward the sensor. Zone should change clear, warning, danger and the beeping should speed up.
3. Point at open space or cover the sensor face with cloth. After about ten readings the fault message should appear.
4. Hold the book at exactly 50 cm. The zone should not flicker.

## 10. Limitations

- Accuracy depends on temperature, humidity and the target surface. Typical datasheet accuracy is about 3 mm, but this has not been measured for this build.
- Minimum range is about 2 cm. Closer objects give no valid echo.
- Two sensors running together can pick up each other's pulses.

## 11. Possible future improvements

- Read temperature from a DHT22 or BME280 to correct the speed of sound.
- Time the echo with a pin-change interrupt for a fully non-blocking design.
- Mount on a servo and sweep to build a simple 2D range map.

## Troubleshooting

- Always `FAULT`: check TRIG and ECHO are not swapped and VCC is 5 V.
- Readings jump around: use the median window of 7 or point at a flatter surface.
- Reads 0 or very small: the target is closer than 2 cm.
