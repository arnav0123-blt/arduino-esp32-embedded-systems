# 08 Temperature and Humidity Monitor (DHT22)

Status: implemented, hardware test pending. Board: Arduino Uno R3 (also works on ESP32).

## 1. Overview

Reads a DHT22 every two seconds, rejects implausible readings, smooths the values with a moving average, tracks the minimum, maximum and mean since power on, and calculates the dew point.

## 2. Objective

- Use a single-wire digital sensor.
- Validate data before using it.
- Compute running statistics without storing every sample.

## 3. Hardware components

| Qty | Part |
|---|---|
| 1 | Arduino Uno R3 |
| 1 | DHT22 (AM2302), 4-pin or 3-pin breakout board |
| 1 | 10 kohm resistor (only for the bare 4-pin sensor) |
| 1 | Breadboard and wires |

## 4. Wiring and pin configuration

| DHT22 pin | Connection |
|---|---|
| 1 VCC | 5V |
| 2 DATA | D2, with 10 kohm pull-up to 5V |
| 3 NC | not connected |
| 4 GND | GND |

A 3-pin breakout has the pull-up on the board. On an ESP32 use 3.3 V as supply, so the data line stays at 3.3 V.

## 5. Working principle

The DHT22 holds a capacitive humidity element and a thermistor. A small chip inside digitises both and sends 40 bits (16 bit humidity, 16 bit temperature, 8 bit checksum) on one wire. The microcontroller starts a read by pulling the line low for at least 1 ms, then measures the width of the HIGH pulses to tell a 0 (about 27 microseconds) from a 1 (about 70 microseconds). The library handles that timing.

The sensor needs about 2 seconds between reads. Quoted accuracy is about plus or minus 0.5 degrees C and 2 to 5 percent RH.

Dew point is the temperature at which the air would be saturated with its current water vapour. The Magnus formula is used:

```
gamma = ln(RH/100) + a*T/(b+T)      a = 17.62, b = 243.12
dew point = b*gamma / (a - gamma)
```

## 6. Software architecture

- `sampleSensor()` reads, validates, then updates filters and statistics.
- `plausible()` checks datasheet ranges and rejects jumps larger than 8 degrees C or 25 percent RH between samples.
- `MovingAverage<10>` smooths the display values. `RunningStats` (Welford's method) keeps min, max, mean and standard deviation in constant memory.
- A fault counter reports repeated failures.

## 7. Setup

1. Library Manager: install "DHT sensor library" (Adafruit) and "Adafruit Unified Sensor".
2. Select Arduino Uno and upload. Open Serial Monitor at 115200 baud.

## 8. Code explanation

- `readHumidity()` and `readTemperature()` return `NaN` on a failed read, and `isnan()` is checked before use.
- Every ten good samples a summary line is printed.
- The step limits protect against single corrupt frames that pass the checksum, which can happen on long wires.

## 9. Testing and expected output

Example line format: `T=24.6 C (avg 24.5)  RH=51.2 % (avg 51.0)  dew point=14.2 C`.

1. Compare with another thermometer in the same room and note the difference.
2. Breathe gently near the sensor. RH should rise within a couple of readings and fall again.
3. Disconnect DATA. Failures should be counted and the fault message printed after five in a row.
4. Dew point must always be lower than or equal to the air temperature. If not, something is wrong.

## 10. Limitations

- Slow response (several seconds) and limited accuracy. The numbers are indicative until compared against a reference.
- Self-heating and nearby electronics bias the temperature upward if the sensor is too close to the board.
- RH readings drift after long exposure to condensation.

## 11. Possible future improvements

- Compare with a BME280 side by side and quantify the difference.
- Add a two-point calibration offset stored in EEPROM.
- Log to SD (see project 25).

## Troubleshooting

- All readings `nan`: wrong pin, missing pull-up or sensor type mismatch (`DHT22` vs `DHT11`).
- Readings stuck: the sensor is read faster than every 2 seconds in a modified sketch.
