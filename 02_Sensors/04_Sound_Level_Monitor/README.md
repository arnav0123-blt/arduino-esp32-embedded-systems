# 11 Sound Level Monitor (analog microphone)

Status: implemented, hardware test pending. Board: Arduino Uno R3.

## 1. Overview

An analog microphone module is sampled continuously for 50 ms windows. For each window the sketch computes the AC RMS and peak to peak amplitude, subtracts the idle noise, converts to a relative decibel level, smooths it, keeps a decaying peak, and lights an LED above a threshold. Output suits the Arduino Serial Plotter.

## 2. Objective

- Practise basic signal processing: DC removal, RMS, noise subtraction, logarithmic scale.
- Understand why microphone data must be processed over a window, not read once.
- Be clear about the difference between a relative level and a calibrated measurement.

## 3. Hardware components

| Qty | Part |
|---|---|
| 1 | Arduino Uno R3 |
| 1 | Analog microphone breakout with amplifier (MAX4466 or MAX9814 recommended) |
| 1 | Breadboard and wires |

A KY-037 or similar module can be used through its analog output pin, but its response is often poor and its gain pot sets how much of the signal clips.

## 4. Wiring and pin configuration

| Mic module | Uno |
|---|---|
| VCC | 5V |
| GND | GND |
| OUT (analog) | A0 |

The LED on D13 is the onboard one.

## 5. Working principle

A microphone produces a tiny AC voltage. The amplifier adds a DC bias of about half the supply so that the negative half of the wave stays inside the 0 to 5 V ADC range. At rest the ADC therefore reads around 512, not 0.

The loudness of a signal is best described by RMS (root mean square):

```
rms = sqrt( mean(x^2) - mean(x)^2 )
```

The `mean(x)^2` term removes the DC bias, so the result is the AC amplitude only. Noise and wanted sound add as powers, so the sketch subtracts the noise floor in quadrature: `signal = sqrt(total^2 - noise^2)`.

Decibels compare two amplitudes on a log scale: `dB = 20 log10(a / reference)`. Here the reference is the RMS of a full-scale sine wave (512 / sqrt(2) = 362 counts), so values are negative and 0 dB would be clipping. This is dBFS-like. It is not dB SPL (sound pressure level), which needs a calibrator or a reference meter to find the offset.

The Uno ADC takes about 104 microseconds per sample (about 9.6 kHz), so frequencies above about 4.8 kHz (the Nyquist limit) cannot be measured correctly and fold back into lower frequencies.

## 6. Software architecture

- `sampleWindow()` reads the ADC back to back for 50 ms and accumulates sum, sum of squares, min and max in integers (no floating point in the sampling loop).
- `measureNoiseFloor()` runs once at start and uses `RunningStats`.
- `removeNoise()`, `toDb()` and `ExponentialFilter` produce the displayed level.
- `loop()` handles one window per pass, which is about 20 updates per second.

Blocking: the 50 ms sampling window blocks by design. Reading the ADC at an irregular rate would distort the RMS. Everything else in the loop is quick.

Integer ranges: 480 samples of values up to 1023 squared give at most about 5 x 10^8, which fits in a 32-bit `uint32_t`.

## 7. Setup

1. Select Arduino Uno and upload. Keep the room quiet for the first two seconds so the noise floor is measured fairly.
2. Open the Serial Plotter (115200 baud) to see three lines: level, peak hold and threshold.

## 8. Code explanation

- The result is floored at -70 dB so silence does not give minus infinity.
- The threshold is the noise floor plus 10 dB, so it adapts to the module instead of using a fixed number.
- Peak hold rises at once and falls 0.5 dB per window.

## 9. Testing and expected output

Console format: `-38.2,-35.0,-48.0` (level, peak, threshold in dBFS).

1. In a quiet room the level should sit near or below the threshold and the LED should be off.
2. Clap or speak close to the microphone. Level and peak should rise by a clear margin and the LED should light.
3. Compare readings for speaking at 20 cm and at 1 m. The level should drop by something near 6 dB per doubling of distance in an open space (rooms add reflections, so do not expect exactly 6).
4. If peaks flatten near 0 dB, the signal is clipping. Reduce the module gain.

## 10. Limitations

- Not a calibrated sound level meter. No frequency weighting (A-weighting) and no calibration to dB SPL.
- Limited bandwidth and 10-bit resolution.
- Window length of 50 ms means very short sounds are averaged with silence.

## 11. Possible future improvements

- Add A-weighting using a digital filter and an I2S MEMS microphone on ESP32 (for example INMP441).
- Calibrate against a reference meter and store the dB SPL offset.
- Add a spectrum display with an FFT on ESP32.

## Troubleshooting

- Level always at the floor: no signal, check OUT connects to A0 and the supply.
- Level always high: the mic output is clipping or the module gain is too high.
- Strange spikes: loose breadboard wires pick up noise, use shorter wires.
