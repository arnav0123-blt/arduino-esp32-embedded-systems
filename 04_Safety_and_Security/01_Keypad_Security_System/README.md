# 04 Keypad Security System

Status: implemented, hardware test pending. Board: Arduino Uno R3.

## 1. Overview

A PIN lock using a 4x4 membrane keypad. A servo moves a bolt, a green and a red LED show the state, and a buzzer gives feedback. Wrong attempts trigger a lockout that doubles each time. The PIN can be changed from the keypad and is kept in EEPROM.

## 2. Objective

- Read a matrix keypad and understand how scanning works.
- Build a lock as a state machine with a lockout policy.
- Handle secrets carefully, and be honest about what this prototype does not protect against.

## 3. Hardware components

| Qty | Part |
|---|---|
| 1 | Arduino Uno R3 |
| 1 | 4x4 matrix keypad |
| 1 | SG90 or similar micro servo |
| 1 | External 5 V supply for the servo (at least 1 A) |
| 1 each | Green LED and red LED, with 220 ohm resistors |
| 1 | Active buzzer |

## 4. Wiring and pin configuration

| Part | Uno pin |
|---|---|
| Keypad rows R1 to R4 | D9, D8, D7, D6 |
| Keypad columns C1 to C4 | D5, D4, D3, D2 |
| Servo signal | D10 |
| Green LED | D11 via 220 ohm |
| Red LED | D12 via 220 ohm |
| Buzzer + | A0 (used as a digital output) |

The servo power wire goes to the external 5 V supply, not the Uno 5 V pin. A moving servo can draw several hundred milliamps and cause resets. The external supply ground must be joined to Uno GND.

## 5. Working principle

A matrix keypad has 16 switches wired as 4 rows by 4 columns, so it needs 8 pins instead of 16. The library drives each column low in turn (with row pins pulled up) and reads the rows. A pressed key connects one row to one column, and the library reports which.

A servo takes a pulse every 20 ms. The pulse width (about 1 to 2 ms) sets the angle. The sketch only attaches the servo while it moves and detaches it 700 ms later, so it does not hum or draw current at rest.

Brute-force protection: three wrong tries cause a lockout of 30 s, then 60 s, 120 s, up to 480 s. A four digit PIN has 10,000 combinations, so without lockout it could be guessed in minutes. The lockout counter resets in RAM at power cycle, so a determined person could just reset the board. A real design would store the counter in non-volatile memory.

## 6. Software architecture

- States: `Locked`, `Unlocked`, `SetNewPin`, `Lockout`.
- `handleKey()` reacts to a key depending on the state. `updateState()` handles timing (auto re-lock after 8 s, lockout end, entry time-out after 15 s).
- `pinMatches()` compares all characters, so the time taken does not show how many digits were right.
- The PIN lives in a struct with a magic byte and length, stored with `EEPROM.put()`. If the struct is invalid the default PIN is used.
- Digits are echoed to the Serial Monitor as `*`.

## 7. Setup

1. Library Manager: install "Keypad" (Mark Stanley, Alexander Brevig). Servo and EEPROM are built in.
2. Change `DEFAULT_PIN` in the code, or change the PIN from the keypad after the first unlock.
3. Upload. Default PIN is `1234`, finished with `#`.

Keys: `0` to `9` digits, `#` submit, `*` clear, `A` change PIN (when unlocked), `D` lock now.

## 8. Code explanation

- Keypad code is non-blocking: `getKey()` returns at once with no key pressed.
- A time-out clears a half-entered PIN so the next person does not continue someone else's entry.
- Setting a new PIN requires 4 to 8 digits and the unlocked state.

## 9. Testing and expected output

1. Power on: red LED on, serial shows `LOCKED`. Servo moves to 0 degrees.
2. Enter the correct PIN and `#`: green LED, servo to 90 degrees, `UNLOCKED`, then it re-locks after 8 s.
3. Enter wrong PINs three times: `LOCKOUT for 30 s`, red LED blinks, keys ignored. After the lockout a second lockout lasts 60 s.
4. Press `A` while unlocked, enter a new PIN, `#`. Reset the board and check the new PIN works.
5. Check that pressing digits does not print them in the serial monitor.

## 10. Limitations

- Teaching prototype. The PIN is stored in plain text in EEPROM, and anyone with USB access can read it.
- The lockout counter is not persistent across power cycles.
- A small servo is not a real lock. There is no tamper detection.

## 11. Possible future improvements

- Store the failed-attempt counter in EEPROM with wear limiting.
- Hash the PIN with a salt before storing it.
- Add an RFID reader as a second factor.

## Troubleshooting

- Wrong keys appear: the row and column wires are swapped, reorder the arrays.
- The Uno resets when the servo moves: the servo is powered from the Uno, use an external supply.
- Servo jitters: check shared ground and use a larger supply capacitor.
