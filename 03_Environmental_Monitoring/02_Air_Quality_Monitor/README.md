# 17 Air Quality Monitor (MQ-135)

Status: implemented, hardware test pending. Board: ESP32 DevKit V1 (core 3.x).

## 1. Overview

An MQ-135 gas sensor module is used to watch for changes in air quality. The sketch measures the sensor resistance Rs, stores a clean-air baseline R0 in flash, and reports the ratio Rs/R0 with a relative category. It does not report ppm or an air quality index.

## 2. Objective

- Understand how a metal-oxide gas sensor works and why it needs warm-up and calibration.
- Convert a voltage to a resistance, with a voltage divider that protects the ESP32 input.
- Be clear about the gap between a relative reading and a real concentration.

## 3. Hardware components

| Qty | Part |
|---|---|
| 1 | ESP32 DevKit V1 |
| 1 | MQ-135 module (analog output AO) |
| 1 each | 10 kohm and 15 kohm resistor (voltage divider) |
| 1 | Push button, LED with 330 ohm resistor |

## 4. Wiring and pin configuration

| Part | ESP32 pin | Notes |
|---|---|---|
| MQ-135 VCC | VIN (5 V) | the heater needs 5 V |
| MQ-135 GND | GND | |
| MQ-135 AO | 10 kohm to GPIO32, and 15 kohm from GPIO32 to GND | divider, ADC1 |
| Button | GPIO27 to GND | internal pull-up |
| LED | GPIO26, 330 ohm, LED, GND | |

The module output can reach 5 V, but ESP32 pins tolerate 3.3 V at most. The divider gives 5 V x 15 / (10 + 15) = 3.0 V at the pin, which stays inside the ADC range when the attenuation is set to 11 dB, and it is safe for the pin. The code multiplies the reading by 1 / 0.6 to get back the module voltage.

The heater draws about 150 mA. A USB port can supply it, but a weak USB hub may cause brown-outs.

## 5. Working principle

The sensing layer is tin dioxide (SnO2). In clean air oxygen molecules on its surface trap electrons, so the resistance is high. Reducing gases (and many volatile compounds) react with the oxygen and release electrons, so the resistance falls. A heater keeps the layer at a few hundred degrees so the reaction runs.

The module places the sensor and a load resistor RL in a divider: `Vout = Vcc x RL / (Rs + RL)`, so `Rs = RL x (Vcc - Vout) / Vout`.

The MQ-135 reacts to many things at once (ammonia, benzene, alcohol, smoke, CO2 and others) and also depends on temperature and humidity. It cannot tell gases apart. Datasheet ppm curves assume a given gas, temperature and humidity, so a reading in "ppm of CO2" computed from them can be badly wrong. For this reason the sketch only reports the ratio Rs/R0 against your own clean-air baseline.

## 6. Software architecture

- A state machine with `Warmup`, `Uncalibrated`, `Monitoring` and `Calibrating`.
- `readRsKohm()` averages 16 ADC readings, removes the divider, validates the voltage range and returns Rs.
- Holding the button for 3 s starts a 30 s calibration. The mean is accepted only if the readings were stable (standard deviation under 10 percent of the mean) and then saved with `Preferences`.
- The LED pattern shows the state: slow blink while warming up, fast blink while calibrating, steady on near baseline, faster blinking for higher levels.

## 7. Setup

1. Install the ESP32 core 3.x. Only built-in libraries are needed.
2. Measure the module's load resistor RL (often marked on the board) and your 5 V rail, then set `RL_KOHM` and `SUPPLY_V`.
3. Let the sensor run for the full 20 minute warm-up (it is shortened to 30 s only if you build with `-DQUICK_TEST`, which is for desk tests).
4. In clean air, hold the button for 3 seconds and wait for the baseline message.

## 8. Code explanation

- Cheap modules differ in RL and layout, so the constants are exposed instead of hidden.
- The category thresholds on Rs/R0 are arbitrary demonstration values, not health limits.
- The baseline survives power cycles, but a long-unused sensor needs a longer burn-in (often 24 hours) before it is stable.

## 9. Testing and expected output

Example line (format only): `Rs=18.40 kohm  R0=20.10 kohm  Rs/R0=0.92  relative level: near baseline`.

1. After calibration the ratio should sit near 1.0 and drift only slowly.
2. Bring an alcohol-based hand sanitiser near the sensor (not touching). Rs/R0 should drop within seconds and recover over minutes.
3. Breathe on the sensor and note the change.
4. Disconnect AO. The sketch should report an out-of-range voltage.

## 10. Limitations

- Not selective, not calibrated, not for safety use. It does not measure CO2 or any specific gas.
- Strongly affected by temperature and humidity, which this sketch does not compensate.
- Baseline drifts with age.

## 11. Possible future improvements

- Add a BME280 and correct the ratio for temperature and humidity using the datasheet correction curve.
- Compare against a real CO2 sensor (NDIR, for example SCD40) and plot both.
- Add an `Rs/R0` log (project 25) and look at daily patterns.

## Troubleshooting

- Voltage out of range: check the divider values and that AO goes to the divider, not to the pin.
- Ratio never stable: the sensor needs a longer burn-in, or the air is not steady.
- ESP32 resets when the sensor starts: weak USB supply, use a better cable or powered hub.
