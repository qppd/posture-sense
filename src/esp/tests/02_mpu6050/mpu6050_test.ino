/**
 * ============================================================================
 *  TEST 02 - MPU6050 accelerometer / gyroscope
 * ----------------------------------------------------------------------------
 *  This bench sketch talks to the MPU6050 at register level (no external
 *  library) and shows the raw and converted values, so a wiring fault can be
 *  diagnosed without guessing what a library is doing.
 *
 *  It covers:
 *    * I2C detection on 0x68 (AD0 = GND) and 0x69 (AD0 = 3V3)
 *    * WHO_AM_I verification and register configuration
 *    * accelerometer and gyroscope reads, converted to g and deg/s
 *    * pitch/roll from the accelerometer
 *    * zero-offset calibration (gyro bias + accelerometer level trim)
 *    * neutral-posture capture with movement rejection
 *    * detection of invalid data (all-zero frames, saturation, bad magnitude)
 *    * I2C error counting
 *
 *  Wiring: VCC -> 3V3 (never 5V), GND -> GND, SDA -> GPIO21, SCL -> GPIO22.
 *          4.7k pull-ups to 3V3 are needed on the board or on the module.
 *          AD0 -> GND for address 0x68.
 *
 *  Mounting convention used for the angles:
 *    +X out of the back, +Y to the wearer's left, +Z up the spine.
 *    Upright  -> pitch 0, roll 0.
 * ============================================================================
 */

#include <Arduino.h>
#include <Wire.h>
#include "../../common/config.h"
#include "../../common/pin_config.h"
#include "../../common/serial_utils.h"

static const char* kSketchName = "02_mpu6050";

// ------------------------------------------------------------- registers ----
static const uint8_t REG_SMPLRT_DIV   = 0x19;
static const uint8_t REG_CONFIG       = 0x1A;
static const uint8_t REG_GYRO_CONFIG  = 0x1B;
static const uint8_t REG_ACCEL_CONFIG = 0x1C;
static const uint8_t REG_ACCEL_XOUT_H = 0x3B;
static const uint8_t REG_PWR_MGMT_1   = 0x6B;
static const uint8_t REG_WHO_AM_I     = 0x75;

static const float ACCEL_LSB_PER_G   = 16384.0f;  // +-2 g
static const float GYRO_LSB_PER_DPS  = 131.0f;    // +-250 deg/s
static const float TEMP_LSB_PER_C    = 340.0f;

// --------------------------------------------------------------- state -----
struct RawFrame {
  int16_t accel[3];
  int16_t gyro[3];
  int16_t temp;
  bool ok;
};

static uint8_t g_address = MPU6050_I2C_ADDRESS;
static bool g_connected = false;
static uint32_t g_errorCount = 0;
static uint8_t g_lastI2cError = 0;

static float g_accelBias[3] = {0, 0, 0};   // LSB counts
static float g_gyroBias[3] = {0, 0, 0};    // deg/s
static bool g_biasValid = false;

static float g_neutralPitch = 0.0f;
static float g_neutralRoll = 0.0f;
static bool g_neutralValid = false;

static uint32_t g_lastPrintMs = 0;
static uint32_t g_invalidFrames = 0;
static uint32_t g_totalFrames = 0;

// ----------------------------------------------------------- I2C helpers ----
bool writeReg(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(g_address);
  Wire.write(reg);
  Wire.write(value);
  const uint8_t result = Wire.endTransmission(true);
  g_lastI2cError = result;
  if (result != 0) g_errorCount++;
  return result == 0;
}

bool readRegs(uint8_t reg, uint8_t* buffer, size_t length) {
  Wire.beginTransmission(g_address);
  Wire.write(reg);
  uint8_t result = Wire.endTransmission(false);
  if (result != 0) {
    g_lastI2cError = result;
    g_errorCount++;
    return false;
  }
  const uint8_t received = Wire.requestFrom((int)g_address, (int)length);
  if (received != length) {
    g_lastI2cError = 5;
    g_errorCount++;
    while (Wire.available()) Wire.read();
    return false;
  }
  for (size_t i = 0; i < length; i++) buffer[i] = Wire.read();
  return true;
}

