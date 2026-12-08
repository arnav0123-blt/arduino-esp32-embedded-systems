# 15 Infrared Obstacle Detection: bidirectional object counter

Status: implemented, hardware test pending. Board: Arduino Uno R3.

## 1. Overview

Two IR obstacle sensors are mounted side by side. The order in which they are blocked gives the direction of travel, so the sketch counts objects going in and out, such as people passing through a doorway. Each input is debounced and a state machine tracks the passage.

## 2. Objective

- Use digital sensor modules and understand active-low outputs.
- Build an event-sequence detector with a state machine.
- Handle abnormal cases (backing out, an object left in the beam).

## 3. Hardware components

| Qty | Part |
|---|---|
| 1 | Arduino Uno R3 |
| 2 | IR obstacle avoidance sensor modules (FC-51 style) |
| 1 | Active buzzer (optional) |
| 1 | Breadboard and wires |

## 4. Wiring and pin configuration

| Sensor A | Uno | Sensor B | Uno |
|---|---|---|---|
| VCC | 5V | VCC | 5V |
| GND | GND | GND | GND |
| OUT | D2 | OUT | D3 |

Buzzer +: D8 (buzzer - to GND). LED feedback uses the onboard LED on D13.

## 5. Working principle

Each module has an IR LED and an IR photodiode facing the same direction. If an object reflects enough light back, the photodiode current rises, an LM393 comparator trips, and OUT goes LOW. The trimmer sets the detection distance (roughly 2 to 30 cm for these modules; the real range depends on target colour and surface).

Dark and matte surfaces absorb IR and are detected at shorter range. Bright sunlight contains a lot of IR and can saturate the sensor, so these modules suit indoor use.

Direction detection: an object moving from A towards B breaks A first, then both, then clears A, then clears B.

```
Idle -> EnteringA -> BothFromA -> (both clear) -> count IN
Idle -> EnteringB -> BothFromB -> (both clear) -> count OUT
```

## 6. Software architecture

- `Debounced` (from `Debounce.h`) cleans both inputs (15 ms).
- `updatePass()` is a state machine with the states above plus `WaitClear`.
- A pass is only counted when both beams are clear at the end, so a half-way retreat is not counted. Those are tallied as `aborted`.
- A 3 second timeout moves to `WaitClear`, so an object parked in the beam cannot corrupt the next count.
- Feedback (LED and buzzer) uses a `millis()` deadline, not `delay()`.

## 7. Setup

1. Select Arduino Uno and upload. Open Serial Monitor at 115200 baud.
2. Adjust each module's trimmer until it detects your hand at the distance you want and does not trigger on the background.
3. Mount the sensors 3 to 5 cm apart, pointing slightly away from each other so one does not see the other's light.

## 8. Code explanation

- The modules pull OUT low when something is detected, so `Debounced` is created with `activeLow = true` and `active()` returns true while the beam is blocked.
- Signed difference `(int32_t)(now - feedbackUntilMs) >= 0` is used to compare against a deadline in a wrap-safe way. The deadline value 0 is used to mean "no feedback pending".
- Counts use `uint32_t`. The "inside" value is computed as a signed difference, so it can go negative if out-passes are counted first.

## 9. Testing and expected output

Output format: `IN   in=3  out=1  inside=2  aborted=0`.

1. Wave your hand from A to B at moderate speed. `IN` should print and the count increase.
2. Wave from B to A. `OUT` should print.
3. Put your hand in front of A only and pull it away. `aborted` should increase and neither count should change.
4. Hold a hand in front of both for more than 3 seconds, remove it, then do a normal pass. The normal pass should still count once.
5. Repeat each direction 20 times at different speeds and record how many passes were counted correctly in your own test log.

## 10. Limitations

- Two people passing together count as one. A very fast pass may break the beams too briefly to be debounced.
- Both sensors must be able to see the same passage, and the spacing must be less than the width of the object.
- IR modules are affected by sunlight and by surface colour.

## 11. Possible future improvements

- Use a time-of-flight sensor (VL53L0X) for a more reliable distance measurement.
- Store counts in EEPROM and add a reset button.
- Connect to Wi-Fi on an ESP32 and publish the occupancy count over MQTT.

## Troubleshooting

- Always blocked: the trimmer is set too sensitive or the sensor faces a nearby surface.
- Direction swapped: swap the sensors or the pins.
- Count missed on fast passes: reduce `DEBOUNCE_MS`.
