#ifndef MPU6050_HANDLER_H
#define MPU6050_HANDLER_H

#include <Arduino.h>
#include <Wire.h>
#include "../../common/config.h"
#include "../../common/pin_config.h"

/**
 * ============================================================================
 *  MPU6050 handler - register-level driver on the Arduino Wire library
 * ----------------------------------------------------------------------------
 *  No third-party library is required: only <Wire.h>, which ships with the
 *  ESP32 Arduino core. That removes a whole class of "library not installed /
 *  incompatible API" failures on the bench and keeps the readings predictable.
 *
 *  MOUNTING CONVENTION (must be respected by the mechanical design):
 *     +X axis -> straight out of the wearer's back (horizontal when upright)
 *     +Y axis -> wearer's left
 *     +Z axis -> up along the spine (toward the head)
 *  With the wearer standing upright, gravity therefore reads (0, 0, +1 g).
 *
 *  Angles are computed as the inclination of each axis from the horizontal
 *  plane using the accelerometer only:
 *     pitch = atan2(ax, sqrt(ay^2 + az^2))   (+ = leaning forward)
 *     roll  = atan2(ay, sqrt(ax^2 + az^2))   (+ = leaning to the wearer's left)
 *  Both are in degrees, in the range -90..+90, and both are 0 in the upright
 *  reference orientation. The gyroscope is used for motion detection and
 *  diagnostics only - it is never integrated, so there is no drift.
 * ============================================================================
 */

/** One converted, bias-corrected reading from the IMU. */
struct ImuSample {
  float accelX;   // g
  float accelY;   // g
  float accelZ;   // g
  float gyroX;    // deg/s
  float gyroY;    // deg/s
  float gyroZ;    // deg/s
  float temperatureC;
  float pitch;    // deg, accelerometer based
  float roll;     // deg, accelerometer based
  float accelMagnitude;   // g, sqrt(ax^2+ay^2+az^2), ~1.0 when still
  bool valid;             // false when the last read failed or data is insane
  uint32_t timestampMs;
};

/** Bias corrections. Accel bias is in raw LSB counts, gyro bias in deg/s. */
struct ImuBias {
  float accelX;
  float accelY;
  float accelZ;
  float gyroX;
  float gyroY;
  float gyroZ;
  bool valid;
};

struct ImuSelfTest {
  bool deviceFound;
  uint8_t whoAmI;
  bool configOk;
  float accelMagnitudeAtRest;   // should be ~1.0 g
  bool accelPlausible;
  bool gyroPlausible;
};

class Mpu6050Handler {
 public:
  Mpu6050Handler();

  /**
   * Configures the I2C bus, verifies WHO_AM_I and applies the register setup
   * (wake from sleep, 44 Hz DLPF, 100 Hz sample rate, +-2 g, +-250 dps).
   * Returns false if the device does not answer - the caller must treat that as
   * a hard fault and must not use the readings.
   */
  bool begin(uint8_t address = MPU6050_I2C_ADDRESS, TwoWire* bus = &Wire);

  /** True when the device answered during begin() and has not faulted out. */
  bool isConnected() const { return _connected; }

  /** Reads one sample, applies bias correction and the low-pass filter. */
  bool update();

  /** Latest sample (safe to read even after a failed update). */
  const ImuSample& sample() const { return _sample; }

  /**
   * Re-runs the presence check and re-applies the configuration. Used by the
   * fault-recovery path after repeated I2C failures.
   */
  bool reinit();

  /** Full self test: presence, register read-back, at-rest plausibility. */
  ImuSelfTest runSelfTest();

  /** Gyroscope zero-rate bias. The sensor must be perfectly still. */
  bool calibrateGyroscope(uint16_t samples = 300, uint16_t delayMs = 3);

  /**
   * Accelerometer bias for a level reference orientation (X=0, Y=0, Z=+1 g).
   * The board must be held level and still during the call. On the wearable
   * this is a factory/assembly step, not a user step: the user calibration is
   * the neutral-posture baseline in posture_detection.cpp.
   */
  bool calibrateAccelerometerLevel(uint16_t samples = 400, uint16_t delayMs = 3);

  /** Restores a previously stored gyroscope zero-rate bias. */
  void setGyroBias(float xDps, float yDps, float zDps);

  /** Resets all bias values to zero. */
  void clearBias();

  ImuBias bias() const { return _bias; }

  /** 0..1 low-pass weight applied to the computed angles (1.0 = no filtering). */
  void setAngleFilterAlpha(float alpha);

  uint8_t address() const { return _address; }
  uint32_t errorCount() const { return _errorCount; }
  uint8_t consecutiveFailures() const { return _consecutiveFailures; }
  uint8_t lastI2cError() const { return _lastI2cError; }
  uint16_t lastWhoAmI() const { return _whoAmI; }

  /** Human readable name of the last I2C error code. */
  static const char* i2cErrorName(uint8_t code);

 private:
  bool writeRegister(uint8_t reg, uint8_t value);
  bool readRegisters(uint8_t reg, uint8_t* buffer, size_t length);
  bool readRaw(int16_t* accel, int16_t* gyro, int16_t* temp);
  bool configure();
  float applyFilter(float previous, float current) const;

  TwoWire* _bus;
  uint8_t _address;
  bool _connected;
  bool _configured;
  uint16_t _whoAmI;
  float _alpha;
  ImuBias _bias;
  ImuSample _sample;
  float _filteredPitch;
  float _filteredRoll;
  bool _filterPrimed;
  uint32_t _errorCount;
  uint8_t _consecutiveFailures;
  uint8_t _lastI2cError;
};

#endif  // MPU6050_HANDLER_H