bool detectSensor() {
  const uint8_t candidates[2] = {0x68, 0x69};
  for (uint8_t i = 0; i < 2; i++) {
    g_address = candidates[i];
    uint8_t whoAmI = 0;
    if (readRegs(REG_WHO_AM_I, &whoAmI, 1)) {
      Serial.printf("I2C device found at 0x%02X, WHO_AM_I = 0x%02X\n", g_address, whoAmI);
      if (whoAmI == 0x68 || whoAmI == 0x70 || whoAmI == 0x71 || whoAmI == 0x73 || whoAmI == 0x75) {
        return true;
      }
      Serial.println(F("  -> answers but is not an MPU6050/MPU6500 family part."));
    }
  }
  return false;
}

bool configureSensor() {
  // Wake with the gyro X PLL as clock source (more stable than the RC osc).
  if (!writeReg(REG_PWR_MGMT_1, 0x01)) return false;
  delay(50);
  // 44 Hz DLPF: removes motor and body vibration above our 50 Hz sampling.
  if (!writeReg(REG_CONFIG, 0x03)) return false;
  // 1 kHz / (1+9) = 100 Hz internal rate.
  if (!writeReg(REG_SMPLRT_DIV, 0x09)) return false;
  // +-2 g and +-250 deg/s: highest resolution settings.
  if (!writeReg(REG_GYRO_CONFIG, 0x00)) return false;
  if (!writeReg(REG_ACCEL_CONFIG, 0x00)) return false;

  uint8_t pwr = 0;
  if (!readRegs(REG_PWR_MGMT_1, &pwr, 1)) return false;
  return (pwr & 0x40) == 0;  // SLEEP bit must be clear
}

RawFrame readFrame() {
  RawFrame frame = {};
  uint8_t raw[14];
  if (!readRegs(REG_ACCEL_XOUT_H, raw, sizeof(raw))) return frame;

  frame.accel[0] = (int16_t)((raw[0] << 8) | raw[1]);
  frame.accel[1] = (int16_t)((raw[2] << 8) | raw[3]);
  frame.accel[2] = (int16_t)((raw[4] << 8) | raw[5]);
  frame.temp     = (int16_t)((raw[6] << 8) | raw[7]);
  frame.gyro[0]  = (int16_t)((raw[8] << 8) | raw[9]);
  frame.gyro[1]  = (int16_t)((raw[10] << 8) | raw[11]);
  frame.gyro[2]  = (int16_t)((raw[12] << 8) | raw[13]);
  frame.ok = true;
  return frame;
}

struct Angles {
  float accel[3];   // g, bias corrected
  float gyro[3];    // deg/s, bias corrected
  float temperature;
  float pitch;
  float roll;
  float magnitude;
  bool valid;
};

Angles convertFrame(const RawFrame& frame) {
  Angles angles = {};
  for (uint8_t i = 0; i < 3; i++) {
    angles.accel[i] = (frame.accel[i] - g_accelBias[i]) / ACCEL_LSB_PER_G;
    angles.gyro[i] = (frame.gyro[i] / GYRO_LSB_PER_DPS) - g_gyroBias[i];
  }
  angles.temperature = (frame.temp / TEMP_LSB_PER_C) + 36.53f;
  angles.magnitude = sqrtf(angles.accel[0] * angles.accel[0] +
                           angles.accel[1] * angles.accel[1] +
                           angles.accel[2] * angles.accel[2]);

  angles.pitch = atan2f(angles.accel[0],
                        sqrtf(angles.accel[1] * angles.accel[1] +
                              angles.accel[2] * angles.accel[2])) * RAD_TO_DEG;
  angles.roll = atan2f(angles.accel[1],
                       sqrtf(angles.accel[0] * angles.accel[0] +
                             angles.accel[2] * angles.accel[2])) * RAD_TO_DEG;

  const bool allZero = (frame.accel[0] == 0 && frame.accel[1] == 0 && frame.accel[2] == 0 &&
                        frame.gyro[0] == 0 && frame.gyro[1] == 0 && frame.gyro[2] == 0);
  const bool saturated = (frame.accel[0] <= -32760) || (frame.accel[0] >= 32760) ||
                         (frame.accel[1] <= -32760) || (frame.accel[1] >= 32760) ||
                         (frame.accel[2] <= -32760) || (frame.accel[2] >= 32760);
  angles.valid = frame.ok && !allZero && !saturated &&
                 angles.magnitude > 0.30f && angles.magnitude < 2.20f;
  return angles;
}

