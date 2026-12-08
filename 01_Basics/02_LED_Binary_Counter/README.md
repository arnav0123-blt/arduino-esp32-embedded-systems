# 02 LED Binary Counter: interrupts and bit operations

Status: implemented, hardware test pending. Board: Arduino Uno R3.

## 1. Overview

Four LEDs show a 4-bit number from 0 to 15. The number steps every 500 ms. One button reverses the count direction and one button pauses it. Both buttons use hardware interrupts. The value is also printed in decimal, binary and hexadecimal.

## 2. Objective

- Understand how a binary number maps onto physical outputs.
- Use external interrupts (`attachInterrupt`) and share data with `volatile` variables.
- Use bit masks for wrap-around arithmetic.

## 3. Hardware components

| Qty | Part |
|---|---|
| 1 | Arduino Uno R3 |
| 4 | LED |
| 4 | 220 ohm resistor |
| 2 | Momentary push button |
| 1 | Breadboard and wires |

## 4. Wiring and pin configuration

| Signal | Uno pin | Notes |
|---|---|---|
| Bit 0 (LSB) | D4 | LED on the right |
| Bit 1 | D5 | |
| Bit 2 | D6 | |
| Bit 3 (MSB) | D7 | LED on the left |
| Direction button | D2 (INT0) | to GND, internal pull-up |
| Pause button | D3 (INT1) | to GND, internal pull-up |

Each LED: pin, 220 ohm resistor, LED anode, LED cathode to GND. Place the LEDs with bit 3 on the left so the row reads like a written binary number.

## 5. Working principle

Binary is base 2: bit n has weight 2^n, so 0b1010 = 8 + 2 = 10. Each LED is one bit. `bitRead(value, n)` returns bit n and the matching pin is set to that level.

On the Uno only pins D2 and D3 can trigger external interrupts. The processor stops what it is doing when the button pulls the pin LOW (a FALLING edge), runs a short function (the ISR), and then returns to `loop()`.

## 6. Software architecture

- Two ISRs (`isrDirection`, `isrPause`) flip the volatile flags `countingUp` and `paused`.
- `loop()` advances the counter on a `millis()` timer unless paused.
- `showBinary()` writes the LEDs and `printValue()` writes the serial line.

Interrupt rules followed here: ISRs are short, do no printing, and use `millis()` only to read the clock. Variables shared with `loop()` are `volatile`. These flags are single bytes, which the AVR reads and writes atomically. A 32-bit variable shared between an ISR and `loop()` would need interrupts disabled around each read.

Contact bounce is handled inside the ISR by ignoring further edges for 200 ms after one is accepted.

## 7. Setup

1. Select board Arduino Uno and upload. No libraries are needed.
2. Open the Serial Monitor at 115200 baud.

## 8. Code explanation

- `(value + 1) & 0x0F` keeps only the lowest 4 bits, so 15 + 1 wraps to 0.
- `(value - 1) & 0x0F` wraps 0 - 1 to 15. This works because the subtraction is done on an int, giving -1 (all bits set), and the mask keeps the low four.
- `digitalPinToInterrupt(pin)` maps a pin number to the interrupt number, which keeps the code correct if the board is changed.

## 9. Testing and expected output

1. Serial output should look like `dec  5  bin 0101  hex 0x5`, one line every 500 ms.
2. LED pattern must match the printed binary number.
3. Pressing the direction button reverses the count. Pressing it again restores it.
4. The pause button freezes both the LEDs and the serial output. Pressing it again resumes.
5. Count past 15 and below 0 to confirm wrap-around.

## 10. Limitations

- A very long switch bounce (some cheap switches) may still need a longer lockout.
- The 200 ms lockout means rapid double presses are ignored.

## 11. Possible future improvements

- Use 8 LEDs with a shift register (74HC595) to show a full byte using three pins.
- Replace the buttons with a rotary encoder read by interrupts.
- Count external pulses instead of time, making a simple event counter.

## Troubleshooting

- Counter changes direction by itself: floating input, check that the button is wired to GND and the pull-up is enabled.
- LEDs show the wrong number: the bit order of the wiring is reversed.
