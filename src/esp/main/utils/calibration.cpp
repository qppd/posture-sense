#pragma once
// calibration.cpp - included by the sketch translation unit.

#include "calibration.h"

namespace {
constexpr uint32_t kCalibrationMagic = 0x504F5354UL;  // "POST"
constexpr uint16_t kCalibrationVersion = 1;
constexpr const char* kNvsKey = "cal";

void setMessage(char* message, size_t messageLen, const char* text) {
  if (message == nullptr || messageLen == 0) return;
  snprintf(message, messageLen, "%s", text);
}
}  // namespace

CalibrationStore::CalibrationStore() : _ready(false) {}

bool CalibrationStore::begin(const char* nameSpace) {
  const char* ns = (nameSpace != nullptr) ? nameSpace : "posture";
  _ready = _prefs.begin(ns, false);
  return _ready;
}

uint32_t CalibrationStore::computeChecksum(const StoredCalibration& record) {
  const uint8_t* bytes = reinterpret_cast<const uint8_t*>(&record);
  const size_t length = offsetof(StoredCalibration, checksum);
  uint32_t sum = 0x811C9DC5UL;  // FNV-1a 32 bit
  for (size_t i = 0; i < length; i++) {
    sum ^= bytes[i];
    sum *= 0x01000193UL;
  }
  return sum;
}

bool CalibrationStore::load(StoredCalibration& out) {
  if (!_ready) return false;
  if (_prefs.getBytesLength(kNvsKey) != sizeof(StoredCalibration)) return false;

  StoredCalibration record = {};
  const size_t read = _prefs.getBytes(kNvsKey, &record, sizeof(record));
  if (read != sizeof(record)) return false;
  if (record.magic != kCalibrationMagic) return false;
  if (record.version != kCalibrationVersion) return false;
  if (record.checksum != computeChecksum(record)) return false;

  out = record;
  return true;
}

bool CalibrationStore::save(const StoredCalibration& in) {
  if (!_ready) return false;
  StoredCalibration record = in;
  record.magic = kCalibrationMagic;
  record.version = kCalibrationVersion;
  record.checksum = computeChecksum(record);
  return _prefs.putBytes(kNvsKey, &record, sizeof(record)) == sizeof(record);
}

void CalibrationStore::clear() {
  if (!_ready) return;
  _prefs.remove(kNvsKey);
}

bool CalibrationStore::hasStored() {
  if (!_ready) return false;
  return _prefs.isKey(kNvsKey);
}

CalibrationOutcome captureNeutralPosture(Mpu6050Handler& imu, PostureBaseline& out,
                                         uint16_t samples, uint16_t intervalMs,
                                         uint32_t timeoutMs, char* message,
                                         size_t messageLen) {
  if (!imu.isConnected()) {
    setMessage(message, messageLen, "sensor not connected");
    return CALIBRATION_ERR_NOT_CONNECTED;
  }
  if (samples < 10) {
    setMessage(message, messageLen, "need at least 10 samples");
    return CALIBRATION_ERR_NO_SAMPLES;
  }

  const uint32_t startedMs = millis();
  uint16_t attempts = 0;
  uint16_t accepted = 0;
  double sumPitch = 0.0, sumRoll = 0.0;
  double sumPitchSq = 0.0, sumRollSq = 0.0;
  double sumGyroAbs = 0.0;

  while (attempts < samples) {
    if (millis() - startedMs > timeoutMs) {
      setMessage(message, messageLen, "timeout - sensor did not deliver data");
      return CALIBRATION_ERR_TIMEOUT;
    }

    if (imu.update()) {
      const ImuSample& sample = imu.sample();
      accepted++;
      sumPitch += sample.pitch;
      sumRoll += sample.roll;
      sumPitchSq += (double)sample.pitch * sample.pitch;
      sumRollSq += (double)sample.roll * sample.roll;
      sumGyroAbs += fabsf(sample.gyroX) + fabsf(sample.gyroY) + fabsf(sample.gyroZ);
    }
    attempts++;
    delay(intervalMs);
  }

  if (accepted < (uint16_t)(samples * POSTURE_CALIBRATION_MIN_VALID_RATIO)) {
    setMessage(message, messageLen, "too many invalid samples - check the IMU wiring");
    return CALIBRATION_ERR_SENSOR_INVALID;
  }

  const double meanPitch = sumPitch / accepted;
  const double meanRoll = sumRoll / accepted;
  const double varPitch = (sumPitchSq / accepted) - (meanPitch * meanPitch);
  const double varRoll = (sumRollSq / accepted) - (meanRoll * meanRoll);
  const double stdPitch = sqrt(varPitch > 0.0 ? varPitch : 0.0);
  const double stdRoll = sqrt(varRoll > 0.0 ? varRoll : 0.0);
  const double gyroMeanAbs = sumGyroAbs / (accepted * 3.0);

  if (max(stdPitch, stdRoll) > POSTURE_CALIBRATION_MAX_TILT_STDDEV_DEG ||
      gyroMeanAbs > POSTURE_CALIBRATION_MAX_GYRO_DPS) {
    setMessage(message, messageLen, "movement detected - hold still and retry");
    return CALIBRATION_ERR_MOVEMENT;
  }

  out.pitch = (float)meanPitch;
  out.roll = (float)meanRoll;
  out.valid = true;
  out.capturedAtMs = millis();
  setMessage(message, messageLen, "neutral posture captured");
  return CALIBRATION_OK;
}

