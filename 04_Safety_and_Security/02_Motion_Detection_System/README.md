# 10 Motion Detection System (PIR)

Status: implemented, hardware test pending. Board: Arduino Uno R3.

## 1. Overview

A passive infrared (PIR) sensor drives an alarm with an exit delay, an armed state, an alarm state and a log of the last ten events. The PIR output is read with an interrupt, and the arming button and serial commands both control the system.

## 2. Objective

- Use an interrupt for event detection and pass the event safely to `loop()`.
- Build a small alarm state machine with an arming delay.
- Keep an event log in a ring buffer.

## 3. Hardware components

| Qty | Part |
|---|---|
| 1 | Arduino Uno R3 |
| 1 | HC-SR501 PIR module |
| 1 | Push button |
| 1 | LED and 220 ohm resistor |
| 1 | Active buzzer |

## 4. Wiring and pin configuration

| Part | Uno pin |
|---|---|
| PIR VCC / GND | 5V / GND |
| PIR OUT | D2 (INT0) |
| Arm button | D4 to GND, internal pull-up |
| Status LED | D8 via 220 ohm |
| Buzzer + | D9 |

The HC-SR501 output is 3.3 V when active, which an Uno reads as HIGH (above about 3 V). Set the module jumper to repeat trigger and turn both trimmers (time and sensitivity) to a low setting for testing.

## 5. Working principle

A PIR sensor contains a pyroelectric element that produces a signal when the infrared radiation falling on it changes. A segmented lens divides the field of view into zones, so a warm body moving from one zone to another changes the signal. It detects movement of warm objects, not presence, and a still person is not seen.

After power on the module needs about 30 to 60 seconds to settle, during which its output is unreliable. The module also holds its output HIGH for the time set on its trimmer after each trigger.

## 6. Software architecture

- States: `Warmup`, `Disarmed`, `ExitDelay`, `Armed`, `Alarm`.
- `isrPir()` only stores `millis()` and sets a flag. The 32-bit timestamp is copied with interrupts disabled in `handleMotion()`, since a 32-bit read on an 8-bit AVR is not atomic.
- A 2 second re-trigger lockout ignores repeats after one accepted motion.
- `eventLog[]` is a ring buffer of 10 events printed with `l`.
- Serial commands: `a` arm, `d` disarm, `l` list, `s` status.

## 7. Setup

Select Arduino Uno and upload. No extra libraries. Open the Serial Monitor at 115200 baud and wait for the 30 s warm-up to finish.

## 8. Code explanation

- Motion during `ExitDelay` is discarded when arming completes, so walking away does not trigger the alarm.
- The alarm lasts 10 s and then the system returns to `Armed`, so it keeps watching.
- The LED pattern shows state: slow blink in warm-up, fast blink while exiting, steady when armed, rapid blink in alarm.

## 9. Testing and expected output

1. After 30 s the serial monitor shows `State: DISARMED`.
2. Wave a hand: `Motion at HH:MM:SS` (uptime) appears and the event is logged, even when disarmed.
3. Press the button: `arming, leave the area`, then `ARMED` after 10 s.
4. Move in front of the sensor: `ALARM`, buzzer pulses for 10 s, then back to `ARMED`.
5. Press the button to disarm and send `l` to see the event list.

## 10. Limitations

- PIR sensors give false alarms from heat sources, sunlight, air currents and pets.
- Time is shown as uptime, because there is no clock.
- No tamper detection, no battery backup.

## 11. Possible future improvements

- Add a DS3231 clock to log real times.
- Use a second sensor type (for example a door contact) and require both for an alarm.
- Send alerts through an ESP32 over MQTT.

## Troubleshooting

- Constant triggering: still in warm-up, or the sensor faces a heater or window.
- No triggers: check the OUT wire is on D2, since only D2 and D3 support the interrupt used.
