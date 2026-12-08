# 16 Weather Monitoring Station

Status: implemented, hardware test pending. Board: ESP32 DevKit V1 (core 3.x).

## 1. Overview

A BME280 (temperature, humidity, pressure), an LDR (light) and a rain plate are read every 5 seconds. Pressure is stored every 15 minutes and a straight line is fitted through the last three hours to get a pressure tendency. The sketch prints a short plain-language observation. It is an observation based on simple rules, not a forecast.

## 2. Objective

- Combine I2C, ADC and analog sensors in one ESP32 sketch.
- Use the ESP32's factory-calibrated ADC readings in millivolts.
- Fit a trend with least squares and explain why pressure change matters more than pressure level.

## 3. Hardware components

| Qty | Part |
|---|---|
| 1 | ESP32 DevKit V1 (ESP32-WROOM-32) |
| 1 | BME280 breakout (3.3 V, I2C) |
| 1 | LDR and 10 kohm resistor |
| 1 | Rain plate with LM393 module (analog output used) |
| 1 | Breadboard and wires |

## 4. Wiring and pin configuration

| Part | ESP32 pin | Notes |
|---|---|---|
| BME280 SDA | GPIO21 | I2C |
| BME280 SCL | GPIO22 | I2C |
| BME280 VCC / GND | 3V3 / GND | |
| LDR | 3V3, then LDR, then GPIO34, then 10 kohm to GND | ADC1, input only |
| Rain module AO | GPIO35 | ADC1, input only |
| Rain module VCC / GND | 3V3 / GND | at 3.3 V the output stays within the ADC range |

All sensors run at 3.3 V, so no level shifting is needed. Only ADC1 pins are used. ADC2 shares hardware with Wi-Fi and cannot be read reliably while Wi-Fi is on (see `docs/esp32_pin_reference.md`). GPIO34 and GPIO35 have no internal pull-ups and are input only, which suits analog sensing.

## 5. Working principle

A falling barometer usually means an approaching low pressure system. The rate of change is more useful than the absolute value, because the absolute value depends on altitude. The sketch reports station pressure and, if you set `ALTITUDE_M`, sea-level pressure using the barometric formula `P0 = P / (1 - h/44330)^5.255`.

A least-squares line through the stored samples gives a slope in hPa per sample, which is scaled to hPa per 3 hours. A fitted line is less affected by one noisy sample than the difference between the first and last values. Tendency words follow the bands used in marine weather language (for example about 1.6 to 3.5 hPa in 3 hours is "rising" or "falling"). Check the bands against an official source before relying on them.

The rain plate and LDR are converted to relative percentages using millivolt calibration constants, which are placeholders until you measure your own.

## 6. Software architecture

- `EnvSensor` (shared wrapper) reads and validates the BME280 and supports a labelled simulation mode.
- `readAveragedMv()` averages 16 `analogReadMilliVolts()` samples to reduce ADC noise.
- A ring buffer of 13 pressure samples feeds `pressureChangePer3h()`.
- `printObservation()` applies simple rules to tendency, humidity and rain plate state.
- If the sensor is missing, the main loop retries every 10 s instead of stopping.

## 7. Setup

1. Install the ESP32 core 3.x (Boards Manager) and the library "Adafruit BME280 Library" with its dependencies.
2. Select board "ESP32 Dev Module". Set `ALTITUDE_M`, and replace the light and rain calibration constants after measuring.
3. For a desk test without the sensor build with `-DUSE_SIMULATED_DATA=1` (or put `#define USE_SIMULATED_DATA 1` at the top). The output is labelled `[SIMULATED]`.
4. Uncomment `FAST_TEST_MODE` to fill the trend buffer in a few minutes. Observations in that mode are not meaningful.

## 8. Code explanation

- The BME280 is run in forced mode with 1x oversampling, so it measures once on request and sleeps. This keeps self-heating low, and the temperature reads closer to the air temperature.
- A trend needs 4 samples (45 minutes). Until then the sketch says it is collecting history.
- Humidity above 80 percent together with a falling trend is the only combination that mentions rain, and that sentence says "more likely".

## 9. Testing and expected output

Example line (format only): `T=22.4 C  RH=48 %  P=1009.3 hPa (sea level 1009.3)`, followed by a light line, a rain plate line and an observation.

1. Compare temperature and humidity against a reference thermometer and record the difference, then set `TEMP_OFFSET_C`.
2. Cover the LDR and check that light drops. Wet the rain plate and check the percentage rises and the observation mentions water on the plate.
3. Leave it running for 3 hours or more. Compare the tendency against a local weather service's pressure trend.
4. Unplug the BME280. The sketch should print a failure and keep retrying.

## 10. Limitations

- Uncalibrated sensors. Typical BME280 accuracy is about 1 degree C, 3 percent RH and 1 hPa absolute, and a freshly built station has not been compared with a reference.
- A single pressure sensor cannot forecast weather. Observations are rules of thumb.
- ESP32 ADC is nonlinear near the ends of its range even with factory calibration.
- Mount the BME280 away from the ESP32 and out of direct sun, or the temperature reads high.

## 11. Possible future improvements

- Add a tipping-bucket rain gauge with an interrupt for real rainfall in millimetres.
- Add wind speed with an anemometer pulse counter.
- Send readings over MQTT (project 24) or log them (project 25).

## Troubleshooting

- `BME280 not found`: try address 0x76 vs 0x77, check SDA and SCL, and run an I2C scanner.
- Rain plate always wet: dirty plate or damp module, dry it and check `RAIN_DRY_MV`.
- ADC values noisy: keep analog wires short and away from the antenna.
