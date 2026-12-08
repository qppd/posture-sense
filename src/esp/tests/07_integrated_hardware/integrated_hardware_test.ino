/**
 * ============================================================================
 *  TEST 07 - Integrated hardware validation
 * ----------------------------------------------------------------------------
 *  Purpose: prove that the four subsystems work TOGETHER on one breadboard /
 *  harness before the garment is assembled. It deliberately reuses the *real*
 *  production modules (main/sensors, main/actuators, main/power, main/controls,
 *  main/posture) so a bug found here is a bug in the shipped code, not in a
 *  test-only reimplementation. Tests 02-06 stay independent so a single
 *  component can still be isolated when something fails.
 *
 *  This is NOT the application: no NVS, no display, no power management, no
 *  long-term statistics. Only "do the parts work together, non-blocking?".
 *
 *  Wiring: identical to the sum of tests 02-06. Keep the MPU6050 on 3.3 V, the
 *  motor behind its MOSFET, the battery through the 100k/100k divider to
 *  GPIO34 and the button between GPIO27 and GND.
 * ============================================================================
 */

#include <Arduino.h>

#include "../../common/config.h"
#include "../../common/pin_config.h"
#include "../../common/power_config.h"
#include "../../common/serial_utils.h"

#include "../../main/sensors/mpu6050_handler.cpp"
#include "../../main/actuators/vibration_handler.cpp"
#include "../../main/power/battery_monitor.cpp"
#include "../../main/controls/power_button.cpp"
#include "../../main/posture/posture_detection.cpp"

static const char* kSketchName = "07_integrated_hardware";

// Posture threshold used by this test. Configurable here or in common/config.h.
#ifndef TEST_POSTURE_THRESHOLD_DEG
#define TEST_POSTURE_THRESHOLD_DEG POSTURE_ENTER_THRESHOLD_DEG
#endif
#define TEST_POSTURE_COOLDOWN_MS   POSTURE_COOLDOWN_MS

// ---------------------------------------------------------------- globals ---
Mpu6050Handler imu;
VibrationHandler haptics;
BatteryMonitor battery;
PowerButton button;
PostureDetector posture;

static uint32_t g_lastImuMs = 0;
static uint32_t g_lastBatteryMs = 0;
static uint32_t g_lastButtonMs = 0;
static uint32_t g_lastReportMs = 0;
static uint32_t g_lastFaultAlertMs = 0;
static uint32_t g_triggers = 0;
static bool g_baselineReady = false;
static bool g_logicalPower = true;
static bool g_imuFault = false;
static bool g_batteryFault = false;

// ------------------------------------------------------------- neutral ------
/**
 * Averages the live IMU for ~1 s and stores the result as the neutral posture.
 * Used here instead of the NVS calibration path to keep the test stateless.
 */
bool captureBaseline(uint16_t samples) {
  Serial.println(F("Hold the neutral upright posture, capturing baseline..."));
  double pitchSum = 0, rollSum = 0, gyroSum = 0;
  uint16_t accepted = 0;

  for (uint16_t i = 0; i < samples; i++) {
    if (imu.update()) {
      const ImuSample& sample = imu.sample();
      pitchSum += sample.pitch;
      rollSum += sample.roll;
      gyroSum += fabsf(sample.gyroX) + fabsf(sample.gyroY) + fabsf(sample.gyroZ);
      accepted++;
    }
    delay(10);
  }

  if (accepted < (uint16_t)(samples * POSTURE_CALIBRATION_MIN_VALID_RATIO)) {
    Serial.println(F("Baseline capture failed: not enough valid samples."));
    return false;
  }

  const float meanGyro = (float)(gyroSum / (accepted * 3.0));
  if (meanGyro > POSTURE_CALIBRATION_MAX_GYRO_DPS) {
    Serial.printf("Baseline rejected: the device was moving (%.1f deg/s).\n", meanGyro);
    return false;
  }

  posture.setBaseline((float)(pitchSum / accepted), (float)(rollSum / accepted), millis());
  g_baselineReady = true;
  Serial.printf("Baseline: pitch %.2f deg, roll %.2f deg (threshold %.1f deg)\n",
                posture.baseline().pitch, posture.baseline().roll,
                (float)TEST_POSTURE_THRESHOLD_DEG);
  haptics.play(VIBRATION_PATTERN_DOUBLE, 80);
  return true;
}

void printHelp() {
  Serial.println();
  Serial.println(F("Commands:"));
  Serial.println(F("  h  help             s  status"));
  Serial.println(F("  c  recapture neutral posture"));
  Serial.println(F("  m  haptic test      b  battery detail"));
}

