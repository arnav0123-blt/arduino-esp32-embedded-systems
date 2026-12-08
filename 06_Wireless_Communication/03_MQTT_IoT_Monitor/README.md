# 24 MQTT-Based IoT Monitor

Status: implemented, hardware test pending. Board: ESP32 DevKit V1 (core 3.x).

## 1. Overview

The ESP32 publishes BME280 readings to an MQTT broker as JSON and accepts commands to change the publish interval, switch the onboard LED, or publish immediately. A last-will message reports when the board goes offline.

## 2. Objective

- Learn publish/subscribe messaging and why it differs from request/response HTTP.
- Use retained messages and last-will for device presence.
- Reconnect with back-off and validate every incoming command.

## 3. Hardware components

| Qty | Part |
|---|---|
| 1 | ESP32 DevKit V1 |
| 1 | BME280 breakout |
| 1 | An MQTT broker, for example Mosquitto on a Raspberry Pi or a computer |

## 4. Wiring and pin configuration

| BME280 | ESP32 |
|---|---|
| SDA | GPIO21 |
| SCL | GPIO22 |
| VCC / GND | 3V3 / GND |

The onboard LED on GPIO2 follows the `cmd/led` topic.

## 5. Working principle

MQTT is a lightweight protocol on TCP. Clients do not talk to each other. They connect to a broker, publish messages to topics (such as `esp32lab/ABCD1234/telemetry`), and subscribe to topics. The broker forwards each message to the subscribers. This decouples the sensor from whatever reads it.

Features used here:

| Feature | Purpose |
|---|---|
| Retained message | the broker keeps the last `status` value, so a new subscriber sees "online" or "offline" at once |
| Last will | the broker publishes `offline` on the board's behalf if the connection drops without a clean disconnect |
| QoS 0 for telemetry | readings are replaced by the next one, so losing one is acceptable |
| QoS 1 for the will | the will message is delivered at least once |

Topic layout: `esp32lab/<chip id>/status`, `.../telemetry`, `.../cmd/interval`, `.../cmd/led`, `.../cmd/publish`. The chip id comes from the MAC, so several boards can use the same broker.

## 6. Software architecture

- `maintainWifi()` and `maintainMqtt()` are non-blocking state checks. MQTT retries double the wait after each failure, from 2 s up to 60 s.
- `onMessage()` copies the payload into a bounded buffer, then compares the topic. The interval command is parsed with `strtol` and range checked (2 to 3600 s). Bad input is ignored with a message.
- `publishTelemetry()` builds JSON with `snprintf` into a fixed buffer. PubSubClient's default packet size is 256 bytes, so `setBufferSize(512)` is called.
- Topic strings are built once at start.

## 7. Setup

1. Library Manager: "PubSubClient" (Nick O'Leary) and "Adafruit BME280 Library".
2. Install a broker, for example `sudo apt install mosquitto mosquitto-clients`, and check it listens on your network (it listens only on localhost by default in recent versions, so a listener entry is needed in the Mosquitto configuration for remote clients).
3. Copy `secrets.example.h` to `secrets.h`, enter Wi-Fi and broker address.
4. Upload. The base topic is printed at start.
5. In a terminal: `mosquitto_sub -h <broker> -t "esp32lab/#" -v`. Send commands with `mosquitto_pub -h <broker> -t "esp32lab/<id>/cmd/led" -m on`.

## 8. Code explanation

- PubSubClient is simple and works on the ESP32. It is synchronous, so `mqtt.loop()` must run often, and it is the reason nothing in `loop()` blocks.
- `connect()` is passed the will topic, QoS 1, retain true and message `offline`. After connecting the sketch publishes a retained `online`.
- Commands are never assumed to be well formed. An unknown LED word or out-of-range interval is ignored.

## 9. Testing and expected output

Telemetry (format only): `{"temp_c":23.41,"humidity":49.2,"pressure_hpa":1008.77,"led":false,"simulated":false,"uptime_s":120,"rssi":-60,"seq":11}`.

1. Subscribe and check that `status` shows `online` immediately and telemetry arrives every 10 s.
2. Publish `on` and `off` to `cmd/led` and check the LED and the `led` field.
3. Publish `3` to `cmd/interval`. Telemetry should speed up. Publish `1` or `abc` and check it is rejected.
4. Power off the board and wait for the keep-alive timeout (about 15 seconds by default). `status` should change to `offline`.
5. Stop the broker and restart it. The board should reconnect on its own.

## 10. Limitations

- Plain MQTT on port 1883 is not encrypted, and credentials are sent in clear text. Use it on a trusted network. For anything else use TLS (`WiFiClientSecure`, port 8883, a CA certificate).
- Commands are not authenticated beyond broker access rules. Anyone who can publish to the topic can control the LED.
- No offline buffering. Readings during a network loss are dropped.

## 11. Possible future improvements

- Add TLS and per-device credentials with broker ACLs.
- Home Assistant MQTT discovery topics.
- Buffer readings in flash while offline and replay them.

## Troubleshooting

- `MQTT failed, state -2`: the broker is unreachable, check the address, port and firewall.
- `state 5`: connection refused (not authorised), check user and password.
- Messages missing: topic mismatch, subscribe to `esp32lab/#` first.
