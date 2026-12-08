# 06 PWM LED Controller: ADC in, PWM out, gamma correction

Status: implemented, hardware test pending. Board: Arduino Uno R3.

## 1. Overview

Three potentiometers set the colour of an RGB LED. The sketch reads each pot with the ADC, smooths it, and writes a PWM duty cycle. A button toggles gamma correction so the difference between a linear and a perceptual brightness curve is visible on the LED.

## 2. Objective

- Connect analog input (ADC) to analog-style output (PWM).
- Understand duty cycle and why human brightness perception is not linear.
- Smooth noisy readings with a low-pass filter.

## 3. Hardware components

| Qty | Part |
|---|---|
| 1 | Arduino Uno R3 |
| 1 | RGB LED, common cathode (or common anode, see code) |
| 3 | 220 ohm resistor |
| 3 | 10 kohm potentiometer |
| 1 | Push button |
| 1 | Breadboard and wires |

## 4. Wiring and pin configuration

| Signal | Uno pin | Notes |
|---|---|---|
| Red | D9 | via 220 ohm, PWM 490 Hz |
| Green | D10 | via 220 ohm, PWM 490 Hz |
| Blue | D11 | via 220 ohm, PWM 490 Hz |
| Pot 1 wiper | A0 | outer pins to 5V and GND |
| Pot 2 wiper | A1 | |
| Pot 3 wiper | A2 | |
| Gamma button | D2 | to GND, internal pull-up |
| LED common cathode | GND | common anode type goes to 5V and `COMMON_ANODE` set to true |

A pot wired as a voltage divider gives 0 to 5 V on the wiper. The ADC input impedance is high enough that the pot value does not matter between about 1 k and 100 k.

## 5. Working principle

PWM (pulse width modulation) switches an output on and off quickly. The duty cycle is the fraction of time it is on. At 490 Hz the eye cannot see the flicker, so the LED looks dimmer when the duty cycle is lower. `analogWrite(pin, 128)` gives about 50 percent duty (128 / 255).

The Uno ADC is 10-bit: 0 to 1023 for 0 to 5 V, so one step is about 4.9 mV. The PWM value is 8-bit, so the reading is divided by 4.

Brightness perception follows roughly a power law with an exponent near 0.4. A PWM duty of 50 percent looks closer to 75 percent bright. Gamma correction (output = input^2.2) compensates, so equal pot movements look like equal brightness steps.

## 6. Software architecture

- `buildGammaTable()` fills a 256-entry lookup table once in `setup()`.
- `updateChannels()` runs every 10 ms: read pot, filter, optional gamma lookup, `analogWrite`.
- Filtering uses `ExponentialFilter` from `Filters.h` with alpha 0.2.
- `report()` prints the duty values twice per second.

A lookup table trades 256 bytes of RAM for avoiding three `powf()` calls every cycle. On a 16 MHz AVR without a floating point unit that call is slow.

## 7. Setup

Select Arduino Uno and upload. No external libraries. `Filters.h` and `Debounce.h` are in the folder.

## 8. Code explanation

- The filter output is a float, so rounding is done explicitly with `+ 0.5f` before the cast.
- `constrain()` protects against rounding at the end of the range.
- `COMMON_ANODE` inverts the duty cycle so the same code works with both LED types.
- Pins 9, 10 and 11 were chosen because they all run at 490 Hz. Pins 5 and 6 run at about 980 Hz and would make the channels differ.

## 9. Testing and expected output

1. Turn each pot from end to end. The matching colour should go smoothly from off to full.
2. Serial output example format: `gamma=on   duty R/G/B = 12/200/0`. Values must follow the pots.
3. Press the button: with gamma off, the lower half of the pot range should look much brighter than with gamma on.
4. With the pot untouched the duty values should stay steady within one or two counts. Without the filter they would jitter more.

## 10. Limitations

- 8-bit PWM gives only 256 levels, so dim levels with gamma correction have visible steps (the lowest few values map to 0).
- The three LED dies have different efficiency, so equal duty does not give a neutral white.

## 11. Possible future improvements

- Use 10-bit Timer1 PWM for finer dim steps.
- Add per-channel calibration to reach a neutral white.
- Port to ESP32 using `ledcAttach()` with 12-bit resolution.

## Troubleshooting

- A colour is always on: common anode LED with `COMMON_ANODE` false.
- Flickering colours: loose pot wiper or no common ground.
