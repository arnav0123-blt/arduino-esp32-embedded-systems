# 22 ESP32 Wi-Fi Weather Server

Status: implemented, hardware test pending. Board: ESP32 DevKit V1 (core 3.x).

## 1. Overview

The ESP32 joins your Wi-Fi network and runs a small web server. A dashboard page, served from flash, polls a JSON endpoint every 2 seconds and shows temperature, humidity, pressure and a history graph from a BME280.

## 2. Objective

- Understand HTTP request and response on a microcontroller.
- Serve a static page and a JSON API, and separate them.
- Handle Wi-Fi loss without blocking the sensor loop.

## 3. Hardware components

| Qty | Part |
|---|---|
| 1 | ESP32 DevKit V1 |
| 1 | BME280 breakout (3.3 V) |
| 1 | Breadboard and wires |

## 4. Wiring and pin configuration

| BME280 | ESP32 |
|---|---|
| SDA | GPIO21 |
| SCL | GPIO22 |
| VCC / GND | 3V3 / GND |

## 5. Working principle

The browser requests `/` and gets the HTML, which includes JavaScript. The script calls `fetch('/api/data')` and `fetch('/api/history')` every 2 s, so only small JSON documents (about 150 bytes) cross the network after the first load, and the page updates without reloading.

HTTP is a text protocol on TCP port 80. The ESP32 `WebServer` library parses the request, matches the path to a handler and sends a response. `handleClient()` must be called often, which is why nothing else in `loop()` blocks.

mDNS lets other devices find the board by name (`esp32-weather.local`) without knowing its IP. Support depends on the client's operating system.

## 6. Software architecture

- `maintainWifi()` reconnects every 10 s without blocking and starts the server when the first connection succeeds.
- `sampleSensor()` runs every 2 s, history is a 60-entry ring buffer sampled every 5 s.
- `handleRoot()`, `handleData()` and `handleHistory()` are the three endpoints. JSON is built with `snprintf` and a `String`, so no JSON library is required.
- The page is a raw string in flash (`PROGMEM`).

## 7. Setup

1. Install the ESP32 core 3.x and "Adafruit BME280 Library".
2. Copy `secrets.example.h` to `secrets.h` and enter your SSID and password. `secrets.h` is in `.gitignore`.
3. Upload and open the Serial Monitor at 115200 baud. The IP address is printed once connected.
4. Open `http://<ip>/` from a device on the same network. The ESP32 supports 2.4 GHz Wi-Fi only.

## 8. Code explanation

- `Cache-Control: no-store` stops the browser showing stale JSON.
- If the BME280 read fails, `/api/data` returns `"valid":false`, and the page shows "no data" instead of the last good values.
- When built with `USE_SIMULATED_DATA` set to 1, the JSON includes `"simulated":true` and the page shows a warning.

## 9. Testing and expected output

Example JSON (format only): `{"valid":true,"simulated":false,"temp_c":23.41,"humidity":49.2,"pressure_hpa":1008.77,"uptime_s":314,"rssi":-58}`.

1. Open `/api/data` in a browser and check the fields.
2. Open `/` and check numbers match the sensor and update every 2 s.
3. Run `curl http://<ip>/api/data` from a computer.
4. Turn off the router briefly. The serial monitor should show the loss and a reconnect later, and the page should recover.
5. Request `/nothing` and check for a 404.

## 10. Limitations

- No authentication and no HTTPS. Anyone on the network can read the data. Do not expose the port to the internet.
- `WebServer` handles one request at a time.
- The graph resets on reboot because history is only in RAM.

## 11. Possible future improvements

- Use `ESPAsyncWebServer`, add HTTP basic auth, or serve over HTTPS.
- Add a Wi-Fi provisioning portal instead of hard-coded credentials.
- Store history in LittleFS.

## Troubleshooting

- Compile error about `secrets.h`: copy `secrets.example.h` to `secrets.h` first.
- Cannot connect: 5 GHz networks are not supported, check the SSID and password.
- Page loads but no data: browser blocked mixed content, use `http://`.
