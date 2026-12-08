# 23 Bluetooth Sensor Monitor (BLE)

Status: implemented, hardware test pending. Board: ESP32 DevKit V1 (core 3.x).

## 1. Overview

The ESP32 acts as a Bluetooth Low Energy (BLE) peripheral and exposes BME280 readings through the standard Environmental Sensing Service. A phone app can read the values or subscribe to notifications that arrive every 2 seconds.

## 2. Objective

- Learn the BLE GATT model: services, characteristics, descriptors and notifications.
- Use standard Bluetooth SIG UUIDs and data formats so any generic client can interpret the data.
- Handle connect and disconnect events correctly.

## 3. Hardware components

| Qty | Part |
|---|---|
| 1 | ESP32 DevKit V1 |
| 1 | BME280 breakout (3.3 V) |
| 1 | Phone with a BLE scanner app such as nRF Connect or LightBlue |

## 4. Wiring and pin configuration

| BME280 | ESP32 |
|---|---|
| SDA | GPIO21 |
| SCL | GPIO22 |
| VCC / GND | 3V3 / GND |

The onboard LED on GPIO2 turns on while a client is connected.

## 5. Working principle

BLE is a low-power radio protocol. A peripheral advertises its presence. A central (the phone) connects, and the two exchange data through GATT, a table of attributes. A service groups characteristics, and each characteristic holds one value with properties such as read and notify. The client writes to a descriptor called the Client Characteristic Configuration (CCC, UUID 0x2902) to turn notifications on.

This sketch uses the Environmental Sensing Service (0x181A) and these characteristics:

| UUID | Name | Format |
|---|---|---|
| 0x2A6E | Temperature | signed 16 bit, unit 0.01 degrees C |
| 0x2A6F | Humidity | unsigned 16 bit, unit 0.01 percent |
| 0x2A6D | Pressure | unsigned 32 bit, unit 0.1 Pa |

All multi-byte values are little-endian. For example 23.41 degrees C is sent as the integer 2341. Pressure of 1008.77 hPa is 100877 Pa, so 1008770 in units of 0.1 Pa.

This is BLE and not Bluetooth Classic. Classic Bluetooth serial (SPP) is not supported by iPhones, and it uses much more power. ESP32 chips with BLE and Classic exist, but ESP32-C3 and S3 are BLE only.

## 6. Software architecture

- `setupBle()` creates the server, the service and three characteristics, and starts advertising.
- `ServerCallbacks` sets flags when a client connects or disconnects. Advertising is restarted from `loop()` and not inside the callback, because blocking inside the BLE stack callback is unsafe.
- `publishReading()` converts floats to scaled integers and calls `notify()` only if a client is connected.
- Every 2 s `loop()` reads the sensor and publishes. A failed read leaves the old value but prints a warning.

## 7. Setup

1. Install ESP32 core 3.x and "Adafruit BME280 Library". The BLE library is part of the core.
2. Upload and open the Serial Monitor.
3. In nRF Connect, scan for `ESP32-EnvSensor`, connect, open the Environmental Sensing service, and tap the notify icon on each characteristic. Check the decoded value against the serial output.

## 8. Code explanation

- Values are sent as raw little-endian bytes, which is how the ESP32 stores them.
- The `BLE2902` descriptor lets clients enable notifications. In newer core versions this is handled automatically but the include remains valid.
- Because the characteristics are updated even with no client, a read from a newly connected phone gives the latest value at once.

## 9. Testing and expected output

Serial example (format only): `T=23.41 C  RH=49.2 %  P=1008.77 hPa  (client connected)`.

1. The scanner should list `ESP32-EnvSensor`.
2. Read each characteristic and decode. Temperature 2341 means 23.41 degrees C.
3. Enable notifications and check updates every 2 s.
4. Disconnect and reconnect. The board should resume advertising.
5. Move far away until the link drops and check recovery.

## 10. Limitations

- No pairing, encryption or authentication. Anyone in range can read values.
- Only one client at a time with this setup.
- The BLE and Wi-Fi radios share one antenna on the ESP32, so using both causes interference.

## 11. Possible future improvements

- Add a writable characteristic to set the sample interval.
- Require pairing with LE Secure Connections.
- Use deep sleep between samples to run from a battery.

## Troubleshooting

- Not visible in the scanner: check that the board is powered and on 2.4 GHz range, and reset it.
- Values look scrambled: the client may be reading raw bytes. Decode as little-endian.
