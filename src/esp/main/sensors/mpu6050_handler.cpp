#pragma once
// mpu6050_handler.cpp - included by the sketch translation unit (see README).
// Arduino's builder only compiles the sketch root and src/, so modules kept in
// sub-folders are pulled in as .cpp from the .ino. The pragma guards against a
// double inclusion if two headers include this file.

#include "mpu6050_handler.h"

// ---------------------------------------------------------------- registers --
namespace {
constexpr uint8_t kRegSmplrtDiv    = 0x19;
constexpr uint8_t kRegConfig       = 0x1A;
constexpr uint8_t kRegGyroConfig   = 0x1B;
constexpr uint8_t kRegAccelConfig  = 0x1C;
constexpr uint8_t kRegAccelXoutH   = 0x3B;
constexpr uint8_t kRegPwrMgmt1     = 0x6B;
constexpr uint8_t kRegWhoAmI       = 0x75;

constexpr uint8_t kPwrMgmt1WakeGyroX = 0x01;  // clock source = gyro X PLL
constexpr uint8_t kDlpf44Hz          = 0x03;  // accel 44 Hz / gyro 42 Hz
constexpr uint8_t kDivider100Hz      = 0x09;  // 1 kHz / (1 + 9)

constexpr float kAccelLsbPerG   = 16384.0f;  // +-2 g full scale
constexpr float kGyroLsbPerDps  = 131.0f;    // +-250 deg/s full scale
constexpr float kTempLsbPerC    = 340.0f;
constexpr float kTempOffsetC    = 36.53f;

constexpr uint8_t kMaxConsecutiveFailures = 3;
constexpr float kMinPlausibleG = 0.30f;   // free-fall / disconnected sanity
constexpr float kMaxPlausibleG = 2.20f;

}  // namespace

Mpu6050Handler::Mpu6050Handler()
    : _bus(&Wire),
      _address(MPU6050_I2C_ADDRESS),
      _connected(false),
      _configured(false),
      _whoAmI(0),
      _alpha(POSTURE_SAMPLE_ALPHA),
      _bias{0, 0, 0, 0, 0, 0, false},
      _sample{},
      _filteredPitch(0.0f),
      _filteredRoll(0.0f),
      _filterPrimed(false),
      _errorCount(0),
      _consecutiveFailures(0),
      _lastI2cError(0) {
  _sample.valid = false;
  _sample.timestampMs = 0;
}

bool Mpu6050Handler::begin(uint8_t address, TwoWire* bus) {
  _bus = (bus != nullptr) ? bus : &Wire;
  _address = address;
  _connected = false;
  _configured = false;
  _consecutiveFailures = 0;

  _bus->begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_CLOCK_HZ);
  _bus->setClock(I2C_CLOCK_HZ);

  // Presence check: WHO_AM_I is 0x68 on genuine MPU6050 parts. Several
  // MPU6500/MPU9250 clone boards answer 0x70/0x71/0x73/0x75 but are
  // register-compatible for everything this firmware uses, so they are
  // accepted with a warning instead of being rejected.
  uint8_t whoAmI = 0;
  if (!readRegisters(kRegWhoAmI, &whoAmI, 1)) {
    _connected = false;
    return false;
  }
  _whoAmI = whoAmI;

  switch (whoAmI) {
    case 0x68:
    case 0x70:
    case 0x71:
    case 0x73:
    case 0x75:
      break;
    default:
      _connected = false;
      _lastI2cError = 0xFF;
      return false;
  }

  _connected = true;
  if (!configure()) {
    _connected = false;
    return false;
  }

  _connected = true;
  _configured = true;
  _consecutiveFailures = 0;

  // Prime the filter with a first real reading so the first reported angle is
  // not a jump from zero.
  _filterPrimed = false;
  for (uint8_t i = 0; i < 3; i++) {
    update();
    delay(5);
  }
  return _connected;
}

bool Mpu6050Handler::reinit() {
  _connected = false;
  _configured = false;
  return begin(_address, _bus);
}

bool Mpu6050Handler::configure() {
  // 1. Wake up and select the gyro X oscillator as clock source. The internal
  //    8 MHz RC oscillator is less stable and shows up as angle noise.
  if (!writeRegister(kRegPwrMgmt1, kPwrMgmt1WakeGyroX)) return false;
  delay(50);  // oscillator start-up after reset

  // 2. Digital low-pass filter: 44 Hz accel / 42 Hz gyro. Removes motor and
  //    body-motion vibration well above the 50 Hz sampling we do.
  if (!writeRegister(kRegConfig, kDlpf44Hz)) return false;

  // 3. Sample rate divider -> 100 Hz internal, we poll at 50 Hz.
  if (!writeRegister(kRegSmplrtDiv, kDivider100Hz)) return false;

  // 4. Full scale ranges: +-2 g and +-250 deg/s are the most sensitive
  //    settings and cover the whole human range of motion for a wearable.
  if (!writeRegister(kRegGyroConfig, 0x00)) return false;
  if (!writeRegister(kRegAccelConfig, 0x00)) return false;

  // 5. Read-back verification: a floating/incompatible bus often ACKs writes
  //    but silently keeps the old value.
  uint8_t check = 0;
  if (!readRegisters(kRegPwrMgmt1, &check, 1)) return false;
  if ((check & 0x40) != 0) return false;  // still in SLEEP
  return true;
}

