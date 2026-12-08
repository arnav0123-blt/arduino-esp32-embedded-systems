# 03 Morse Code Communicator: text to light and sound

Status: implemented, hardware test pending. Board: Arduino Uno R3.

## 1. Overview

Text typed into the Serial Monitor is converted to Morse code and played on an LED and a buzzer at an adjustable speed. Playback never blocks, so the serial port stays responsive while a message is being sent.

## 2. Objective

- Practice string handling and lookup tables.
- Turn an encoding problem into a timing state machine.
- Learn the standard Morse timing rules.

## 3. Hardware components

| Qty | Part |
|---|---|
| 1 | Arduino Uno R3 |
| 1 | LED and 220 ohm resistor |
| 1 | Passive piezo buzzer (an active buzzer also works, see below) |
| 1 | Breadboard and wires |

## 4. Wiring and pin configuration

| Signal | Uno pin | Notes |
|---|---|---|
| LED | D13 | via 220 ohm to LED, then GND (the onboard LED on D13 also blinks) |
| Buzzer + | D8 | Buzzer - to GND |

A passive buzzer needs a tone signal, which the code makes with `tone()`. An active buzzer has its own oscillator and only needs the pin held HIGH. For an active buzzer set `BUZZER_PASSIVE = false`.

A small piezo buzzer draws only a few milliamps, so it can be driven directly from the pin. A magnetic buzzer or a speaker would need a transistor.

## 5. Working principle

Morse code uses two element lengths. With one unit as the length of a dot:

| Element | Length in units |
|---|---|
| Dot | 1 |
| Dash | 3 |
| Gap between elements of a letter | 1 |
| Gap between letters | 3 |
| Gap between words | 7 |

The unit length at W words per minute is 1200 / W milliseconds (based on the word "PARIS", which is 50 units long). At the default 12 WPM one unit is 100 ms.

A passive buzzer is a piezo disc that moves when the voltage changes. `tone(pin, 700)` toggles the pin at 700 Hz using a hardware timer, so the processor does not have to do it.

## 6. Software architecture

1. `encodeMessage()` looks up each character in `LETTERS[]` or `DIGITS[]` and builds one flat string of symbols (`.`, `-`, ` `, `/`).
2. `updatePlayer()` is a state machine with phases `On`, `ElementGap` and `MarkerGap`. Each call checks whether the current phase has lasted long enough and, if so, moves on.
3. `readSerial()` collects characters into a buffer without blocking, and `handleLine()` runs when a newline arrives.

Expanding the message first means the player only needs to know about four symbols. Gap lengths add up correctly because every dot or dash is followed by a 1 unit gap, a letter marker adds 2 more (total 3) and a word marker adds 6 more (total 7).

Buffer sizes: the message is limited to 32 characters, and the symbol buffer is sized for the worst case of 6 symbols per character (193 bytes). That is fixed at compile time, so there is no dynamic memory and no fragmentation risk on a 2 KB device.

## 7. Setup

1. Select board Arduino Uno and upload. No libraries needed.
2. Open the Serial Monitor, set 115200 baud and line ending "Newline".

## 8. Code explanation

- `codeFor()` maps a character to its Morse string. Lower case is accepted.
- Unsupported characters are skipped with a message, not silently dropped.
- Spaces at the start and repeated spaces are ignored. A word gap replaces the pending letter gap.
- `!15` changes the speed. The value is range-checked (5 to 30).

## 9. Testing and expected output

Send `SOS`. The Serial Monitor should print `Sending: ... --- ...` followed by `Done.`. The LED and buzzer should give three short, three long, three short. In the printed line a space marks a letter gap.

Other checks:

| Input | Expected output |
|---|---|
| `E` | `Sending: .` |
| `A B` | `Sending: .-/-...` (the `/` marks a word gap) |
| `73` | `Sending: --... ...--` |
| `A!` | `Skipping unsupported character '!'` then `Sending: .-` |
| `!20` | `Speed set to 20 WPM` |
| `!99` | `Speed must be 5 to 30 WPM` |

Time one dash with a stopwatch app or a logic analyser to confirm it is 3 units.

## 10. Limitations

- Only A-Z and 0-9. Punctuation is not encoded.
- Timing is accurate to a few milliseconds, which is fine for human reading.
- A message sent while another is playing is refused, not queued.

## 11. Possible future improvements

- Add a Morse decoder using a light sensor or a key switch and compare dot and dash durations to the unit length adaptively.
- Store the table in flash (`PROGMEM`) to save RAM.
- Add a message queue.

## Troubleshooting

- No sound: passive and active buzzers behave differently, check `BUZZER_PASSIVE`.
- Garbage in the monitor: baud rate must be 115200.
- Nothing happens when you type: the line ending must be "Newline" or "Both NL & CR".