const char* calibrationOutcomeName(CalibrationOutcome outcome) {
  switch (outcome) {
    case CALIBRATION_OK:                  return "OK";
    case CALIBRATION_ERR_NOT_CONNECTED:   return "IMU not connected";
    case CALIBRATION_ERR_NO_SAMPLES:      return "not enough samples";
    case CALIBRATION_ERR_SENSOR_INVALID:  return "invalid sensor data";
    case CALIBRATION_ERR_MOVEMENT:        return "movement during capture";
    case CALIBRATION_ERR_TIMEOUT:         return "capture timeout";
    default:                              return "unknown";
  }
}

void buildCalibrationRecord(const PostureBaseline& baseline, const ImuBias& imuBias,
                            StoredCalibration& out) {
  out = StoredCalibration{};
  out.magic = kCalibrationMagic;
  out.version = kCalibrationVersion;
  out.baselinePitch = baseline.pitch;
  out.baselineRoll = baseline.roll;
  out.gyroBiasX = imuBias.gyroX;
  out.gyroBiasY = imuBias.gyroY;
  out.gyroBiasZ = imuBias.gyroZ;
  out.capturedAtMs = baseline.capturedAtMs;
}

bool applyCalibrationRecord(const StoredCalibration& record, Mpu6050Handler& imu,
                            PostureDetector& detector, uint32_t nowMs) {
  if (record.magic != kCalibrationMagic) return false;
  if (record.version != kCalibrationVersion) return false;

  // Start from the stored bias so a boot-time calibration failure cannot leave
  // the gyro uncorrected. Plausibility limits reject corrupt or stale records.
  const bool storedBiasPlausible =
      isfinite(record.gyroBiasX) && isfinite(record.gyroBiasY) && isfinite(record.gyroBiasZ) &&
      fabsf(record.gyroBiasX) < 20.0f && fabsf(record.gyroBiasY) < 20.0f &&
      fabsf(record.gyroBiasZ) < 20.0f;
  if (storedBiasPlausible) {
    imu.setGyroBias(record.gyroBiasX, record.gyroBiasY, record.gyroBiasZ);
  }

  // Refresh the bias while the device is at rest. If this run fails (the user
  // was moving at boot) the stored value above remains in effect.
  if (!imu.calibrateGyroscope(120, 2)) {
    Serial.println(F("[CAL] gyro bias refresh failed - using the stored bias"));
  }

  detector.setBaseline(record.baselinePitch, record.baselineRoll, nowMs);
  return true;
}