void printStatus() {
  Serial.println();
  Serial.println(F("-- integrated status --"));
  Serial.printf("Logical power : %s\n", g_logicalPower ? "ON" : "OFF");
  Serial.printf("IMU           : %s (0x%02X, %lu errors, %u consecutive)\n",
                g_imuFault ? "FAULT" : "ok", imu.address(),
                (unsigned long)imu.errorCount(), (unsigned)imu.consecutiveFailures());
  Serial.printf("Baseline      : %s (pitch %.2f, roll %.2f)\n",
                g_baselineReady ? "ready" : "NOT CAPTURED",
                posture.baseline().pitch, posture.baseline().roll);
  Serial.printf("Threshold     : %.1f deg, cooldown %u ms\n",
                (float)TEST_POSTURE_THRESHOLD_DEG, (unsigned)TEST_POSTURE_COOLDOWN_MS);
  Serial.printf("Triggers      : %lu\n", (unsigned long)g_triggers);
  battery.printReport(Serial);
  Serial.printf("Haptics       : %s\n", haptics.isActive() ? "active" : "idle");
  Serial.printf("Free heap     : %lu bytes\n", (unsigned long)ESP.getFreeHeap());
}

void handleButton(uint32_t nowMs) {
  if (nowMs - g_lastButtonMs < BUTTON_SCAN_INTERVAL_MS) return;
  g_lastButtonMs = nowMs;

  switch (button.update(nowMs)) {
    case POWER_BUTTON_EVENT_SHORT_PRESS:
      Serial.println(F("[BTN] short press -> status"));
      printStatus();
      break;
    case POWER_BUTTON_EVENT_LONG_PRESS:
      g_logicalPower = !g_logicalPower;
      Serial.printf("[BTN] long press -> logical power %s\n", g_logicalPower ? "ON" : "OFF");
      if (!g_logicalPower) haptics.stop();
      break;
    case POWER_BUTTON_EVENT_RELEASED:
      Serial.printf("[BTN] released after %lu ms\n", (unsigned long)button.heldMillis(nowMs));
      break;
    default:
      break;
  }
}

void serviceImu(uint32_t nowMs) {
  if (nowMs - g_lastImuMs < IMU_SAMPLE_INTERVAL_MS) return;
  g_lastImuMs = nowMs;

  if (!imu.isConnected()) {
    g_imuFault = true;
    // Visible + tactile fault indication, at most every 5 s.
    if (nowMs - g_lastFaultAlertMs >= 5000) {
      g_lastFaultAlertMs = nowMs;
      Serial.printf("[FAULT] MPU6050 lost: %s (errors %lu) - retrying\n",
                    Mpu6050Handler::i2cErrorName(imu.lastI2cError()),
                    (unsigned long)imu.errorCount());
      haptics.play(VIBRATION_PATTERN_TRIPLE, 100);
    }
    return;
  }
  g_imuFault = false;

  if (!imu.update()) return;

  const PostureResult result = posture.evaluate(imu.sample(), nowMs);
  if (posture.consumeEvent() == POSTURE_EVENT_SLOUCH_CONFIRMED) {
    g_triggers++;
    Serial.printf("[TRIGGER] deviation %.1f deg (pitch %+.1f, roll %+.1f) after %lu ms\n",
                  result.deviationMagnitude, result.deviationPitch,
                  result.deviationRoll, (unsigned long)result.badDurationMs);
    if (g_logicalPower) haptics.playPulses(2, 90);
  }
}

void serviceBattery(uint32_t nowMs) {
  if (nowMs - g_lastBatteryMs < BATTERY_SAMPLE_INTERVAL_MS) return;
  g_lastBatteryMs = nowMs;

  if (!battery.update(nowMs)) {
    if (battery.isFault()) {
      g_batteryFault = true;
      static uint32_t lastFaultLog = 0;
      if (nowMs - lastFaultLog >= 5000) {
        lastFaultLog = nowMs;
        Serial.printf("[FAULT] battery reading %.3f V is implausible - check GPIO%d\n",
                      battery.voltage(), PIN_BATTERY_ADC);
      }
    }
    return;
  }
  g_batteryFault = false;

  if (battery.statusChanged()) {
    if (battery.isCritical()) {
      Serial.printf("[BATTERY] CRITICAL %.2f V (%u%%) - stop testing and charge\n",
                    battery.voltage(), (unsigned)battery.percent());
      haptics.play(VIBRATION_PATTERN_LONG, 100);
    } else if (battery.isLow()) {
      Serial.printf("[BATTERY] LOW %.2f V (%u%%) - charge soon\n",
                    battery.voltage(), (unsigned)battery.percent());
    }
  }
}

