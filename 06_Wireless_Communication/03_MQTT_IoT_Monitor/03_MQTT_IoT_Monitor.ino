/*
  03_MQTT_IoT_Monitor
  Board: ESP32 DevKit V1 (ESP32-WROOM-32), Arduino-ESP32 core 3.x

  Publishes BME280 readings as JSON to an MQTT broker and listens for
  commands. Uses a last-will message so subscribers can tell when the board
  drops off the network.

  Topics (BASE is "esp32lab/<chip id>"):
    BASE/status         "online" / "offline"   retained, last will
    BASE/telemetry      JSON reading, every publish interval
    BASE/cmd/interval   payload = seconds (2 to 3600), changes publish rate
    BASE/cmd/led        payload = on | off | toggle
    BASE/cmd/publish    any payload, publishes immediately

  Try it with Mosquitto:
    mosquitto_sub -h <broker> -t "esp32lab/#" -v
    mosquitto_pub -h <broker> -t "esp32lab/<id>/cmd/led" -m on

  Setup: copy secrets.example.h to secrets.h and enter Wi-Fi and broker details.
  Plain MQTT on port 1883 is NOT encrypted. Use it on a trusted network, or
  switch to WiFiClientSecure and port 8883 with a certificate (see README).

  Libraries: "PubSubClient" by Nick O'Leary, Adafruit BME280 Library.
  Wiring (3.3 V): BME280 SDA -> GPIO21, SCL -> GPIO22, VCC -> 3V3, GND -> GND
  Onboard LED (GPIO2) is the command-controlled output.
*/

#include <WiFi.h>
#include <PubSubClient.h>
#include <Wire.h>
#include "EnvSensor.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Copy secrets.example.h to secrets.h and enter your Wi-Fi and MQTT details."
#endif

#ifndef USE_SIMULATED_DATA
#define USE_SIMULATED_DATA 0
#endif

const int PIN_SDA = 21;
const int PIN_SCL = 22;
const int PIN_LED = 2;

const uint32_t DEFAULT_PUBLISH_S = 10;
const uint32_t MIN_PUBLISH_S = 2;
const uint32_t MAX_PUBLISH_S = 3600;
const uint32_t WIFI_RETRY_MS = 10000;
const uint32_t MQTT_RETRY_MIN_MS = 2000;
const uint32_t MQTT_RETRY_MAX_MS = 60000;

WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);
EnvSensor env;

char baseTopic[48];
char topicStatus[64];
char topicTelemetry[64];
char topicCmdInterval[64];
char topicCmdLed[64];
char topicCmdPublish[64];
char clientId[32];

uint32_t publishIntervalMs = DEFAULT_PUBLISH_S * 1000UL;
uint32_t lastPublishMs = 0;
uint32_t lastWifiAttemptMs = 0;
uint32_t lastMqttAttemptMs = 0;
uint32_t mqttRetryMs = MQTT_RETRY_MIN_MS;
bool publishNow = false;
bool ledState = false;
uint32_t publishCount = 0;

void buildTopics() {
  uint64_t chip = ESP.getEfuseMac();
  snprintf(clientId, sizeof(clientId), "esp32lab-%04X%08X", (uint16_t)(chip >> 32), (uint32_t)chip);
  snprintf(baseTopic, sizeof(baseTopic), "esp32lab/%04X%08X", (uint16_t)(chip >> 32), (uint32_t)chip);
  snprintf(topicStatus, sizeof(topicStatus), "%s/status", baseTopic);
  snprintf(topicTelemetry, sizeof(topicTelemetry), "%s/telemetry", baseTopic);
  snprintf(topicCmdInterval, sizeof(topicCmdInterval), "%s/cmd/interval", baseTopic);
  snprintf(topicCmdLed, sizeof(topicCmdLed), "%s/cmd/led", baseTopic);
  snprintf(topicCmdPublish, sizeof(topicCmdPublish), "%s/cmd/publish", baseTopic);
}

void setLed(bool on) {
  ledState = on;
  digitalWrite(PIN_LED, on ? HIGH : LOW);
}