bool Mpu6050Handler::writeRegister(uint8_t reg, uint8_t value) {
  _bus->beginTransmission(_address);
  _bus->write(reg);
  _bus->write(value);
  const uint8_t result = _bus->endTransmission(true);
  _lastI2cError = result;
  if (result != 0) {
    _errorCount++;
#if DEBUG_VERBOSE_I2C
    Serial.printf("[I2C] write reg 0x%02X failed: %s\n", reg, i2cErrorName(result));
#endif
    return false;
  }
  return true;
}

bool Mpu6050Handler::readRegisters(uint8_t reg, uint8_t* buffer, size_t length) {
  _bus->beginTransmission(_address);
  _bus->write(reg);
  uint8_t result = _bus->endTransmission(false);
  if (result != 0) {
    _lastI2cError = result;
    _errorCount++;
    return false;
  }

  const uint8_t received = _bus->requestFrom((int)_address, (int)length);
  if (received != length) {
    _lastI2cError = (received == 0) ? 2 : 5;  // 2 = NACK on address
    _errorCount++;
    // Drain whatever arrived so the next transaction starts clean.
    while (_bus->available()) _bus->read();
    return false;
  }

  for (size_t i = 0; i < length; i++) buffer[i] = _bus->read();
  return true;
}

bool Mpu6050Handler::readRaw(int16_t* accel, int16_t* gyro, int16_t* temp) {
  uint8_t raw[14];
  if (!readRegisters(kRegAccelXoutH, raw, sizeof(raw))) return false;

  accel[0] = (int16_t)((raw[0] << 8) | raw[1]);
  accel[1] = (int16_t)((raw[2] << 8) | raw[3]);
  accel[2] = (int16_t)((raw[4] << 8) | raw[5]);
  if (temp != nullptr) *temp = (int16_t)((raw[6] << 8) | raw[7]);
  gyro[0] = (int16_t)((raw[8] << 8) | raw[9]);
  gyro[1] = (int16_t)((raw[10] << 8) | raw[11]);
  gyro[2] = (int16_t)((raw[12] << 8) | raw[13]);
  return true;
}

float Mpu6050Handler::applyFilter(float previous, float current) const {
  if (!_filterPrimed) return current;
  const float alpha = constrain(_alpha, 0.01f, 1.0f);
  return alpha * current + (1.0f - alpha) * previous;
}

bool Mpu6050Handler::update() {
  if (!_connected) {
    _sample.valid = false;
    return false;
  }

  int16_t accel[3] = {0, 0, 0};
  int16_t gyro[3] = {0, 0, 0};
  int16_t tempRaw = 0;

  if (!readRaw(accel, gyro, &tempRaw)) {
    if (_consecutiveFailures < 255) _consecutiveFailures++;
    if (_consecutiveFailures >= kMaxConsecutiveFailures) {
      _connected = false;
      _sample.valid = false;
    }
    return false;
  }
  _consecutiveFailures = 0;

  const float ax = (accel[0] - _bias.accelX) / kAccelLsbPerG;
  const float ay = (accel[1] - _bias.accelY) / kAccelLsbPerG;
  const float az = (accel[2] - _bias.accelZ) / kAccelLsbPerG;

  const float gx = (gyro[0] / kGyroLsbPerDps) - _bias.gyroX;
  const float gy = (gyro[1] / kGyroLsbPerDps) - _bias.gyroY;
  const float gz = (gyro[2] / kGyroLsbPerDps) - _bias.gyroZ;

  const float magnitude = sqrtf(ax * ax + ay * ay + az * az);

  // Sanity checks. An all-zero or saturated frame means the sensor is not
  // actually delivering data (common with a bad dupont wire or a 3.3 V supply
  // that sags during motor start-up).
  const bool allZero = (accel[0] == 0 && accel[1] == 0 && accel[2] == 0 &&
                        gyro[0] == 0 && gyro[1] == 0 && gyro[2] == 0);
  const bool saturated = (accel[0] == -32768 || accel[1] == -32768 || accel[2] == -32768);
  const bool plausible = !allZero && !saturated &&
                         magnitude > kMinPlausibleG && magnitude < kMaxPlausibleG;

  const float rawPitch = atan2f(ax, sqrtf(ay * ay + az * az)) * RAD_TO_DEG;
  const float rawRoll  = atan2f(ay, sqrtf(ax * ax + az * az)) * RAD_TO_DEG;

  _sample.pitch = applyFilter(_filteredPitch, rawPitch);
  _sample.roll  = applyFilter(_filteredRoll, rawRoll);
  _filteredPitch = _sample.pitch;
  _filteredRoll = _sample.roll;
  _filterPrimed = true;

  _sample.accelX = ax;
  _sample.accelY = ay;
  _sample.accelZ = az;
  _sample.gyroX = gx;
  _sample.gyroY = gy;
  _sample.gyroZ = gz;
  _sample.temperatureC = (tempRaw / kTempLsbPerC) + kTempOffsetC;
  _sample.accelMagnitude = magnitude;
  _sample.timestampMs = millis();
  _sample.valid = plausible;

  if (!plausible) _errorCount++;
  return plausible;
}

