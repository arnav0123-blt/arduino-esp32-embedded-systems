# 09 Light Intensity Monitor (LDR) with automatic night light

Status: implemented, hardware test pending. Board: Arduino Uno R3.

## 1. Overview

An LDR in a voltage divider measures ambient light as a relative percentage. An LED fades on when it gets dark and off when it gets bright, with two thresholds so it does not flicker near the switching level. A serial command runs a calibration.

## 2. Objective

- Convert a resistance to a voltage with a divider and read it with the ADC.
- Calibrate against measured minimum and maximum instead of guessing.
- Use hysteresis and smooth fading.

## 3. Hardware components

| Qty | Part |
|---|---|
| 1 | Arduino Uno R3 |
| 1 | LDR (CdS photoresistor, for example GL5528) |
| 1 | 10 kohm resistor |
| 1 | LED and 220 ohm resistor |
| 1 | Breadboard and wires |

## 4. Wiring and pin configuration

```
5V --- LDR ---+--- 10 kohm --- GND
              |
              A0
```

| Signal | Uno pin |
|---|---|
| Divider midpoint | A0 |
| LED (through 220 ohm, cathode to GND) | D9 (PWM) |

## 5. Working principle

The LDR resistance falls as light increases (from hundreds of kohm in the dark to a few kohm in bright light). With the fixed resistor at the bottom, the midpoint voltage is

```
Vout = 5 V x 10k / (R_LDR + 10k)
```

so a brighter room gives a higher voltage and a higher ADC count. The best fixed resistor is close to the LDR resistance at the light level of most interest (the divider is most sensitive there).

An LDR's response is not linear in lux and varies between parts, and it reacts slowly (tens of milliseconds, slower from bright to dark). It cannot give lux without a reference light meter and a fitted curve, so the sketch reports relative percent only.

## 6. Software architecture

- `toPercent()` maps the filtered ADC value between the stored dark and bright points.
- `ExponentialFilter` (alpha 0.1) removes noise.
- `updateNightMode()` is a Schmitt-trigger decision: on below 25 percent, off above 35 percent.
- `updateFade()` moves the PWM duty toward the target in small steps every 15 ms.
- Calibration is a timed mode that records minimum and maximum for 8 seconds.

## 7. Setup

1. Select Arduino Uno and upload.
2. Open Serial Monitor at 115200 baud, send `c`, cover the LDR for a few seconds, then shine a bright lamp on it. The new limits are printed.

Calibration is stored in RAM only, so it resets at power off. Re-run it or copy the printed values into `adcDark` and `adcBright`.

## 8. Code explanation

- The darker the room, the brighter the LED, using duty = darkness squared x 200. Squaring is a rough gamma correction.
- `MAX_DUTY` of 200 keeps LED current limited.
- A calibration with less than 100 counts of range is rejected and the old values are kept.

## 9. Testing and expected output

Output format: `light=62 %  mode=day  led_duty=0`.

1. Cover the LDR: percentage near 0, mode `night`, LED fades up.
2. Uncover it under a lamp: percentage near 100, LED fades off.
3. Move your hand slowly over the sensor around the 30 percent region. The mode should change once, not repeatedly.
4. Run calibration and check that 0 and 100 percent now match your dark and bright conditions.

## 10. Limitations

- Relative measurement only, not lux. Different LDRs give different curves.
- Temperature and spectral response affect the reading (CdS is most sensitive to green-yellow light).
- Calibration is lost at power off.

## 11. Possible future improvements

- Save calibration in EEPROM (the soil moisture project shows how).
- Fit a power-law curve against a phone lux meter and report approximate lux with a stated uncertainty.
- Compare with a BH1750 digital light sensor.

## Troubleshooting

- Percentage stuck at 0 or 100: calibration range wrong, run `c` again.
- LED never lights: check D9 wiring and polarity.
