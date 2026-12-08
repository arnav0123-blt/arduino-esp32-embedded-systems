/*
  01_WiFi_Weather_Server
  Board: ESP32 DevKit V1 (ESP32-WROOM-32), Arduino-ESP32 core 3.x

  Hosts a small web page on the local network. The page polls a JSON
  endpoint every 2 s and draws the current values and a temperature history.

    http://<ip-address>/            dashboard page
    http://<ip-address>/api/data    latest reading as JSON
    http://<ip-address>/api/history last 60 temperature samples as JSON
    http://esp32-weather.local/     if your system supports mDNS

  Setup: copy secrets.example.h to secrets.h and enter your Wi-Fi details.
  secrets.h is listed in .gitignore and must never be committed.

  The server has no authentication and no HTTPS. Use it on a trusted home
  network only and never forward its port to the internet.

  Libraries: WiFi, WebServer, ESPmDNS (all part of the ESP32 core),
  Adafruit BME280 Library.

  Wiring (3.3 V): BME280 SDA -> GPIO21, SCL -> GPIO22, VCC -> 3V3, GND -> GND
*/

#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Wire.h>
#include "EnvSensor.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Copy secrets.example.h to secrets.h and enter your Wi-Fi name and password."
#endif

#ifndef USE_SIMULATED_DATA
#define USE_SIMULATED_DATA 0
#endif

const int PIN_SDA = 21;
const int PIN_SCL = 22;
const char* HOSTNAME = "esp32-weather";

const uint32_t SAMPLE_INTERVAL_MS = 2000;
const uint32_t HISTORY_INTERVAL_MS = 5000;
const uint32_t WIFI_RETRY_MS = 10000;
const uint32_t WIFI_GIVE_UP_FOR_PORTAL_MS = 0;  // 0 = keep retrying forever
const uint8_t HISTORY_SIZE = 60;

WebServer server(80);
EnvSensor env;
EnvReading latest;

float history[HISTORY_SIZE];
uint8_t historyCount = 0;
uint8_t historyHead = 0;

uint32_t lastSampleMs = 0;
uint32_t lastHistoryMs = 0;
uint32_t lastWifiAttemptMs = 0;
bool serverStarted = false;
bool wasConnected = false;

