# 05 Traffic Light Controller: finite state machine

Status: implemented, hardware test pending. Board: Arduino Uno R3.

## 1. Overview

A pedestrian crossing with five lights (red, yellow, green for cars; red and green for pedestrians). Cars keep green until someone presses the button and the minimum green time has passed. Then the controller runs a full sequence with safe all-red gaps. An output check blocks any state that would give cars and pedestrians green at the same time.

## 2. Objective

- Model a real system as a finite state machine (FSM).
- Keep state behaviour in a table so it can be read and reviewed.
- Add a simple safety check on the outputs.

## 3. Hardware components

| Qty | Part |
|---|---|
| 1 | Arduino Uno R3 |
| 1 each | Red, yellow, green LED for cars |
| 1 each | Red, green LED for pedestrians |
| 5 | 220 ohm resistor |
| 1 | Push button |
| 1 | Breadboard and wires |

## 4. Wiring and pin configuration

| Signal | Uno pin |
|---|---|
| Car red | D8 |
| Car yellow | D9 |
| Car green | D10 |
| Pedestrian red | D11 |
| Pedestrian green | D12 |
| Request button | D2 (to GND, internal pull-up) |
| Request indicator | D13 (onboard LED) |

Each LED: pin, 220 ohm resistor, LED anode, cathode to GND. Total worst case current: two LEDs on at once at about 14 mA each, well inside the Uno limits.

## 5. Working principle

State sequence:

```
CAR_GREEN --(request and min green elapsed)--> CAR_YELLOW
CAR_YELLOW (3 s) -> ALL_RED_BEFORE_PED (1.5 s) -> PED_WALK (6 s)
PED_WALK -> PED_FLASH (4 s, green flashes) -> ALL_RED_BEFORE_CARS (1.5 s)
ALL_RED_BEFORE_CARS -> CAR_RED_AMBER (1.5 s) -> CAR_GREEN
```

The all-red intervals give vehicles and people time to clear the crossing. Red plus amber before green warns drivers that green is coming, as on UK signals. The timings are teaching values, not values from any traffic engineering standard.

## 6. Software architecture

- `enum State` lists the states. `STATES[]` is a table with the lights and duration of each, indexed by the enum.
- `updateStateMachine()` holds only the transition rules (what ends a state and what follows).
- `writeLights()` is the single place where outputs are written. It contains the conflict monitor.
- `Debounced` supplies button presses.

Separating the table (what each state looks like) from the transitions (when to leave) keeps both short. Adding a state means one table row and one `case`.

If the conflict monitor ever sees car green and pedestrian green requested together, it sets `faulted` and the controller switches to flashing red on both sets of lights, a common fail-safe pattern. With the current table this cannot happen. The check exists so that a future edit to the table cannot silently create an unsafe state.

## 7. Setup

Select Arduino Uno, upload, open the Serial Monitor at 115200 baud. No libraries needed (`Debounce.h` is in the folder).

## 8. Code explanation

- The request is latched in `pedRequest` so a short press is never lost. It is cleared when `PED_WALK` starts.
- Presses during `PED_WALK` and `PED_FLASH` are ignored because people are already crossing.
- `PED_FLASH` computes the flashing phase from elapsed time, `(elapsed / 400) % 2`, so it needs no extra timer variable.
- The minimum green time stops a stream of presses from starving cars.

## 9. Testing and expected output

1. At power on: car green, pedestrian red. Serial shows `State: CAR_GREEN`.
2. Press the button within the first 8 s: `Pedestrian request latched` is printed and the D13 LED lights. The sequence starts only after 8 s.
3. Press after 8 s: the sequence starts immediately, with the states printed in the order given above.
4. Press during `PED_WALK`: nothing should be latched.
5. Fault test (needs an edit): temporarily change the table so a row has `carGreen` and `pedGreen` both true. Both red lights should flash.

## 10. Limitations

- Single crossing only. No sensors for stuck vehicles or pedestrians still on the road.
- Not a certified traffic controller. Real controllers use dual-channel monitoring in separate hardware.

## 11. Possible future improvements

- Add a second car direction (a junction) with a conflict matrix.
- Add a night mode using an LDR (flashing yellow).
- Add a buzzer for visually impaired users (tick during walk).

## Troubleshooting

- All LEDs flash red: the fail-safe is active. Press reset.
- A light is always dim: wrong resistor or LED on the wrong pin.
