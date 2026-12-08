#ifndef CALIBRATION_H
#define CALIBRATION_H

#include <Arduino.h>
#include <Preferences.h>
#include "../../common/config.h"
#include "../sensors/mpu6050_handler.h"
#include "../posture/posture_detection.h"

/**
 * ============================================================================
 *  Calibration utilities
 * ----------------------------------------------------------------------------
 *  Two different calibrations exist in this project and they must not be
 *  confused:
 *
 *   1. SENSOR calibration (factory / assembly): accelerometer offset for a
 *      level reference and gyroscope zero-rate bias. Handled by
 *      Mpu6050Handler::calibrateAccelerometerLevel()/calibrateGyroscope().
 *
 *   2. USER calibration (neutral posture): the wearer sits/stands upright and
 *      the resulting pitch/roll become the baseline that posture detection
 *      compares against. Handled here and persisted in NVS so the device does
 *      not need recalibrating after every power cycle.
 *
 *  The capture rejects movement: if the mean absolute angular rate is above
 *  POSTURE_CALIBRATION_MAX_GYRO_DPS or the tilt scatter is above
 *  POSTURE_CALIBRATION_MAX_TILT_STDDEV_DEG, the user is asked to hold still and
 *  retry. A baseline captured while moving is worse than no baseline.
 * ============================================================================
 */

enum CalibrationOutcome : uint8_t {
  CALIBRATION_OK = 0,
  CALIBRATION_ERR_NOT_CONNECTED,
  CALIBRATION_ERR_NO_SAMPLES,
  CALIBRATION_ERR_SENSOR_INVALID,
  CALIBRATION_ERR_MOVEMENT,
  CALIBRATION_ERR_TIMEOUT
};

/** NVS record layout. `checksum` covers everything before it. */
struct StoredCalibration {
  uint32_t magic;
  uint16_t version;
  uint16_t reserved;
  float baselinePitch;
  float baselineRoll;
  float gyroBiasX;
  float gyroBiasY;
  float gyroBiasZ;
  uint32_t capturedAtMs;
  uint32_t checksum;
};

class CalibrationStore {
 public:
  CalibrationStore();

  /** Opens the NVS namespace. Returns false if NVS is unavailable. */
  bool begin(const char* nameSpace = "posture");

  bool load(StoredCalibration& out);
  bool save(const StoredCalibration& in);
  void clear();
  bool hasStored();
  bool ready() const { return _ready; }

 private:
  static uint32_t computeChecksum(const StoredCalibration& record);
  Preferences _prefs;
  bool _ready;
  const char* _nameSpace;
};

/**
 * Captures the neutral upright posture.
 * Blocking by design (about samples * intervalMs) because it is user initiated;
 * progress should be announced on serial before calling it.
 *
 * @param message  optional buffer for a human readable result/instruction
 */
CalibrationOutcome captureNeutralPosture(Mpu6050Handler& imu,
                                         PostureBaseline& out,
                                         uint16_t samples = POSTURE_CALIBRATION_SAMPLES,
                                         uint16_t intervalMs = POSTURE_CALIBRATION_INTERVAL_MS,
                                         uint32_t timeoutMs = POSTURE_CALIBRATION_TIMEOUT_MS,
                                         char* message = nullptr,
                                         size_t messageLen = 0);

const char* calibrationOutcomeName(CalibrationOutcome outcome);

/** Fills a save record from the live objects. */
void buildCalibrationRecord(const PostureBaseline& baseline,
                            const ImuBias& imuBias,
                            StoredCalibration& out);

/** Applies a loaded record to the IMU and the posture detector. */
bool applyCalibrationRecord(const StoredCalibration& record,
                            Mpu6050Handler& imu,
                            PostureDetector& detector,
                            uint32_t nowMs);

#endif  // CALIBRATION_H
