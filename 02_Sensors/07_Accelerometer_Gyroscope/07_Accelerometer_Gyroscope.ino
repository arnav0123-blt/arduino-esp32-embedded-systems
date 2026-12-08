/*
  07_Accelerometer_Gyroscope
  Board: Arduino Uno R3 (I2C on A4 = SDA, A5 = SCL)

  Talks to an MPU6050 (GY-521 breakout) directly over I2C with the Wire
  library, no sensor library, so the register map is visible in the code.
  Estimates roll and pitch with a complementary filter that fuses the
  accelerometer (stable but noisy) with the gyroscope (smooth but drifting).
  Also detects free fall and impact events.

  Wiring (see README):
    GY-521 VCC -> 5V (the breakout has a 3.3 V regulator), GND -> GND
    SDA -> A4, SCL -> A5, AD0 -> GND (address 0x68), INT not used
    D13 -> onboard LED (event indicator)

  Output (Serial Plotter friendly), 115200 baud:
    roll,pitch,acc_roll,acc_pitch      angles in degrees
  Keep the board still for the first second after reset (gyro bias calibration).
  Yaw is not estimated: without a magnetometer it would drift without limit.
*/

#include <Wire.h>

const uint8_t MPU_ADDR = 0x68;
const uint8_t REG_SMPLRT_DIV = 0x19;
const uint8_t REG_CONFIG = 0x1A;
const uint8_t REG_GYRO_CONFIG = 0x1B;
const uint8_t REG_ACCEL_CONFIG = 0x1C;
const uint8_t REG_ACCEL_XOUT_H = 0x3B;
const uint8_t REG_PWR_MGMT_1 = 0x6B;
const uint8_t REG_WHO_AM_I = 0x75;

// Full-scale ranges chosen in setup: accel +/-4 g, gyro +/-500 deg/s.
const float ACCEL_LSB_PER_G = 8192.0f;
const float GYRO_LSB_PER_DPS = 65.5f;

const float ALPHA = 0.98f;             // weight of the gyro path in the filter
const uint16_t LOOP_PERIOD_US = 10000; // 100 Hz
const uint8_t PRINT_EVERY_N = 5;       // 20 Hz output
const uint16_t CAL_SAMPLES = 400;

const float FREE_FALL_G = 0.35f;       // total acceleration below this = falling
const uint16_t FREE_FALL_MS = 100;
const float IMPACT_G = 3.0f;           // above this = impact
const uint16_t EVENT_HOLD_MS = 1500;

struct RawSample {
  int16_t ax, ay, az, temp, gx, gy, gz;
};

float gyroBiasX = 0.0f, gyroBiasY = 0.0f;
float roll = 0.0f, pitch = 0.0f;
uint32_t lastLoopUs = 0;
uint8_t printDivider = 0;
uint32_t freeFallSinceMs = 0;
uint32_t eventUntilMs = 0;
uint32_t i2cErrors = 0;

bool writeReg(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool readReg(uint8_t reg, uint8_t& value) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(MPU_ADDR, (uint8_t)1) != 1) return false;
  value = Wire.read();
  return true;
}

// Reads the 14 consecutive registers starting at ACCEL_XOUT_H in one burst:
// accel X,Y,Z, temperature, gyro X,Y,Z. Each value is a big-endian int16.
bool readSample(RawSample& s) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(REG_ACCEL_XOUT_H);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(MPU_ADDR, (uint8_t)14) != 14) return false;
  int16_t* fields[7] = {&s.ax, &s.ay, &s.az, &s.temp, &s.gx, &s.gy, &s.gz};
  for (uint8_t i = 0; i < 7; ++i) {
    int16_t hi = Wire.read();
    int16_t lo = Wire.read();
    *fields[i] = (int16_t)((hi << 8) | (lo & 0xFF));
  }
  return true;
}

bool initSensor() {
  uint8_t id = 0;
  if (!readReg(REG_WHO_AM_I, id)) {
    Serial.println(F("MPU6050 not found on I2C. Check wiring and address."));
    return false;
  }
  // A genuine MPU6050 returns 0x68. Compatible clones may differ, so this is a warning only.
  if (id != 0x68) {
    Serial.print(F("Warning: WHO_AM_I = 0x"));
    Serial.println(id, HEX);
  }
  bool ok = writeReg(REG_PWR_MGMT_1, 0x01);   // wake up, clock from gyro X PLL
  ok &= writeReg(REG_SMPLRT_DIV, 9);          // 1 kHz / (1 + 9) = 100 Hz
  ok &= writeReg(REG_CONFIG, 0x03);           // low-pass filter about 44 Hz
  ok &= writeReg(REG_GYRO_CONFIG, 0x08);      // +/-500 deg/s
  ok &= writeReg(REG_ACCEL_CONFIG, 0x08);     // +/-4 g
  return ok;
}