// ------------------------------------------------------------ calibration ---
void calibrateOffsets(uint16_t samples) {
  Serial.println();
  Serial.println(F("=== SENSOR BIAS CALIBRATION ==="));
  Serial.println(F("Place the sensor flat and level (Z pointing up) and DO NOT MOVE it."));
  Serial.println(F("Starting in 2 seconds..."));
  delay(2000);

  double accelSum[3] = {0, 0, 0};
  double gyroSum[3] = {0, 0, 0};
  uint16_t accepted = 0;

  for (uint16_t i = 0; i < samples; i++) {
    const RawFrame frame = readFrame();
    if (frame.ok) {
      for (uint8_t axis = 0; axis < 3; axis++) {
        accelSum[axis] += frame.accel[axis];
        gyroSum[axis] += frame.gyro[axis] / GYRO_LSB_PER_DPS;
      }
      accepted++;
    }
    delay(3);
  }

  if (accepted < samples / 2) {
    Serial.println(F("Calibration FAILED: not enough valid samples. Check the I2C wiring."));
    return;
  }

  for (uint8_t axis = 0; axis < 3; axis++) {
    g_gyroBias[axis] = (float)(gyroSum[axis] / accepted);
    g_accelBias[axis] = (float)(accelSum[axis] / accepted);
  }
  // A level sensor must read 0 g on X/Y and +1 g on Z; remove the residual Z
  // error as well so |a| is exactly 1.000 g.
  g_accelBias[2] -= ACCEL_LSB_PER_G;

  g_biasValid = true;
  Serial.println(F("Calibration done."));
  Serial.printf("Accel bias : X %.1f  Y %.1f  Z %.1f LSB\n",
                g_accelBias[0], g_accelBias[1], g_accelBias[2]);
  Serial.printf("Gyro bias  : X %.3f  Y %.3f  Z %.3f deg/s\n",
                g_gyroBias[0], g_gyroBias[1], g_gyroBias[2]);
  Serial.printf("Samples    : %u\n", accepted);
}

void captureNeutral(uint16_t samples) {
  Serial.println();
  Serial.println(F("=== NEUTRAL POSTURE CAPTURE ==="));
  Serial.println(F("Sit or stand in the posture you want treated as CORRECT, look ahead,"));
  Serial.println(F("and hold still. Starting in 3 seconds..."));
  delay(3000);

  double pitchSum = 0, rollSum = 0, pitchSq = 0, rollSq = 0;
  double gyroAbsSum = 0;
  uint16_t accepted = 0;

  for (uint16_t i = 0; i < samples; i++) {
    const RawFrame frame = readFrame();
    if (frame.ok) {
      const Angles angles = convertFrame(frame);
      if (angles.valid) {
        pitchSum += angles.pitch;
        rollSum += angles.roll;
        pitchSq += (double)angles.pitch * angles.pitch;
        rollSq += (double)angles.roll * angles.roll;
        gyroAbsSum += fabsf(angles.gyro[0]) + fabsf(angles.gyro[1]) + fabsf(angles.gyro[2]);
        accepted++;
      }
    }
    delay(10);
  }

  if (accepted < samples / 2) {
    Serial.println(F("Capture FAILED: not enough valid samples."));
    return;
  }

  const double meanPitch = pitchSum / accepted;
  const double meanRoll = rollSum / accepted;
  const double stdPitch = sqrt(max(0.0, (pitchSq / accepted) - (meanPitch * meanPitch)));
  const double stdRoll = sqrt(max(0.0, (rollSq / accepted) - (meanRoll * meanRoll)));
  const double gyroMean = gyroAbsSum / (accepted * 3.0);

  Serial.printf("Mean   : pitch %.2f deg, roll %.2f deg\n", meanPitch, meanRoll);
  Serial.printf("Scatter: pitch %.2f deg, roll %.2f deg, gyro %.2f deg/s\n",
                stdPitch, stdRoll, gyroMean);

  if (max(stdPitch, stdRoll) > 2.0 || gyroMean > 12.0) {
    Serial.println(F("Capture REJECTED: you were moving. Hold still and press 'n' again."));
    return;
  }

  g_neutralPitch = (float)meanPitch;
  g_neutralRoll = (float)meanRoll;
  g_neutralValid = true;
  Serial.println(F("Neutral posture stored for this session (not persisted)."));
  Serial.println(F("Test 07 and the main firmware capture their own baseline."));
}

