# 18 Smoke and Heat Alert System (educational prototype)

Status: implemented, hardware test pending. Board: Arduino Uno R3.

## Important safety statement

This is an educational prototype. It is not a certified fire alarm and has not been tested to any fire detection standard (for example EN 14604, UL 217 or IS 2189). An MQ-2 sensor is not a smoke detector in the regulatory sense. The thresholds are untested example values. Do not use this to protect life or property, do not remove or replace a real smoke alarm with it, and do not test it with real fire. Use a certified detector for safety.

## 1. Overview

An MQ-2 smoke and combustible gas sensor and a DS18B20 temperature sensor feed a small decision logic. One abnormal indicator gives a warning. A strong indicator or two together, lasting at least three seconds, gives a latched alarm with a buzzer pattern. A button silences the alarm.

## 2. Objective

- Combine two sensors with different failure modes and decide using both.
- Use a non-blocking one-wire temperature conversion.
- Add rate-of-rise detection, hysteresis and latching.

## 3. Hardware components

| Qty | Part |
|---|---|
| 1 | Arduino Uno R3 |
| 1 | MQ-2 module (analog output) |
| 1 | DS18B20 (TO-92 or waterproof probe) and 4.7 kohm resistor |
| 3 | LEDs (green, yellow, red) and 3 resistors of 220 ohm |
| 1 | Active buzzer, push button |

## 4. Wiring and pin configuration

| Part | Uno pin |
|---|---|
| MQ-2 VCC / GND / AO | 5V / GND / A0 |
| DS18B20 VDD / GND | 5V / GND |
| DS18B20 DQ | D2, with 4.7 kohm to 5V |
| Green LED (normal) | D10 via 220 ohm |
| Yellow LED (warning, warm-up) | D11 via 220 ohm |
| Red LED (alarm) | D12 via 220 ohm |
| Buzzer + | D8 |
| Silence button | D3 to GND |

The MQ-2 heater draws about 150 mA and gets hot. Keep it away from flammable material. Without the pull-up the DS18B20 line will not work.

## 5. Working principle

The MQ-2 is a metal-oxide sensor. Its resistance changes when smoke or combustible gases (LPG, methane, hydrogen, alcohol and others) reach its heated layer. It does not measure smoke particles the way an ionisation or photoelectric detector does, and it responds to many non-fire sources such as cooking and cleaning products.

The DS18B20 reports temperature digitally on a single wire with 12 bit resolution (0.0625 degrees C, about 750 ms conversion time). Heat detectors use either a fixed temperature (commonly about 57 degrees C) or a fast rate of rise (about 8 degrees C per minute). Both are implemented with example numbers.

Combining two different sensor types reduces false alarms, because a cooking spike in gas alone only warns.

## 6. Software architecture

- `AlarmState`: `Warmup`, `Normal`, `Warning`, `Alarm`, `Silenced`.
- `assess()` returns warn and alarm flags from the gas margin over a baseline taken during the last 10 s of warm-up, the temperature, and the one minute rise.
- An alarm condition must persist for 3 s (`CONFIRM_MS`), which filters short spikes.
- The alarm latches until the button is pressed. Silencing lasts 5 minutes and re-alarms if the condition remains.
- Temperature reads are split into request and read, 800 ms apart, so `loop()` never waits.
- A sensor fault (disconnected DS18B20 or the 85 degree reset value) is shown by a brief yellow blink.
- Alarm tone follows the temporal-3 pattern (three beeps and a pause).

## 7. Setup

1. Library Manager: "OneWire" (Paul Stoffregen) and "DallasTemperature" (Miles Burton).
2. Upload and wait 2 minutes of warm-up in clean air so the gas baseline is taken. Keep the room still during the last 10 s.
3. For desk tests only, build with `-DQUICK_TEST` for a 20 s warm-up.

## 8. Code explanation

- Gas thresholds are margins above the baseline (100 and 250 counts), because absolute values differ between sensors.
- `riseCPerMin()` needs 13 samples (one minute), so it is not available at the start.
- The warm-up baseline is the mean of the last 10 s, so an early gas burst would corrupt it. Start in clean air.

## 9. Testing and expected output

Example line (format only): `gas=312 (base 305)  temp=24.8 C  rise=0.3 C/min`.

1. Warm-up ends with `Gas baseline = ...` and `State: NORMAL` (green LED).
2. Let a little rubbing alcohol on a cotton pad evaporate a few centimetres from the sensor (ventilated room, no flame anywhere nearby). The gas value should rise and `State: WARNING` may appear. Never test with real fire or smoke.
3. Warm the DS18B20 in your hand and then in warm (not hot) water. The reading should rise and rate of rise should show.
4. Disconnect the DS18B20. The sketch should print `SENSOR FAULT` and still react to gas.
5. When in alarm, press the button and check it silences.

## 10. Limitations

- Everything in the safety statement above.
- No self-test, no battery backup, no redundancy, no tamper detection.
- The MQ-2 needs long burn-in and drifts. Cross-sensitivity is high.
- A single temperature probe only measures near itself.

## 11. Possible future improvements

- Add a photoelectric smoke sensing chamber experiment and compare behaviour against the MQ-2.
- Log events to SD with a real-time clock.
- Add a connection to an ESP32 for remote notification.

## Troubleshooting

- Baseline very high or alarm at start: the sensor was not warm or the air was not clean.
- Temperature 85 C: conversion did not complete, check power and pull-up.
- Temperature -127: sensor not detected on the one-wire bus.