// Called by PubSubClient for every incoming message. The payload is not
// null-terminated, so it is copied into a bounded buffer first.
void onMessage(char* topic, byte* payload, unsigned int length) {
  char msg[24];
  unsigned int n = length < sizeof(msg) - 1 ? length : sizeof(msg) - 1;
  memcpy(msg, payload, n);
  msg[n] = '\0';
  Serial.printf("Received %s = \"%s\"\n", topic, msg);

  if (strcmp(topic, topicCmdInterval) == 0) {
    char* end = nullptr;
    long seconds = strtol(msg, &end, 10);
    if (end == msg || *end != '\0' || seconds < (long)MIN_PUBLISH_S || seconds > (long)MAX_PUBLISH_S) {
      Serial.println("Ignored: interval must be a whole number from 2 to 3600");
      return;
    }
    publishIntervalMs = (uint32_t)seconds * 1000UL;
    Serial.printf("Publish interval set to %ld s\n", seconds);
  } else if (strcmp(topic, topicCmdLed) == 0) {
    if (strcmp(msg, "on") == 0) setLed(true);
    else if (strcmp(msg, "off") == 0) setLed(false);
    else if (strcmp(msg, "toggle") == 0) setLed(!ledState);
    else Serial.println("Ignored: led command must be on, off or toggle");
  } else if (strcmp(topic, topicCmdPublish) == 0) {
    publishNow = true;
  }
}

void maintainWifi(uint32_t now) {
  if (WiFi.status() == WL_CONNECTED) return;
  if ((uint32_t)(now - lastWifiAttemptMs) < WIFI_RETRY_MS) return;
  lastWifiAttemptMs = now;
  Serial.println("Connecting to Wi-Fi...");
  WiFi.disconnect();
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
}

// One connection attempt at a time, with the wait doubling after each
// failure up to one minute so a dead broker is not flooded with requests.
void maintainMqtt(uint32_t now) {
  if (WiFi.status() != WL_CONNECTED || mqtt.connected()) return;
  if ((uint32_t)(now - lastMqttAttemptMs) < mqttRetryMs) return;
  lastMqttAttemptMs = now;

  Serial.printf("Connecting to MQTT broker %s:%d ...\n", MQTT_HOST, MQTT_PORT);
  bool ok;
  if (strlen(MQTT_USER) > 0) {
    ok = mqtt.connect(clientId, MQTT_USER, MQTT_PASSWORD, topicStatus, 1, true, "offline");
  } else {
    ok = mqtt.connect(clientId, nullptr, nullptr, topicStatus, 1, true, "offline");
  }
  if (!ok) {
    Serial.printf("MQTT failed, state %d. Retrying in %lu s\n", mqtt.state(), (unsigned long)(mqttRetryMs / 1000UL));
    mqttRetryMs = min(mqttRetryMs * 2, MQTT_RETRY_MAX_MS);
    return;
  }
  mqttRetryMs = MQTT_RETRY_MIN_MS;
  Serial.println("MQTT connected");
  mqtt.publish(topicStatus, "online", true);
  mqtt.subscribe(topicCmdInterval);
  mqtt.subscribe(topicCmdLed);
  mqtt.subscribe(topicCmdPublish);
}

void publishTelemetry() {
  EnvReading r;
  if (!env.read(r)) {
    Serial.println("BME280 read failed, nothing published");
    return;
  }
  char json[200];
  snprintf(json, sizeof(json),
           "{\"temp_c\":%.2f,\"humidity\":%.1f,\"pressure_hpa\":%.2f,\"led\":%s,"
           "\"simulated\":%s,\"uptime_s\":%lu,\"rssi\":%d,\"seq\":%lu}",
           r.tempC, r.humidity, r.pressureHpa, ledState ? "true" : "false",
           env.isSimulated() ? "true" : "false", (unsigned long)(millis() / 1000UL), WiFi.RSSI(),
           (unsigned long)publishCount);
  if (mqtt.publish(topicTelemetry, json)) {
    ++publishCount;
    Serial.printf("Published: %s\n", json);
  } else {
    Serial.println("Publish failed");
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED, OUTPUT);
  setLed(false);
  Wire.begin(PIN_SDA, PIN_SCL);
  Serial.println("03_MQTT_IoT_Monitor");
  if (!env.begin(USE_SIMULATED_DATA)) Serial.println("BME280 not found at 0x76 or 0x77. Telemetry disabled until it responds.");
  if (env.isSimulated()) Serial.println("WARNING: simulated BME280 data");

  buildTopics();
  Serial.printf("Base topic: %s\n", baseTopic);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(onMessage);
  mqtt.setBufferSize(512);
  lastWifiAttemptMs = millis() - WIFI_RETRY_MS;
  lastMqttAttemptMs = millis() - mqttRetryMs;
}

void loop() {
  uint32_t now = millis();
  maintainWifi(now);
  maintainMqtt(now);
  if (mqtt.connected()) mqtt.loop();

  if (mqtt.connected() && (publishNow || (uint32_t)(now - lastPublishMs) >= publishIntervalMs)) {
    lastPublishMs = now;
    publishNow = false;
    if (!env.isPresent()) env.begin(USE_SIMULATED_DATA);
    if (env.isPresent()) publishTelemetry();
  }
}