void serviceReport(uint32_t nowMs) {
  if (nowMs - g_lastReportMs < SERIAL_REPORT_INTERVAL_MS) return;
  g_lastReportMs = nowMs;

  const ImuSample& sample = imu.sample();
  const PostureResult& result = posture.result();

  Serial.printf("[%7lu] %s a=(%+.2f,%+.2f,%+.2f)g g=(%+.1f,%+.1f,%+.1f)dps "
                "p=%+6.2f r=%+6.2f dev=%5.2f %-7s | %.2fV %3u%% %s | btn=%s\n",
                (unsigned long)nowMs,
                g_imuFault ? "IMU-FAULT" : (g_batteryFault ? "BAT-FAULT" : "OK       "),
                sample.accelX, sample.accelY, sample.accelZ,
                sample.gyroX, sample.gyroY, sample.gyroZ,
                sample.pitch, sample.roll, result.deviationMagnitude,
                PostureDetector::stateName(result.state),
                battery.voltage(), (unsigned)battery.percent(), battery.statusText(),
                button.isPressed() ? "down" : "up");
}

void setup() {
  Serial.begin(SERIAL_BAUD_RATE);
  delay(SERIAL_SETTLE_DELAY_MS);

  serialPrintBanner(kSketchName);
  Serial.printf("Posture threshold: %.1f deg (exit %.1f), cooldown %lu ms\n",
                (float)TEST_POSTURE_THRESHOLD_DEG, POSTURE_EXIT_THRESHOLD_DEG,
                (unsigned long)TEST_POSTURE_COOLDOWN_MS);

  posture.configure(TEST_POSTURE_THRESHOLD_DEG, POSTURE_EXIT_THRESHOLD_DEG,
                    POSTURE_PERSISTENCE_MS, TEST_POSTURE_COOLDOWN_MS,
                    POSTURE_MIN_DOMINANT_AXIS_DEG);

  Serial.println();
  Serial.println(F("-- component init --"));

  const bool motorOk = haptics.begin();
  Serial.printf("Vibration motor : %s\n", motorOk ? "PWM ready" : "NOT CONFIGURED");
  if (motorOk) {
    haptics.play(VIBRATION_PATTERN_SINGLE, 100);
    delay(500);  // let the first pulse finish so the log order is clear
  }

  battery.begin();
  battery.sampleNow(millis());
  Serial.printf("Battery monitor : %.2f V (%u%%) %s\n", battery.voltage(),
                (unsigned)battery.percent(), battery.statusText());

  pinMode(PIN_POWER_BUTTON, INPUT_PULLUP);
  button.begin();
  Serial.printf("Power button    : pin %d %s\n", PIN_POWER_BUTTON,
                button.isPressed() ? "PRESSED at boot (check wiring)" : "idle");

  if (imu.begin()) {
    Serial.printf("MPU6050         : ok at 0x%02X (WHO_AM_I 0x%02X)\n",
                  imu.address(), imu.lastWhoAmI());
    const ImuSelfTest selfTest = imu.runSelfTest();
    Serial.printf("  accel at rest : %.3f g (%s)\n", selfTest.accelMagnitudeAtRest,
                  selfTest.accelPlausible ? "plausible" : "SUSPICIOUS");
    Serial.printf("  gyro at rest  : %s\n", selfTest.gyroPlausible ? "quiet" : "NOISY");

    // Gyro bias first: it is needed for the movement check in the baseline.
    if (imu.calibrateGyroscope(200, 2)) {
      Serial.println(F("  gyro bias     : calibrated"));
    }
    Serial.println();
    captureBaseline(60);
  } else {
    g_imuFault = true;
    Serial.printf("MPU6050         : FAULT (%s)\n",
                  Mpu6050Handler::i2cErrorName(imu.lastI2cError()));
  }

  Serial.println();
  Serial.println(F("TEST 07 RESULT: integration up. Slouch past the threshold and expect"));
  Serial.println(F("a double pulse within the persistence window, then a cooldown."));
  printHelp();

  g_lastReportMs = millis();
}

void loop() {
  const uint32_t now = millis();

  handleButton(now);
  haptics.update(now);   // must run even while logically powered off

  // Serial commands stay available in both power states so the harness can be
  // inspected while the test device is logically "off".
  while (Serial.available() > 0) {
    const char c = (char)Serial.read();
    switch (c) {
      case 'h': printHelp(); break;
      case 's': printStatus(); break;
      case 'c': captureBaseline(60); break;
      case 'm': haptics.play(VIBRATION_PATTERN_DOUBLE, 100); break;
      case 'b': battery.sampleNow(now); battery.printReport(Serial); break;
      case '\r': case '\n': break;
      default: Serial.printf("Unknown command '%c'.\n", c); break;
    }
  }

  if (!g_logicalPower) return;

  serviceImu(now);
  serviceBattery(now);
  serviceReport(now);
}
