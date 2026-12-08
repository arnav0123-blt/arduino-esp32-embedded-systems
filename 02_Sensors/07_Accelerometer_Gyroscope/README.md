# 14 Accelerometer and Gyroscope (MPU6050)

Status: implemented, hardware test pending. Board: Arduino Uno R3.

## 1. Overview

The MPU6050 is read directly over I2C using the Wire library with no sensor library, so every register used is visible in the code. Roll and pitch are estimated with a complementary filter. The sketch also flags free fall and impact events.

## 2. Objective

- Learn the I2C protocol at register level: addresses, register reads, burst reads, big-endian values.
- Understand sensor fusion with a complementary filter.
- Do a simple sensor calibration (gyro bias).

## 3. Hardware components

| Qty | Part |
|---|---|
| 1 | Arduino Uno R3 |
| 1 | MPU6050 breakout (GY-521) |
| 1 | Breadboard and wires |

## 4. Wiring and pin configuration

| GY-521 | Uno |
|---|---|
| VCC | 5V (the board has a 3.3 V regulator) |
| GND | GND |
| SDA | A4 |
| SCL | A5 |
| AD0 | GND (address 0x68; connect to 3.3 V for 0x69) |
| INT | not used |

The GY-521 pull-up resistors sit on the board. If you use a bare MPU6050 chip it is a 3.3 V device and needs level shifting on a 5 V Uno. On an ESP32 connect SDA to GPIO21 and SCL to GPIO22, supply 3.3 V.

## 5. Working principle

I2C is a two-wire bus. The controller sends the device address plus a read or write bit, then a register address, then reads or writes data bytes. `Wire.endTransmission(false)` sends a repeated start, so the register pointer is set and the read follows without releasing the bus.

The accelerometer measures acceleration including gravity. When the board is still it measures only gravity (1 g), so the direction of gravity gives roll and pitch:

```
roll  = atan2(ay, az)
pitch = atan2(-ax, sqrt(ay^2 + az^2))
```

During motion, linear acceleration adds to gravity and corrupts this estimate, so it is noisy. The gyroscope measures angular rate, and integrating rate gives angle. That is smooth but a small constant bias grows into a drifting angle. The complementary filter combines both:

```
angle = 0.98 * (angle + gyro_rate * dt) + 0.02 * accel_angle
```

At short times the gyro dominates. Over seconds the accelerometer pulls the estimate back and removes the drift. Yaw cannot be corrected this way because gravity has no component that changes with yaw, so it is not estimated.

Scale factors with the chosen ranges: 8192 LSB per g (plus or minus 4 g) and 65.5 LSB per degree per second (plus or minus 500 degrees per second). Total acceleration is `sqrt(ax^2 + ay^2 + az^2)`: about 1 g at rest, near 0 g in free fall.

## 6. Software architecture

- `writeReg()`, `readReg()` and `readSample()` are the I2C layer. `readSample()` fetches 14 bytes in one burst.
- `initSensor()` checks `WHO_AM_I`, wakes the chip and sets ranges, sample rate and the digital low-pass filter.
- `calibrateGyro()` averages 400 resting samples to find the zero-rate offset.
- `loop()` runs at 100 Hz using `micros()`, computes the real `dt` between samples, applies the filter and runs `detectEvents()`.
- Wire timeout is enabled when the core supports it, so a stuck bus does not hang the sketch.

## 7. Setup

1. Select Arduino Uno and upload (no extra library needed).
2. Lay the board flat and still while it says "Calibrating gyro".
3. Open the Serial Plotter at 115200 baud to see roll, pitch and the raw accelerometer angles.

## 8. Code explanation

- Each 16-bit value arrives high byte first, so it is assembled as `(hi << 8) | lo`.
- The loop uses the measured `dt` instead of a fixed 0.01 s, because the loop time varies slightly.
- A `WHO_AM_I` value other than 0x68 only prints a warning. Many clone chips report other IDs but behave the same.
- Free fall needs total acceleration below 0.35 g for 100 ms to avoid false triggers from a quick tap.

## 9. Testing and expected output

1. Flat on a table: roll and pitch near 0 degrees (a small offset is normal, because the chip may be mounted slightly tilted or its accelerometer has a bias).
2. Tilt by 90 degrees about each axis against a square edge and check the angles move by about 90 degrees.
3. Rotate quickly then hold still. The filtered angle should follow the gyro and settle to match the accelerometer angle within a second or two.
4. Tap the board hard on a table: `EVENT: impact` should print. Drop it onto a soft surface from a small height (a few centimetres): `EVENT: free fall` may print if the fall lasts at least 100 ms.
5. Unplug SDA. The sketch should report `I2C read error` instead of freezing.

## 10. Limitations

- No yaw. No magnetometer.
- The accelerometer-only angles are wrong during acceleration. The filter reduces but does not remove this.
- The chip's internal temperature affects bias, which this sketch does not compensate.
- Impact detection is capped by the plus or minus 4 g range, so harder impacts clip.

## 11. Possible future improvements

- Use the MPU6050 Digital Motion Processor or a Madgwick filter for orientation.
- Use the INT pin to wake the Arduino on motion.
- Add a magnetometer (for example a QMC5883L or an MPU9250) for yaw.

## Troubleshooting

- `MPU6050 not found`: check SDA and SCL are not swapped, and scan the bus for the address (an I2C scanner sketch will show 0x68 or 0x69).
- Angles drift slowly: calibration done while the board was moving. Reset and keep it still.