// The page is stored in flash. A raw string literal avoids escaping quotes.
const char PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>ESP32 Weather</title>
<style>
body{font-family:system-ui,sans-serif;margin:0;padding:16px;background:#101418;color:#e6e6e6}
h1{font-size:1.1rem;font-weight:600;margin:0 0 12px}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(130px,1fr));gap:10px}
.card{background:#1b2128;border-radius:8px;padding:12px}
.label{font-size:.75rem;color:#8a96a3}.value{font-size:1.6rem;margin-top:4px}
canvas{width:100%;height:140px;background:#1b2128;border-radius:8px;margin-top:12px}
#status{font-size:.75rem;color:#8a96a3;margin-top:8px}.warn{color:#e5a63a}
</style></head><body>
<h1>ESP32 BME280 monitor</h1>
<div id="sim" class="warn"></div>
<div class="grid">
<div class="card"><div class="label">Temperature</div><div class="value" id="t">--</div></div>
<div class="card"><div class="label">Humidity</div><div class="value" id="h">--</div></div>
<div class="card"><div class="label">Pressure</div><div class="value" id="p">--</div></div>
</div>
<canvas id="c" width="600" height="140"></canvas>
<div id="status">connecting...</div>
<script>
const $=id=>document.getElementById(id);
async function update(){
  try{
    const d=await (await fetch('/api/data')).json();
    $('sim').textContent=d.simulated?'SIMULATED DATA':'';
    if(d.valid){$('t').textContent=d.temp_c.toFixed(1)+' °C';
      $('h').textContent=d.humidity.toFixed(0)+' %';
      $('p').textContent=d.pressure_hpa.toFixed(1)+' hPa';}
    else{$('t').textContent=$('h').textContent=$('p').textContent='no data';}
    $('status').textContent='uptime '+d.uptime_s+' s, Wi-Fi '+d.rssi+' dBm';
    const h=await (await fetch('/api/history')).json();draw(h.temp_c);
  }catch(e){$('status').textContent='connection lost';}
}
function draw(a){
  const c=$('c'),g=c.getContext('2d');g.clearRect(0,0,c.width,c.height);
  if(a.length<2)return;
  let mn=Math.min(...a),mx=Math.max(...a);if(mx-mn<1){mn-=.5;mx+=.5;}
  g.strokeStyle='#4aa3ff';g.lineWidth=2;g.beginPath();
  a.forEach((v,i)=>{const x=i*(c.width-1)/(a.length-1),y=c.height-8-(v-mn)/(mx-mn)*(c.height-16);
    i?g.lineTo(x,y):g.moveTo(x,y);});g.stroke();
  g.fillStyle='#8a96a3';g.font='12px sans-serif';
  g.fillText(mx.toFixed(1),4,12);g.fillText(mn.toFixed(1),4,c.height-2);
}
update();setInterval(update,2000);
</script></body></html>)HTML";

void handleRoot() {
  server.send(200, "text/html", PAGE);
}

void handleData() {
  char body[200];
  if (latest.valid) {
    snprintf(body, sizeof(body),
             "{\"valid\":true,\"simulated\":%s,\"temp_c\":%.2f,\"humidity\":%.1f,"
             "\"pressure_hpa\":%.2f,\"uptime_s\":%lu,\"rssi\":%d}",
             env.isSimulated() ? "true" : "false", latest.tempC, latest.humidity,
             latest.pressureHpa, (unsigned long)(millis() / 1000UL), WiFi.RSSI());
  } else {
    snprintf(body, sizeof(body),
             "{\"valid\":false,\"simulated\":%s,\"uptime_s\":%lu,\"rssi\":%d}",
             env.isSimulated() ? "true" : "false", (unsigned long)(millis() / 1000UL), WiFi.RSSI());
  }
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", body);
}

void handleHistory() {
  String body = "{\"temp_c\":[";
  for (uint8_t i = 0; i < historyCount; ++i) {
    uint8_t idx = (uint8_t)((historyHead + HISTORY_SIZE - historyCount + i) % HISTORY_SIZE);
    if (i) body += ',';
    body += String(history[idx], 2);
  }
  body += "]}";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", body);
}

void handleNotFound() {
  server.send(404, "text/plain", "Not found");
}

void startServer() {
  server.on("/", HTTP_GET, handleRoot);
  server.on("/api/data", HTTP_GET, handleData);
  server.on("/api/history", HTTP_GET, handleHistory);
  server.onNotFound(handleNotFound);
  server.begin();
  if (MDNS.begin(HOSTNAME)) MDNS.addService("http", "tcp", 80);
  serverStarted = true;
  Serial.print("Web server ready: http://");
  Serial.println(WiFi.localIP());
}

// Wi-Fi is handled as a small state machine. A dropped connection never
// blocks the sensor loop, the board retries every WIFI_RETRY_MS.
void maintainWifi(uint32_t now) {
  bool connected = WiFi.status() == WL_CONNECTED;
  if (connected && !wasConnected) {
    Serial.printf("Wi-Fi connected, IP %s, RSSI %d dBm\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
    if (!serverStarted) startServer();
  } else if (!connected && wasConnected) {
    Serial.println("Wi-Fi connection lost");
  }
  wasConnected = connected;

  if (!connected && (uint32_t)(now - lastWifiAttemptMs) >= WIFI_RETRY_MS) {
    lastWifiAttemptMs = now;
    Serial.println("Connecting to Wi-Fi...");
    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  }
}

void sampleSensor() {
  if (!env.read(latest) && !env.isPresent()) {
    env.begin(USE_SIMULATED_DATA);  // keep looking for the sensor
  }
}

void setup() {
  Serial.begin(115200);
  Serial.println("01_WiFi_Weather_Server");
  Wire.begin(PIN_SDA, PIN_SCL);
  if (!env.begin(USE_SIMULATED_DATA)) Serial.println("BME280 not found at 0x76 or 0x77, will retry.");
  if (env.isSimulated()) Serial.println("WARNING: simulated BME280 data");
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(HOSTNAME);
  WiFi.setAutoReconnect(true);
  lastWifiAttemptMs = millis() - WIFI_RETRY_MS;  // connect at once
}

void loop() {
  uint32_t now = millis();
  maintainWifi(now);
  if (serverStarted) server.handleClient();

  if ((uint32_t)(now - lastSampleMs) >= SAMPLE_INTERVAL_MS) {
    lastSampleMs = now;
    sampleSensor();
  }
  if (latest.valid && (uint32_t)(now - lastHistoryMs) >= HISTORY_INTERVAL_MS) {
    lastHistoryMs = now;
    history[historyHead] = latest.tempC;
    historyHead = (uint8_t)((historyHead + 1) % HISTORY_SIZE);
    if (historyCount < HISTORY_SIZE) ++historyCount;
  }
}
