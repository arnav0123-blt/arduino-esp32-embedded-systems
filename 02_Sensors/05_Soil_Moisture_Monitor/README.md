# 12 Soil Moisture Monitor (capacitive sensor)

Status: implemented, hardware test pending. Board: Arduino Uno R3.

## 1. Overview

A capacitive soil moisture sensor is read, averaged, and converted to a percentage using a two-point calibration that is stored in EEPROM. Two LEDs and a text bar show whether the soil is dry, fine or wet.

## 2. Objective

- Calibrate a sensor against two known conditions instead of trusting a formula.
- Store settings in EEPROM with a validity check.
- Use hysteresis on a state decision.

## 3. Hardware components

| Qty | Part |
|---|---|
| 1 | Arduino Uno R3 |
| 1 | Capacitive soil moisture sensor (v1.2 style) |
| 1 | Red LED and 1 green LED |
| 2 | 220 ohm resistor |
| 1 | Cup of water and a pot of soil to test |

## 4. Wiring and pin configuration

| Sensor | Uno |
|---|---|
| VCC | 5V |
| GND | GND |
| AOUT | A0 |

| LED | Uno pin |
|---|---|
| Red (dry) | D8 via 220 ohm |
| Green (ok) | D7 via 220 ohm |

The common v1.2 board has an onboard 3.3 V regulator, so the analog output stays within 0 to about 3 V and is safe for the Uno ADC. With a bare 3.3 V sensor on an ESP32 use an ADC1 pin (see `docs/esp32_pin_reference.md`).

## 5. Working principle

The sensor board is a capacitor made from two traces under the coating, plus a 555 timer oscillator. Water has a relative permittivity near 80, soil about 3 to 5 (dry), so wetter soil raises the capacitance, which lowers the oscillator output voltage after the board's detector. More moisture therefore gives a lower reading.

Resistive "fork" sensors instead pass DC current between two probes. That corrodes them quickly and also electrolyses the soil, which is why a capacitive sensor is used here.

Sensors differ a lot between units and manufacturers, so a fixed conversion is wrong. The sketch takes two readings (sensor in dry air, sensor in water up to the line) and maps everything between them linearly. The result is a relative measure of how wet the sensor's surroundings are. It is not volumetric water content. The percentage is only meaningful for the soil type in which it was checked.

## 6. Software architecture

- `Calibration` struct (magic byte, two readings, checksum) is stored with `EEPROM.put()`. On start `EEPROM.get()` loads it and the magic byte and XOR checksum are verified. If invalid, defaults are used and a message says so.
- `MovingAverage<16>` smooths the ADC value.
- `rawToPercent()` maps the average between the calibration points and works whichever way the sensor reads.
- `updateState()` has hysteresis: dry below 30 percent but cleared only above 35, wet above 80 and cleared only below 75.
- A serial command handler (`d`, `w`, `p`, `r`) runs without blocking.

## 7. Setup

1. Select Arduino Uno and upload. Open Serial Monitor at 115200 baud.
2. Hold the sensor in dry air, wait 5 seconds for the average to settle, send `d`.
3. Put the sensor in water up to the marked line (not above, the electronics are not waterproof), wait, send `w`.
4. Insert it into soil. Send `p` to view the saved points.

## 8. Code explanation

- `EEPROM.put()` only writes bytes that changed, which saves the limited write endurance (about 100,000 cycles per cell).
- A reading at the ADC limits (at most 5 or at least 1018) is reported as a likely wiring fault.
- Calibration points less than 50 counts apart are flagged as unusable.

## 9. Testing and expected output

Output format: `raw=432  moisture=63% [############--------]  state=OK`.

1. After calibration, dry air should read about 0 percent and water about 100 percent by construction. Check that this happens.
2. In soil, add water gradually. Moisture should rise and the state should move from DRY to OK.
3. Reset the board and send `p`. The calibration must still be there.
4. Disconnect AOUT. A wiring warning should appear.

## 10. Limitations

- Percentage is relative to your calibration, not a true water content.
- Reading depends on soil type, salinity, temperature and how well the soil contacts the sensor.
- Long-term drift. Re-check calibration from time to time.

## 11. Possible future improvements

- Power the sensor from a GPIO only while sampling to reduce corrosion at the edge connector.
- Compare with oven-dried soil mass measurements for a real calibration curve.
- Add automatic watering with a relay and a safety timeout (with a mains-safe design).

## Troubleshooting

- Always at the ADC limit: AOUT wired to the wrong pin or sensor unpowered.
- Percentage jumps: loose contact between sensor and soil, press the soil around the sensor.
