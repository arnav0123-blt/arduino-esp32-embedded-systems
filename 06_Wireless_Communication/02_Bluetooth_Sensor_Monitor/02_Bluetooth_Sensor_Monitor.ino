/*
  02_Bluetooth_Sensor_Monitor
  Board: ESP32 DevKit V1 (ESP32-WROOM-32), Arduino-ESP32 core 3.x

  Bluetooth Low Energy (BLE) GATT server that exposes the BME280 readings
  through the standard Environmental Sensing Service (0x181A):
    0x2A6E Temperature   sint16, unit 0.01 degC
    0x2A6F Humidity      uint16, unit 0.01 %
    0x2A6D Pressure      uint32, unit 0.1 Pa

  A phone app such as "nRF Connect" (Nordic) or "LightBlue" can connect, read
  the values and subscribe to notifications. Values update every 2 s.

  This is BLE, not Bluetooth Classic (SPP). BLE is what phones and most
  modern devices support for sensors, and it uses far less power.

  The link is not encrypted or authenticated. Anyone in range can read the
  values. That is acceptable for room temperature, not for private data.

  Libraries: BLEDevice (part of the ESP32 core), Adafruit BME280 Library.
  Wiring (3.3 V): BME280 SDA -> GPIO21, SCL -> GPIO22, VCC -> 3V3, GND -> GND
  The onboard LED (GPIO2) is on while a device is connected.
*/

#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include <Wire.h>
#include "EnvSensor.h"

#ifndef USE_SIMULATED_DATA
#define USE_SIMULATED_DATA 0
#endif

const int PIN_SDA = 21;
const int PIN_SCL = 22;
const int PIN_LED = 2;

const char* DEVICE_NAME = "ESP32-EnvSensor";
const uint32_t SAMPLE_INTERVAL_MS = 2000;

EnvSensor env;
BLEServer* bleServer = nullptr;
BLECharacteristic* tempChar = nullptr;
BLECharacteristic* humChar = nullptr;
BLECharacteristic* presChar = nullptr;

volatile bool deviceConnected = false;
volatile bool restartAdvertising = false;
uint32_t lastSampleMs = 0;

class ServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer*) override {
    deviceConnected = true;
  }
  void onDisconnect(BLEServer*) override {
    deviceConnected = false;
    restartAdvertising = true;  // restarted from loop(), not inside the callback
  }
};

BLECharacteristic* addCharacteristic(BLEService* service, uint16_t uuid) {
  BLECharacteristic* c = service->createCharacteristic(
      BLEUUID(uuid), BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  c->addDescriptor(new BLE2902());  // lets the client enable notifications
  return c;
}

void setupBle() {
  BLEDevice::init(DEVICE_NAME);
  bleServer = BLEDevice::createServer();
  bleServer->setCallbacks(new ServerCallbacks());

  BLEService* service = bleServer->createService(BLEUUID((uint16_t)0x181A));
  tempChar = addCharacteristic(service, 0x2A6E);
  humChar = addCharacteristic(service, 0x2A6F);
  presChar = addCharacteristic(service, 0x2A6D);
  service->start();

  BLEAdvertising* adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(BLEUUID((uint16_t)0x181A));
  adv->setScanResponse(true);
  BLEDevice::startAdvertising();
  Serial.printf("Advertising as \"%s\"\n", DEVICE_NAME);
}

// Values are sent as little-endian integers, the byte order BLE uses.
// The ESP32 is little-endian, so the bytes of the variable can be sent as is.
void publishReading(const EnvReading& r) {
  int16_t t = (int16_t)lroundf(r.tempC * 100.0f);
  uint16_t h = (uint16_t)lroundf(r.humidity * 100.0f);
  uint32_t p = (uint32_t)lroundf(r.pressureHpa * 1000.0f);  // hPa to units of 0.1 Pa

  tempChar->setValue((uint8_t*)&t, sizeof(t));
  humChar->setValue((uint8_t*)&h, sizeof(h));
  presChar->setValue((uint8_t*)&p, sizeof(p));
  if (deviceConnected) {
    tempChar->notify();
    humChar->notify();
    presChar->notify();
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED, OUTPUT);
  Wire.begin(PIN_SDA, PIN_SCL);
  Serial.println("02_Bluetooth_Sensor_Monitor (BLE)");
  if (!env.begin(USE_SIMULATED_DATA)) Serial.println("BME280 not found at 0x76 or 0x77, will retry.");
  if (env.isSimulated()) Serial.println("WARNING: simulated BME280 data");
  setupBle();
}

void loop() {
  uint32_t now = millis();
  digitalWrite(PIN_LED, deviceConnected ? HIGH : LOW);

  if (restartAdvertising) {
    restartAdvertising = false;
    delay(300);  // gives the BLE stack time to finish the disconnect
    BLEDevice::startAdvertising();
    Serial.println("Client disconnected, advertising again");
  }

  if ((uint32_t)(now - lastSampleMs) >= SAMPLE_INTERVAL_MS) {
    lastSampleMs = now;
    EnvReading r;
    if (!env.isPresent()) {
      env.begin(USE_SIMULATED_DATA);
    } else if (env.read(r)) {
      publishReading(r);
      Serial.printf("T=%.2f C  RH=%.1f %%  P=%.2f hPa  %s\n", r.tempC, r.humidity, r.pressureHpa,
                    deviceConnected ? "(client connected)" : "(no client)");
    } else {
      Serial.println("BME280 read failed, values not updated");
    }
  }
}
