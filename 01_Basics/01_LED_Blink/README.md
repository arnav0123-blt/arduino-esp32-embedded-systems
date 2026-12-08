# 01 LED Blink: table-driven, non-blocking patterns

Status: implemented, hardware test pending. Board: Arduino Uno R3.

## 1. Overview

Two LEDs run at the same time. LED A plays one of five blink patterns stored in a table. LED B blinks at a fixed 1 Hz. A push button moves LED A to the next pattern. Nothing in the sketch calls `delay()`, so both LEDs keep their timing while the button is being read.

## 2. Objective

- Replace `delay()` with `millis()` timing and see why it matters.
- Describe behaviour as data (a pattern table) instead of repeated code.
- Debounce a mechanical button in software.

## 3. Hardware components

| Qty | Part |
|---|---|
| 1 | Arduino Uno R3 |
| 2 | 5 mm LED (any colour) |
| 2 | 220 ohm resistor |
| 1 | Momentary push button |
| 1 | Breadboard and jumper wires |

## 4. Wiring and pin configuration

| Signal | Uno pin | Notes |
|---|---|---|
| Pattern LED | D8 | D8, 220 ohm, LED anode. LED cathode to GND |
| Steady LED | D7 | D7, 220 ohm, LED anode. LED cathode to GND |
| Button | D2 | One side to D2, other side to GND. Internal pull-up is enabled in code |

Resistor sizing: a red LED drops about 2 V, so the current is (5 V - 2 V) / 220 ohm, about 14 mA. That is below the 20 mA that Arduino recommends per pin (40 mA is the absolute maximum). For a blue or white LED (about 3 V drop) the current is about 9 mA and the LED will be a little dimmer.

```
D8 --[220]--|>|-- GND        D2 --+--[button]-- GND
D7 --[220]--|>|-- GND
```

## 5. Working principle

A digital output pin drives 5 V (HIGH) or 0 V (LOW). The LED conducts when the pin is HIGH and the resistor limits the current. The button input uses the internal pull-up (about 20 to 50 kohm to 5 V), so the pin reads HIGH when the button is open and LOW when it is pressed. A real contact bounces for a few milliseconds, which would look like several presses, so the input is only accepted after it has been stable for 30 ms.

## 6. Software architecture

- `PATTERNS[]` is an array of `Pattern` structs. Each one points to an array of `Step { onMs, offMs }`.
- `updatePatternLed()` is a small state machine with two phases (on, off) and a step index.
- `updateSteadyLed()` toggles LED B on a fixed interval.
- `Debounced` (in `Debounce.h`) turns the raw pin into clean `pressed()` events.
- `loop()` only calls update functions. Each one returns immediately if it is not time yet.

Why `millis()` and not `delay()`: `delay(500)` freezes the processor for half a second, so the button could be missed and LED B would stutter. With `millis()` each task checks the clock and carries on.

Timestamps are compared as `(uint32_t)(now - start) < interval`. Unsigned subtraction gives the right answer even when `millis()` wraps from 4294967295 back to 0 (about every 49.7 days).

## 7. Setup

1. Install the Arduino IDE 2.x. Select board Arduino Uno.
2. Open `01_LED_Blink.ino`. `Debounce.h` must sit in the same folder (it is already there).
3. Upload, then open the Serial Monitor at 115200 baud.

No extra libraries are needed.

## 8. Code explanation

- `startPattern()` resets the step counter, switches the LED on and prints the pattern name.
- In `updatePatternLed()` the current phase length is `onMs` if the LED is on, otherwise `offMs`. When the time is up the phase flips. After an off phase the step index advances and wraps with `%`.
- Patterns are added by writing one more `Step` array and one more line in `PATTERNS[]`. The pattern count is computed with `sizeof`, so nothing else changes.

## 9. Testing and expected output

1. After upload LED A should blink once per second and LED B should blink at the same rate. They will drift out of step as soon as you change pattern, which shows that they are independent.
2. Each button press should print `Pattern: ...` and change LED A behaviour in the order slow, fast, heartbeat, double flash, long-short, then back to slow.
3. LED B must never change its rhythm, whatever LED A does.
4. Hold the button down. The pattern should change once, not repeatedly.

Record your own observations in `docs/testing_log_template.md`.

## 10. Limitations

- Timing resolution is limited by how often `loop()` runs. With this sketch that is far faster than 1 ms, so it is not a problem here.
- `millis()` on an Uno is derived from a ceramic resonator on many clone boards, which can be off by about 0.5 percent.

## 11. Possible future improvements

- Store the active pattern in EEPROM so it survives power loss.
- Add a PWM breathing effect on a PWM-capable pin.
- Port the pattern engine to a hardware timer interrupt and compare the jitter.

## Troubleshooting

- LED never lights: it is probably the wrong way round. The longer leg is the anode.
- Button does nothing: check that it is wired to GND and D2, not to 5 V.
- `Debounce.h: No such file`: the sketch folder must contain both files.