void clearNeutral() {
  g_neutralValid = false;
  g_neutralPitch = 0.0f;
  g_neutralRoll = 0.0f;
  Serial.println(F("Neutral posture cleared."));
}

// --------------------------------------------------------------- reporting --
const char* i2cErrorName(uint8_t code) {
  switch (code) {
    case 0: return "ok";
    case 1: return "data too long";
    case 2: return "NACK address";
    case 3: return "NACK data";
    case 4: return "bus error";
    case 5: return "timeout";
    default: return "unknown";
  }
}

void printCalibrationInstructions() {
  Serial.println();
  Serial.println(F("------------------------------------------------------"));
  Serial.println(F(" HOW TO FIND YOUR NEUTRAL UPRIGHT POSTURE"));
  Serial.println(F("------------------------------------------------------"));
  Serial.println(F(" 1. Strap the sensor on the upper back (T3-T5, between the"));
  Serial.println(F("    shoulder blades), flat against the body, +Z up the spine."));
  Serial.println(F(" 2. Sit the way you want the device to call 'correct':"));
  Serial.println(F("    shoulders back, head level, natural lumbar curve."));
  Serial.println(F(" 3. Press 'n' and stay still for ~1.2 s."));
  Serial.println(F(" 4. Check that pitch/roll deviation now reads near 0."));
  Serial.println(F(" 5. Slouch forward and confirm the deviation grows past ~12 deg."));
  Serial.println(F(" 6. If the deviation never moves, the sensor is on the wrong axis:"));
  Serial.println(F("    rotate the mounting so +X points out of the back."));
  Serial.println(F("------------------------------------------------------"));
}

void printStatus() {
  Serial.println();
  Serial.println(F("-- status --"));
  Serial.printf("Address       : 0x%02X\n", g_address);
  Serial.printf("Connected     : %s\n", g_connected ? "yes" : "NO");
  Serial.printf("I2C errors    : %lu (last: %u = %s)\n", (unsigned long)g_errorCount,
                (unsigned)g_lastI2cError, i2cErrorName(g_lastI2cError));
  Serial.printf("Frames        : %lu total, %lu invalid\n",
                (unsigned long)g_totalFrames, (unsigned long)g_invalidFrames);
  Serial.printf("Bias applied  : %s\n", g_biasValid ? "yes" : "no (press 'c')");
  Serial.printf("Neutral       : %s", g_neutralValid ? "captured" : "not captured (press 'n')");
  if (g_neutralValid) Serial.printf(" pitch %.2f, roll %.2f", g_neutralPitch, g_neutralRoll);
  Serial.println();
}

void printHelp() {
  Serial.println();
  Serial.println(F("Commands:"));
  Serial.println(F("  h  help                 s  status"));
  Serial.println(F("  c  bias calibration     n  capture neutral posture"));
  Serial.println(F("  r  clear neutral        d  dump 10 raw frames"));
}

