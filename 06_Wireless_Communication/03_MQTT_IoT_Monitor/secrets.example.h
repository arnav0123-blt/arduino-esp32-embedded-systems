// Copy this file to secrets.h and fill in your own values.
// secrets.h is ignored by git. Never commit real credentials.
#pragma once

#define WIFI_SSID "your-network-name"
#define WIFI_PASSWORD "your-network-password"

// Broker on your local network (for example a Raspberry Pi running Mosquitto).
#define MQTT_HOST "192.168.1.50"
#define MQTT_PORT 1883
// Leave MQTT_USER empty ("") if the broker allows anonymous clients.
#define MQTT_USER ""
#define MQTT_PASSWORD ""