// Averages the gyro at rest to find its zero-rate offset.
bool calibrateGyro() {
  Serial.println(F("Calibrating gyro, keep the board still..."));
  float sumX = 0.0f, sumY = 0.0f;
  float minX = 1e9f, maxX = -1e9f;
  uint16_t good = 0;
  for (uint16_t i = 0; i < CAL_SAMPLES; ++i) {
    RawSample s;
    if (readSample(s)) {
      float gx = s.gx / GYRO_LSB_PER_DPS;
      sumX += gx;
      sumY += s.gy / GYRO_LSB_PER_DPS;
      minX = min(minX, gx);
      maxX = max(maxX, gx);
      ++good;
    }
    delay(3);
  }
  if (good < CAL_SAMPLES / 2) return false;
  gyroBiasX = sumX / good;
  gyroBiasY = sumY / good;
  if (maxX - minX > 5.0f) {
    Serial.println(F("Warning: board moved during calibration, bias may be wrong. Reset to retry."));
  }
  Serial.print(F("Gyro bias X/Y (deg/s): "));
  Serial.print(gyroBiasX, 3);
  Serial.print('/');
  Serial.println(gyroBiasY, 3);
  return true;
}

void seedAnglesFromAccel() {
  RawSample s;
  if (!readSample(s)) return;
  float ax = s.ax / ACCEL_LSB_PER_G, ay = s.ay / ACCEL_LSB_PER_G, az = s.az / ACCEL_LSB_PER_G;
  roll = atan2f(ay, az) * RAD_TO_DEG;
  pitch = atan2f(-ax, sqrtf(ay * ay + az * az)) * RAD_TO_DEG;
}

void detectEvents(float totalG, uint32_t nowMs) {
  if (totalG < FREE_FALL_G) {
    if (freeFallSinceMs == 0) freeFallSinceMs = nowMs;
    if ((uint32_t)(nowMs - freeFallSinceMs) >= FREE_FALL_MS) {
      if (eventUntilMs == 0 || (int32_t)(nowMs - eventUntilMs) >= 0) Serial.println(F("EVENT: free fall"));
      eventUntilMs = nowMs + EVENT_HOLD_MS;
    }
  } else {
    freeFallSinceMs = 0;
  }
  if (totalG > IMPACT_G) {
    Serial.println(F("EVENT: impact"));
    eventUntilMs = nowMs + EVENT_HOLD_MS;
  }
  digitalWrite(13, (int32_t)(nowMs - eventUntilMs) < 0 && eventUntilMs != 0 ? HIGH : LOW);
}

void setup() {
  pinMode(13, OUTPUT);
  Serial.begin(115200);
  Wire.begin();
  Wire.setClock(400000);  // I2C fast mode
#if defined(WIRE_HAS_TIMEOUT)
  Wire.setWireTimeout(3000, true);  // do not hang forever if the bus locks up
#endif
  if (!initSensor() || !calibrateGyro()) {
    Serial.println(F("Initialisation failed. Halting."));
    while (true) {
      digitalWrite(13, !digitalRead(13));
      delay(200);
    }
  }
  seedAnglesFromAccel();
  lastLoopUs = micros();
}

void loop() {
  uint32_t nowUs = micros();
  if ((uint32_t)(nowUs - lastLoopUs) < LOOP_PERIOD_US) return;
  float dt = (nowUs - lastLoopUs) * 1e-6f;
  lastLoopUs = nowUs;

  RawSample s;
  if (!readSample(s)) {
    if (++i2cErrors % 50 == 1) Serial.println(F("I2C read error"));
    return;
  }

  float ax = s.ax / ACCEL_LSB_PER_G;
  float ay = s.ay / ACCEL_LSB_PER_G;
  float az = s.az / ACCEL_LSB_PER_G;
  float gx = s.gx / GYRO_LSB_PER_DPS - gyroBiasX;  // rotation about X changes roll
  float gy = s.gy / GYRO_LSB_PER_DPS - gyroBiasY;  // rotation about Y changes pitch

  // Angles implied by the direction of gravity alone.
  float accRoll = atan2f(ay, az) * RAD_TO_DEG;
  float accPitch = atan2f(-ax, sqrtf(ay * ay + az * az)) * RAD_TO_DEG;

  // Complementary filter: trust the integrated gyro for fast changes and the
  // accelerometer for the slow average, which cancels the gyro drift.
  roll = ALPHA * (roll + gx * dt) + (1.0f - ALPHA) * accRoll;
  pitch = ALPHA * (pitch + gy * dt) + (1.0f - ALPHA) * accPitch;

  float totalG = sqrtf(ax * ax + ay * ay + az * az);
  detectEvents(totalG, millis());

  if (++printDivider >= PRINT_EVERY_N) {
    printDivider = 0;
    Serial.print(roll, 1);
    Serial.print(',');
    Serial.print(pitch, 1);
    Serial.print(',');
    Serial.print(accRoll, 1);
    Serial.print(',');
    Serial.println(accPitch, 1);
  }
}