void setup() {
  Serial.begin(SERIAL_BAUD_RATE);
  delay(SERIAL_SETTLE_DELAY_MS);

  serialPrintBanner(kSketchName);
  Serial.printf("I2C pins: SDA=GPIO%d, SCL=GPIO%d, clock %lu Hz\n",
                PIN_I2C_SDA, PIN_I2C_SCL, (unsigned long)I2C_CLOCK_HZ);

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_CLOCK_HZ);
  Wire.setClock(I2C_CLOCK_HZ);

  Serial.println(F("Scanning the bus for 0x68 / 0x69..."));
  if (!detectSensor()) {
    Serial.println(F("MPU6050 NOT FOUND."));
    Serial.println(F("Check: 3V3 (not 5V), GND, SDA->GPIO21, SCL->GPIO22, pull-ups,"));
    Serial.println(F("       AD0 to GND for 0x68. The sketch keeps running so you can retry."));
    g_connected = false;
  } else if (!configureSensor()) {
    Serial.println(F("MPU6050 found but configuration failed - check the 3V3 supply."));
    g_connected = false;
  } else {
    Serial.println(F("MPU6050 configured: +-2 g, +-250 deg/s, DLPF 44 Hz, 100 Hz ODR."));
    g_connected = true;
    // Wake-up transient: discard the first few frames.
    for (uint8_t i = 0; i < 10; i++) {
      readFrame();
      delay(10);
    }
    Serial.println(F("TEST 02 RESULT: sensor detected and configured."));
  }

  printCalibrationInstructions();
  printHelp();
  g_lastPrintMs = millis();
}

void loop() {
  const uint32_t now = millis();

  if (now - g_lastPrintMs >= 200) {
    g_lastPrintMs = now;

    const RawFrame frame = readFrame();
    g_totalFrames++;
    if (!frame.ok) {
      g_connected = false;
      Serial.printf("[%6lu] I2C READ FAILED (code %u = %s), errors=%lu\n",
                    (unsigned long)now, (unsigned)g_lastI2cError,
                    i2cErrorName(g_lastI2cError), (unsigned long)g_errorCount);
      return;
    }
    g_connected = true;

    const Angles angles = convertFrame(frame);
    if (!angles.valid) g_invalidFrames++;

#if DEBUG_IMU_RAW_VALUES
    Serial.printf("RAW a=%d,%d,%d g=%d,%d,%d t=%d\n",
                  frame.accel[0], frame.accel[1], frame.accel[2],
                  frame.gyro[0], frame.gyro[1], frame.gyro[2], frame.temp);
#endif

    float deviationPitch = 0.0f;
    float deviationRoll = 0.0f;
    if (g_neutralValid) {
      deviationPitch = angles.pitch - g_neutralPitch;
      deviationRoll = angles.roll - g_neutralRoll;
    }

    Serial.printf("[%6lu] %s aX=%+.3f aY=%+.3f aZ=%+.3f g | gX=%+7.2f gY=%+7.2f gZ=%+7.2f dps | "
                  "pitch=%+6.2f roll=%+6.2f T=%.1fC",
                  (unsigned long)now, angles.valid ? "OK  " : "BAD ",
                  angles.accel[0], angles.accel[1], angles.accel[2],
                  angles.gyro[0], angles.gyro[1], angles.gyro[2],
                  angles.pitch, angles.roll, angles.temperature);

    if (g_neutralValid) {
      Serial.printf(" | dPitch=%+6.2f dRoll=%+6.2f", deviationPitch, deviationRoll);
    }
    Serial.println();
  }

  while (Serial.available() > 0) {
    const char c = (char)Serial.read();
    switch (c) {
      case 'h': printHelp(); break;
      case 's': printStatus(); break;
      case 'c': calibrateOffsets(400); break;
      case 'n': captureNeutral(120); break;
      case 'r': clearNeutral(); break;
      case 'd':
        Serial.println(F("-- 10 raw frames --"));
        for (uint8_t i = 0; i < 10; i++) {
          const RawFrame frame = readFrame();
          Serial.printf("a=%6d,%6d,%6d g=%6d,%6d,%6d t=%6d\n",
                        frame.accel[0], frame.accel[1], frame.accel[2],
                        frame.gyro[0], frame.gyro[1], frame.gyro[2], frame.temp);
          delay(50);
        }
        break;
      case '\r': case '\n': break;
      default: Serial.printf("Unknown command '%c'.\n", c); break;
    }
  }
}
