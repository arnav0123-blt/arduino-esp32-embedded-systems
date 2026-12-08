# 13 Rain Detection System

Status: implemented, hardware test pending. Board: Arduino Uno R3.

## 1. Overview

A rain plate with an LM393 module is read once per second. The module is powered only while it is being read. A state machine with start and end delays turns noisy wetness readings into clean rain events (start time, duration, peak wetness), which are stored in a small ring buffer.

## 2. Objective

- Reduce sensor corrosion by power-gating.
- Turn a noisy analog signal into discrete events with debounce delays.
- Use a ring buffer for a bounded event history.

## 3. Hardware components

| Qty | Part |
|---|---|
| 1 | Arduino Uno R3 |
| 1 | Rain sensor plate and LM393 control module (FC-37 / YL-83 style) |
| 1 | LED and 220 ohm resistor |
| 1 | Breadboard and wires |

## 4. Wiring and pin configuration

| Module pin | Uno pin |
|---|---|
| VCC | D7 (powered from the pin, see below) |
| GND | GND |
| AO | A0 |
| DO | not connected |

| Output | Uno pin |
|---|---|
| Rain LED | D8 via 220 ohm (cathode to GND) |

Powering a module from a GPIO is only acceptable if the load is small. These modules draw about 10 to 20 mA (power LED, output LED, comparator, divider). The Uno recommends staying at or below 20 mA per pin (the absolute maximum is 40 mA). Check the current with a multimeter in series before relying on this. If it is higher, switch the module's supply with a transistor (for example a 2N2222 or a logic-level MOSFET driven from D7).

Keep the control module dry. Only the plate is meant to get wet.

## 5. Working principle

The plate has interleaved copper traces. Water between them lowers the resistance between the traces. The module forms a voltage divider with a fixed resistor, so AO falls as the plate gets wetter (about 1000 when dry and lower when wet on a 5 V Uno). The LM393 comparator on the module turns this into a digital output with a trimmer-set threshold, but this sketch uses AO because it gives a graded value.

Current through wet traces slowly corrodes them (electrolysis). Powering the plate for only about 20 ms each second cuts the on time to around 2 percent, which extends life considerably.

## 6. Software architecture

- `readRainRaw()` powers the module, waits 20 ms for it to settle, reads the ADC and switches power off.
- `ExponentialFilter` smooths the wetness percentage.
- `updateRainState()` is a four-state machine: `Dry`, `PendingStart`, `Raining`, `PendingEnd`.
  - Rain starts only after wetness stays above 20 percent for 3 s (ignores splashes and dew).
  - Rain ends only after wetness stays below 8 percent for 20 s (ignores a gap between drops).
- `recordEvent()` writes into `events[]` as a ring buffer of the last five events with `eventHead` and `eventCount`.

The start threshold is higher than the end threshold, which is hysteresis, so the state does not flip when wetness hovers near one value.

## 7. Setup

1. Select Arduino Uno and upload.
2. Measure your own dry and wet readings (open Serial Monitor, note `raw` when dry and when wet) and change `ADC_DRY` and `ADC_WET`. The defaults of 1000 and 300 are only starting guesses.

## 8. Code explanation

- The 20 ms `delay()` is the only blocking call, once per second, and is deliberate: the analog output needs time to settle after power up.
- Event durations are measured to the time the plate started drying, not to the end of the 20 s confirmation.
- Uptime is shown as `XhYmZs` because the Uno has no real-time clock.

## 9. Testing and expected output

Status line format: `raw=980  wetness=3%  state=dry`.

1. Dry plate: wetness near 0 and state `dry`.
2. Place a few drops of water on the plate. After 3 seconds of continued wetness: `RAIN STARTED`, LED on.
3. Wipe the plate dry. After about 20 seconds: `RAIN ENDED`, LED off.
4. Send `e` to print the event list. It should show one event with a duration close to the time you kept the plate wet.
5. A single quick splash that dries within 3 seconds must not start an event.

## 10. Limitations

- Detects the presence of water on the plate, not rainfall rate. A heater to evaporate water, a tilted plate and a drip shield are needed for a real rain sensor.
- Dew or condensation can look like rain.
- Time is uptime only, not clock time.

## 11. Possible future improvements

- Add a small heater to dry the plate and shorten the end delay.
- Replace with a tipping-bucket gauge and count tips using an interrupt for actual rainfall in millimetres.
- Save events to SD with a real-time clock (project 25 shows the logging pattern).

## Troubleshooting

- Wetness never changes: swap AO and DO, check that D7 is powering the module.
- Wetness stays high when dry: the plate is dirty or the module is damp.