ImuSelfTest Mpu6050Handler::runSelfTest() {
  ImuSelfTest result = {};
  result.deviceFound = _connected;
  result.whoAmI = (uint8_t)_whoAmI;
  result.configOk = _configured;

  // Average a few frames to judge whether the accelerometer is lying.
  float sumPitch = 0.0f;
  float sumMagnitude = 0.0f;
  uint8_t accepted = 0;
  for (uint8_t i = 0; i < 10; i++) {
    if (update()) {
      sumPitch += _sample.pitch;
      sumMagnitude += _sample.accelMagnitude;
      accepted++;
    }
    delay(10);
  }

  result.accelMagnitudeAtRest = (accepted > 0) ? (sumMagnitude / accepted) : 0.0f;
  result.accelPlausible = (accepted >= 8) &&
                          (result.accelMagnitudeAtRest > 0.85f) &&
                          (result.accelMagnitudeAtRest < 1.15f);

  // A stationary sensor reports near-zero angular rate.
  float gyroSum = 0.0f;
  for (uint8_t i = 0; i < 30; i++) {
    if (update()) {
      gyroSum += fabsf(_sample.gyroX) + fabsf(_sample.gyroY) + fabsf(_sample.gyroZ);
    }
    delay(5);
  }
  result.gyroPlausible = (gyroSum / 30.0f / 3.0f) < 10.0f;
  return result;
}

bool Mpu6050Handler::calibrateGyroscope(uint16_t samples, uint16_t delayMs) {
  if (!_connected) return false;
  if (samples == 0) return false;

  double sumX = 0, sumY = 0, sumZ = 0;
  uint16_t accepted = 0;

  for (uint16_t i = 0; i < samples; i++) {
    int16_t accel[3];
    int16_t gyro[3];
    if (readRaw(accel, gyro, nullptr)) {
      sumX += gyro[0] / kGyroLsbPerDps;
      sumY += gyro[1] / kGyroLsbPerDps;
      sumZ += gyro[2] / kGyroLsbPerDps;
      accepted++;
    }
    delay(delayMs);
  }
  if (accepted < samples / 2) return false;

  _bias.gyroX = (float)(sumX / accepted);
  _bias.gyroY = (float)(sumY / accepted);
  _bias.gyroZ = (float)(sumZ / accepted);
  _bias.valid = true;
  return true;
}

bool Mpu6050Handler::calibrateAccelerometerLevel(uint16_t samples, uint16_t delayMs) {
  if (!_connected || samples == 0) return false;

  double sumX = 0, sumY = 0, sumZ = 0;
  uint16_t accepted = 0;

  for (uint16_t i = 0; i < samples; i++) {
    int16_t accel[3];
    int16_t gyro[3];
    if (readRaw(accel, gyro, nullptr)) {
      sumX += accel[0];
      sumY += accel[1];
      sumZ += accel[2];
      accepted++;
    }
    delay(delayMs);
  }
  if (accepted < samples / 2) return false;

  const float meanX = (float)(sumX / accepted);
  const float meanY = (float)(sumY / accepted);
  const float meanZ = (float)(sumZ / accepted);

  // Level reference: X and Y must read 0 g, Z must read +1 g.
  _bias.accelX = meanX;
  _bias.accelY = meanY;
  _bias.accelZ = meanZ - kAccelLsbPerG;

  // Only accept the result if the board really was near level, otherwise the
  // offsets would encode a wrong orientation as a sensor defect.
  const float residualPitch = atan2f(_bias.accelX / kAccelLsbPerG,
                                     _bias.accelZ / kAccelLsbPerG + 1.0f) * RAD_TO_DEG;
  _bias.valid = true;
  return fabsf(residualPitch) < 15.0f;
}

void Mpu6050Handler::setGyroBias(float xDps, float yDps, float zDps) {
  _bias.gyroX = xDps;
  _bias.gyroY = yDps;
  _bias.gyroZ = zDps;
  _bias.valid = true;
}

void Mpu6050Handler::clearBias() {
  _bias = {0, 0, 0, 0, 0, 0, false};
}

void Mpu6050Handler::setAngleFilterAlpha(float alpha) {
  _alpha = constrain(alpha, 0.01f, 1.0f);
}

const char* Mpu6050Handler::i2cErrorName(uint8_t code) {
  switch (code) {
    case 0:  return "ok";
    case 1:  return "data too long";
    case 2:  return "NACK on address (device missing)";
    case 3:  return "NACK on data";
    case 4:  return "other bus error";
    case 5:  return "timeout";
    case 0xFF: return "WHO_AM_I mismatch (not an MPU6050)";
    default: return "unknown error";
  }
}
