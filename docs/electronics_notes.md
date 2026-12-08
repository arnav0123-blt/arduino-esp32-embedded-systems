# Electronics notes

Short references for the electronics used in this repository. Each project README links here instead of repeating the theory.

## Logic levels

| Board | Logic level | Pin tolerance |
|---|---|---|
| Arduino Uno R3 / Nano / Mega | 5 V | 5 V |
| ESP32 (all variants used here) | 3.3 V | 3.3 V only, not 5 V tolerant |

An Uno reads anything above about 3 V as HIGH, so 3.3 V sensor outputs (PIR, most I2C modules) can drive it directly. An ESP32 input that is driven above about 3.6 V can be damaged. A 5 V sensor output connected to an ESP32 therefore needs a divider or a level shifter.

## Voltage divider

```
Vin ---[R1]---+---[R2]--- GND
              |
             Vout
```

`Vout = Vin x R2 / (R1 + R2)`

Used in this repository:

| Project | Signal | R1 | R2 | Result |
|---|---|---|---|---|
| 17 Air quality | MQ-135 AO (up to 5 V) to ESP32 ADC | 10 kohm | 15 kohm | 5 V becomes 3.0 V |
| 21 Dashboard | HC-SR04 ECHO (5 V) to ESP32 GPIO | 1 kohm | 2 kohm | 5 V becomes 3.33 V |

A divider is suitable for slow or moderate speed signals. The source sees R1 + R2 as its load, and the input capacitance of the pin with the resistance forms a low-pass filter, which rounds fast edges. For fast buses (SPI at several MHz) or bidirectional lines such as I2C use a level shifter instead.

For the ADC the divider also changes the impedance seen by the converter. Keep the source impedance moderate (tens of kohm at most) and add a 100 nF capacitor from the pin to GND if readings are noisy.

## Level shifting

| Situation | Solution |
|---|---|
| 5 V output to 3.3 V input, one direction, slow | resistor divider |
| I2C between 5 V and 3.3 V | bidirectional MOSFET shifter (BSS138 based) |
| SPI at MHz speeds | 74LVC125 or 74HCT-series buffer, or a TXS0108E shifter |
| 3.3 V output to 5 V input | often works directly if the input threshold is below 3.3 V (check the datasheet), otherwise use a shifter |

Components in this repository needing attention on the ESP32:

| Component | Issue | Handling |
|---|---|---|
| HC-SR04 | ECHO is 5 V | divider, project 21 |
| MQ-135 | AO can reach 5 V | divider, project 17 |
| 5 V I2C LCD backpack | pulls SDA and SCL to 5 V | used with the Uno only |
| MPU6050 bare chip | 3.3 V | the GY-521 board has a regulator and 3.3 V logic pull-ups, so use it at 3.3 V on an ESP32 |
| microSD module | MISO level depends on the module | use a module with a regulator and level shifter, or power a bare module at 3.3 V |
| HC-SR501 PIR | output 3.3 V | direct connection is fine |

## LED current limiting

`R = (Vsupply - Vf) / I`. A red LED has Vf of about 2 V, a blue or white LED about 3 V. At 5 V with a 220 ohm resistor a red LED draws about 14 mA. At 3.3 V, a blue LED with 330 ohm draws only a few mA, which is enough for an indicator. An Uno pin should supply no more than about 20 mA continuously (40 mA is the absolute maximum) and the whole chip has a total limit. For the ESP32 keep indicator currents low and check the datasheet figures.

## Pull-up and pull-down resistors

A digital input that is connected to nothing floats and reads random values. A pull-up resistor holds it HIGH until a switch connects it to GND. Both boards have internal pull-ups (about 20 to 50 kohm on the Uno), enabled with `INPUT_PULLUP`. The ESP32 pins GPIO34 to GPIO39 have no internal pull-up or pull-down.

I2C needs external pull-ups, normally 2.2 to 10 kohm to the supply. Most breakout boards include them. Several boards in parallel lower the combined value, which is fine for a few boards.

## ADC notes

| | Uno | ESP32 |
|---|---|---|
| Resolution | 10 bit (0 to 1023) | 12 bit (0 to 4095) |
| Reference | 5 V supply by default | internal, input range depends on attenuation (about 0 to 3.1 V at 11 dB) |
| Linearity | good | poor near the ends, improved by factory calibration with `analogReadMilliVolts()` |
| Noise | low | high, average many readings |

The sketches average several readings and describe the result as relative unless it has been calibrated against a reference.

## Power

- A servo or motor must have its own supply when it draws more than the board's regulator can give. Join the grounds.
- Gas sensors with heaters (MQ series) draw about 150 mA each at 5 V and get hot.
- Decoupling: a 100 nF ceramic capacitor close to a sensor's supply pins reduces noise. A 10 to 100 uF capacitor at the supply of a servo prevents voltage dips.
- ESP32 Wi-Fi transmissions cause current peaks of several hundred mA. Use a good USB cable and port.

## Communication protocols used

| Protocol | Wires | Used in |
|---|---|---|
| GPIO digital | 1 | LED, buttons, PIR, IR, buzzer |
| ADC | 1 | LDR, soil, rain, sound, MQ sensors, TMP36 |
| PWM | 1 | LED brightness (projects 6 and 9), servo |
| One-wire (DHT22 timing protocol, Dallas 1-Wire) | 1 | projects 8 and 18 |
| I2C | 2 | BME280, MPU6050, OLED, LCD backpack, DS3231 |
| SPI | 4 | microSD |
| UART | 2 | serial monitor over USB |
| Wi-Fi, HTTP, MQTT, BLE | radio | projects 22 to 24 |
