/**
 * ============================================================================
 *  Posture Sense - main firmware
 * ----------------------------------------------------------------------------
 *  Board   : ESP32 DevKit (ESP32-WROOM-32), Arduino ESP32 core 2.0.x / 3.x
 *  Serial  : 115200 baud
 *
 *  This sketch is intentionally thin: every behaviour lives in a module under
 *  sensors/ actuators/ power/ controls/ posture/ utils/ and is validated on its
 *  own by the bench tests in ../tests/. Because the Arduino builder only
 *  compiles the sketch root plus a src/ folder, the module .cpp files are
 *  included from here (see README, "Why the .cpp files are included").
 *
 *  Serial commands (while running):
 *      h  help                     s  status snapshot
 *      c  capture neutral posture  g  gyro zero-bias
 *      i  IMU self test            b  battery detail
 *      m  haptic test              d  7-segment display test
 *      x  erase stored calibration
 *      l  print the GPIO assignment
 * ============================================================================
 */

#include "config.h"

#include "sensors/mpu6050_handler.cpp"
#include "actuators/vibration_handler.cpp"
#include "power/battery_monitor.cpp"
#include "controls/power_button.cpp"
#include "posture/posture_detection.cpp"
#include "utils/calibration.cpp"
#include "network/telemetry_server.cpp"

// ============================================================================
//  7-segment battery display (optional)
// ============================================================================
// Only the TM1637 module (its own driver chip, 2 wires) and a dedicated
// self-contained voltage meter are supported here. The MAX7219 and bare
// multiplexed displays are validated by tests/05_seven_segment; enabling them
// in the production build would duplicate that driver for no hardware gain, so
// the build refuses instead of silently doing nothing.
#if (SEGMENT_DISPLAY_TYPE == DISPLAY_MAX7219) || (SEGMENT_DISPLAY_TYPE == DISPLAY_BARE_7SEG)
#error "main/config.h: this build supports DISPLAY_NONE, DISPLAY_TM1637 or DISPLAY_DEDICATED_METER. Validate MAX7219 / bare displays with tests/05_seven_segment first."
#endif

#if SEGMENT_DISPLAY_TYPE == DISPLAY_TM1637
namespace {
const uint8_t kSevenSegmentFont[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66,
                                       0x6D, 0x7D, 0x07, 0x7F, 0x6F};
const uint8_t kSegmentDot = 0x80;

void tmDelay() { delayMicroseconds(5); }

void tmStart() {
  digitalWrite(PIN_TM1637_DIO, LOW);
  tmDelay();
  digitalWrite(PIN_TM1637_CLK, LOW);
  tmDelay();
}

void tmStop() {
  digitalWrite(PIN_TM1637_CLK, LOW);
  tmDelay();
  digitalWrite(PIN_TM1637_DIO, LOW);
  tmDelay();
  digitalWrite(PIN_TM1637_CLK, HIGH);
  tmDelay();
  digitalWrite(PIN_TM1637_DIO, HIGH);
  tmDelay();
}

/** Sends one byte LSB first and returns the ACK flag. */
bool tmWriteByte(uint8_t value) {
  for (uint8_t i = 0; i < 8; i++) {
    digitalWrite(PIN_TM1637_CLK, LOW);
    digitalWrite(PIN_TM1637_DIO, (value & 0x01) ? HIGH : LOW);
    tmDelay();
    digitalWrite(PIN_TM1637_CLK, HIGH);
    tmDelay();
    value >>= 1;
  }
  // ACK slot: release the data line and clock one pulse.
  digitalWrite(PIN_TM1637_CLK, LOW);
  pinMode(PIN_TM1637_DIO, INPUT_PULLUP);
  tmDelay();
  digitalWrite(PIN_TM1637_CLK, HIGH);
  tmDelay();
  const bool ack = (digitalRead(PIN_TM1637_DIO) == LOW);
  pinMode(PIN_TM1637_DIO, OUTPUT);
  digitalWrite(PIN_TM1637_DIO, LOW);
  return ack;
}

void tmWriteCommand(uint8_t command) {
  tmStart();
  tmWriteByte(command);
  tmStop();
}

void tmWriteDigits(const uint8_t digits[4]) {
  tmStart();
  tmWriteByte(0xC0);  // address 0, auto-increment
  for (uint8_t i = 0; i < 4; i++) tmWriteByte(digits[i]);
  tmStop();
}
}  // namespace

void displayBegin() {
  pinMode(PIN_TM1637_CLK, OUTPUT);
  pinMode(PIN_TM1637_DIO, OUTPUT);
  digitalWrite(PIN_TM1637_CLK, HIGH);
  digitalWrite(PIN_TM1637_DIO, HIGH);
  tmWriteCommand(0x40);  // auto-increment address write
  tmWriteCommand(0x8A);  // display on, brightness 2/8 (wearable friendly)
}

/** Shows battery volts as e.g. "3.92", or "Lo" below the low threshold. */
void displayShowVoltage(float volts, bool low) {
  uint8_t digits[4] = {0, 0, 0, 0};
  if (low) {
    digits[0] = 0x38;  // 'L'
    digits[1] = 0x5C;  // 'o'
    tmWriteDigits(digits);
    return;
  }
  int centivolts = (int)lroundf(volts * 100.0f);
  centivolts = constrain(centivolts, 0, 999);
  if (centivolts >= 100) {
    digits[0] = kSevenSegmentFont[centivolts / 100];
    digits[1] = kSevenSegmentFont[(centivolts / 10) % 10] | kSegmentDot;
    digits[2] = kSevenSegmentFont[centivolts % 10];
  } else {
    digits[0] = kSevenSegmentFont[0];
    digits[1] = kSevenSegmentFont[centivolts / 10] | kSegmentDot;
    digits[2] = kSevenSegmentFont[centivolts % 10];
  }
  tmWriteDigits(digits);
}

void displayClear() {
  const uint8_t blank[4] = {0, 0, 0, 0};
  tmWriteDigits(blank);
}

#else  // DISPLAY_NONE / DISPLAY_DEDICATED_METER

void displayBegin() {}
void displayShowVoltage(float volts, bool low) { (void)volts; (void)low; }
void displayClear() {}

#endif  // SEGMENT_DISPLAY_TYPE

// ============================================================================
//  Device state
// ============================================================================
enum DeviceState : uint8_t {
  DEVICE_STATE_SELF_TEST = 0,
  DEVICE_STATE_NEEDS_CALIBRATION,
  DEVICE_STATE_RUNNING,
  DEVICE_STATE_SENSOR_FAULT,
  DEVICE_STATE_POWERED_OFF
};

// ============================================================================
//  Globals
// ============================================================================
Mpu6050Handler imu;
VibrationHandler haptics;
BatteryMonitor battery;
PowerButton powerButton;
PostureDetector posture;
CalibrationStore calibrationStore;
TelemetryServer telemetry;

static DeviceState g_state = DEVICE_STATE_SELF_TEST;
static bool g_logicalPower = true;
static bool g_hapticsEnabled = true;
static bool g_lastLowBatteryState = false;
static uint32_t g_lastImuSampleMs = 0;
static uint32_t g_lastButtonScanMs = 0;
static bool g_powerTogglePending = false;
static bool g_powerToggleArmed = false;
static uint32_t g_powerToggleDeadlineMs = 0;
static uint32_t g_lastReportMs = 0;
static uint32_t g_lastDisplayMs = 0;
static uint32_t g_lastLedMs = 0;
static uint32_t g_lastImuRetryMs = 0;
static uint32_t g_lastDiagnosticMs = 0;
static uint32_t g_slouchAlerts = 0;
static uint32_t g_readingSequence = 0;
static bool g_ledState = false;

// ============================================================================
//  Helpers
// ============================================================================
static const char* deviceStateName(DeviceState state) {
  switch (state) {
    case DEVICE_STATE_SELF_TEST:          return "SELF_TEST";
    case DEVICE_STATE_NEEDS_CALIBRATION:  return "NEEDS_CALIBRATION";
    case DEVICE_STATE_RUNNING:            return "RUNNING";
    case DEVICE_STATE_SENSOR_FAULT:       return "SENSOR_FAULT";
    case DEVICE_STATE_POWERED_OFF:        return "POWERED_OFF";
    default:                              return "UNKNOWN";
  }
}

void printHelp() {
  Serial.println();
  Serial.println(F("Commands:"));
  Serial.println(F("  h  this help                 s  status snapshot"));
  Serial.println(F("  c  capture neutral posture    g  gyro zero-bias calibration"));
  Serial.println(F("  i  IMU self test              b  battery detail"));
  Serial.println(F("  m  haptic test (double)       d  7-segment display test"));
  Serial.println(F("  x  erase stored calibration   l  list GPIO assignment"));
  Serial.println(F("  w  Wi-Fi / app API status"));
  Serial.println(F("Long press the power button to switch the device logic off/on."));
  Serial.println(F("Double long press (hold 2 s, release, press again within 1 s) = calibrate."));
}

void printGpioAssignment() {
  Serial.println();
  Serial.println(F("-- GPIO assignment --"));
  Serial.printf("I2C SDA=%d SCL=%d  motor=%d  battery ADC=%d  button=%d  LED=%d\n",
                PIN_I2C_SDA, PIN_I2C_SCL, PIN_VIBRATION_MOTOR, PIN_BATTERY_ADC,
                PIN_POWER_BUTTON, PIN_STATUS_LED);
#if SEGMENT_DISPLAY_TYPE == DISPLAY_TM1637
  Serial.printf("TM1637 CLK=%d DIO=%d\n", PIN_TM1637_CLK, PIN_TM1637_DIO);
#else
  Serial.println(F("Display: none in this build"));
#endif
}

void printStatus() {
  const PostureResult& result = posture.result();
  Serial.println();
  Serial.println(F("-- status --"));
  Serial.printf("State         : %s\n", deviceStateName(g_state));
  Serial.printf("Logical power : %s\n", g_logicalPower ? "ON" : "OFF");
  Serial.printf("IMU           : %s (addr 0x%02X, whoami 0x%02X, errors %lu)\n",
                imu.isConnected() ? "connected" : "FAULT",
                imu.address(), imu.lastWhoAmI(), (unsigned long)imu.errorCount());
  Serial.printf("Posture       : %s  pitch %.1f  roll %.1f  deviation %.1f deg\n",
                PostureDetector::stateName(result.state), result.pitch, result.roll,
                result.deviationMagnitude);
  Serial.printf("Baseline      : %s  pitch %.1f  roll %.1f\n",
                posture.baseline().valid ? "valid" : "missing",
                posture.baseline().pitch, posture.baseline().roll);
  Serial.printf("Thresholds    : enter %.1f deg / exit %.1f deg / %u ms / cooldown %u ms\n",
                POSTURE_ENTER_THRESHOLD_DEG, POSTURE_EXIT_THRESHOLD_DEG,
                (unsigned)POSTURE_PERSISTENCE_MS, (unsigned)POSTURE_COOLDOWN_MS);
  Serial.printf("Alerts        : %lu (detector %u)\n",
                (unsigned long)g_slouchAlerts, posture.alertCount());
  battery.printReport(Serial);
  Serial.printf("Haptics       : %s  intensity %u%%\n",
                g_hapticsEnabled ? "enabled" : "disabled", haptics.intensity());
  Serial.printf("Free heap     : %lu bytes\n", (unsigned long)ESP.getFreeHeap());
}

void printBatteryDetail() {
  battery.sampleNow(millis());
  Serial.println();
  Serial.println(F("-- battery --"));
  battery.printReport(Serial);
  Serial.printf("Divider       : R1=%.0f R2=%.0f ratio=%.3f  cal=%.4f\n",
                POWER_DIVIDER_R1_OHMS, POWER_DIVIDER_R2_OHMS,
                POWER_DIVIDER_RATIO, POWER_ADC_CALIBRATION_FACTOR);
  Serial.printf("Thresholds    : low %.2f V, critical %.2f V, shutdown %.2f V\n",
                BATTERY_LOW_WARNING_V, BATTERY_CRITICAL_V, BATTERY_SHUTDOWN_V);
  Serial.printf("Percent curve : %u points, 4.20 V=100%%, 3.20 V=0%%\n",
                (unsigned)kBatteryDischargeCurveLength);
}

void runImuSelfTest() {
  Serial.println();
  Serial.println(F("-- IMU self test --"));
  if (!imu.isConnected()) {
    Serial.println(F("MPU6050 is not responding. Check SDA/SCL/3V3/GND and the pull-ups."));
    return;
  }
  const ImuSelfTest result = imu.runSelfTest();
  Serial.printf("WHO_AM_I      : 0x%02X\n", result.whoAmI);
  Serial.printf("Config applied: %s\n", result.configOk ? "yes" : "no");
  Serial.printf("Accel at rest : %.3f g -> %s\n", result.accelMagnitudeAtRest,
                result.accelPlausible ? "plausible" : "SUSPICIOUS (expect ~1.000 g)");
  Serial.printf("Gyro at rest  : %s\n", result.gyroPlausible ? "quiet" : "NOISY (expect < 10 deg/s)");
}

void runGyroBias() {
  Serial.println();
  Serial.println(F("Gyro zero-bias calibration: keep the device perfectly still..."));
  if (imu.calibrateGyroscope(300, 3)) {
    const ImuBias bias = imu.bias();
    Serial.printf("Gyro bias     : X %.2f  Y %.2f  Z %.2f deg/s\n", bias.gyroX, bias.gyroY, bias.gyroZ);
  } else {
    Serial.println(F("Gyro calibration failed."));
  }
}

/**
 * Captures the neutral posture and stores it. Blocking by design: it is only
 * called from an explicit user action (serial 'c' or the app's calibrate
 * button) and the wearer must stand still while it runs.
 */
bool performNeutralCalibration(char* message, size_t messageLen) {
  if (!imu.isConnected()) {
    snprintf(message, messageLen, "Aborted: MPU6050 is not responding.");
    haptics.play(VIBRATION_PATTERN_TRIPLE, 70);
    return false;
  }

  haptics.play(VIBRATION_PATTERN_SINGLE, 60);  // "get ready"
  delay(3000);

  char detail[96] = {0};
  PostureBaseline captured = {};
  const CalibrationOutcome outcome =
      captureNeutralPosture(imu, captured, POSTURE_CALIBRATION_SAMPLES,
                            POSTURE_CALIBRATION_INTERVAL_MS,
                            POSTURE_CALIBRATION_TIMEOUT_MS, detail, sizeof(detail));

  if (outcome != CALIBRATION_OK) {
    snprintf(message, messageLen, "%s (%s)", calibrationOutcomeName(outcome), detail);
    haptics.play(VIBRATION_PATTERN_TRIPLE, 80);
    return false;
  }

  // The user is guaranteed to be still, so refresh the gyro bias now too.
  imu.calibrateGyroscope(150, 3);
  posture.setBaseline(captured.pitch, captured.roll, millis());

  StoredCalibration record = {};
  buildCalibrationRecord(posture.baseline(), imu.bias(), record);
  const bool stored = calibrationStore.save(record);

  g_state = DEVICE_STATE_RUNNING;
  snprintf(message, messageLen,
           "Calibrated: pitch %.2f deg, roll %.2f deg (%s). "
           "Slouch deliberately to verify the alert.",
           captured.pitch, captured.roll,
           stored ? "stored in NVS" : "NOT stored - NVS unavailable");
  haptics.play(VIBRATION_PATTERN_DOUBLE, 90);
  return true;
}

void runNeutralCalibration() {
  Serial.println();
  Serial.println(F("=== NEUTRAL POSTURE CALIBRATION ==="));
  Serial.println(F("Sit or stand in the posture you want the device to treat as correct."));
  Serial.println(F("Keep still and look straight ahead. Capture starts in 3 seconds..."));

  char message[160] = {0};
  if (performNeutralCalibration(message, sizeof(message))) {
    Serial.println(message);
  } else {
    Serial.printf("Calibration failed: %s\n", message);
  }
}

void eraseCalibration() {
  calibrationStore.clear();
  posture.clearBaseline();
  g_state = DEVICE_STATE_NEEDS_CALIBRATION;
  Serial.println(F("Stored calibration erased. Send 'c' to calibrate again."));
}

TelemetrySnapshot buildTelemetry() {
  TelemetrySnapshot value = {};
  const PostureResult& result = posture.result();
  const PostureClassification classification =
      classifyPosture(result, posture.baseline().valid, imu.isConnected(), g_logicalPower);

  value.sequence = g_readingSequence;
  value.uptimeMs = millis();
  value.powered = g_logicalPower;
  value.imuConnected = imu.isConnected();
  value.calibrated = posture.baseline().valid;
  value.deviceState = deviceStateName(g_state);
  value.postureState = PostureDetector::stateName(result.state);
  value.postureLabel = classification.label;
  value.postureDetail = classification.detail;
  value.severity = classification.severity;
  value.pitch = result.pitch;
  value.roll = result.roll;
  value.deviationPitch = result.deviationPitch;
  value.deviationRoll = result.deviationRoll;
  value.deviation = result.deviationMagnitude;
  value.badDurationMs = result.badDurationMs;
  value.inCooldown = result.inCooldown;
  value.alerts = g_slouchAlerts;
  value.batteryVolts = battery.voltage();
  value.batteryPercent = battery.percent();
  value.batteryStatus = battery.statusText();
  value.batteryLow = battery.isLow();
  value.batteryCritical = battery.isCritical();
  value.hapticsEnabled = g_hapticsEnabled;
  value.baselinePitch = posture.baseline().pitch;
  value.baselineRoll = posture.baseline().roll;
  value.imuErrors = imu.errorCount();
  return value;
}

bool calibrateFromApp(char* message, size_t messageLen) {
  return performNeutralCalibration(message, messageLen);
}

bool eraseCalibrationFromApp(char* message, size_t messageLen) {
  eraseCalibration();
  snprintf(message, messageLen, "Stored calibration erased. Calibrate before use.");
  return true;
}

void testHapticsFromApp() {
  haptics.play(VIBRATION_PATTERN_DOUBLE, 100);
}

void printNetworkStatus() {
  Serial.println();
  Serial.println(F("-- network / app API --"));
  if (!telemetry.enabled()) {
    Serial.println(F("Wi-Fi        : disabled (no credentials configured)"));
    Serial.println(F("Configure    : common/network_secrets.h (see .example)"));
    return;
  }
  if (telemetry.connected()) {
    Serial.printf("Wi-Fi        : connected, IP %s, RSSI %ld dBm\n",
                  telemetry.ip(), (long)telemetry.rssi());
    Serial.printf("API          : http://%s/api/reading\n", telemetry.ip());
    Serial.printf("mDNS         : http://%s.local/\n", WIFI_HOSTNAME);
    Serial.printf("Discovery    : UDP port %u\n", (unsigned)WIFI_DISCOVERY_PORT);
  } else {
    Serial.println(F("Wi-Fi        : not connected (retrying in the background)"));
  }
}

void handleSerialCommands() {
#if APP_ENABLE_SERIAL_COMMANDS
  while (Serial.available() > 0) {
    const char command = (char)Serial.read();
    switch (command) {
      case 'h': case '?': printHelp(); break;
      case 's': printStatus(); break;
      case 'c': runNeutralCalibration(); g_lastReportMs = millis(); break;
      case 'g': runGyroBias(); break;
      case 'i': runImuSelfTest(); break;
      case 'b': printBatteryDetail(); break;
      case 'm': haptics.play(VIBRATION_PATTERN_DOUBLE, 100); Serial.println(F("Haptic test fired.")); break;
      case 'd':
        battery.sampleNow(millis());
        displayShowVoltage(battery.voltage(), false);
        Serial.printf("Display test: showing %.2f V\n", battery.voltage());
        break;
      case 'x': eraseCalibration(); break;
      case 'l': printGpioAssignment(); break;
      case 'w': printNetworkStatus(); break;
      case '\r': case '\n': case ' ': break;
      default:
        Serial.printf("Unknown command '%c' - send 'h' for help.\n", command);
        break;
    }
  }
#endif
}

/** Applies a logical power state change. The cell stays connected either way. */
void setLogicalPower(bool on) {
  g_logicalPower = on;
  if (!on) {
    haptics.stop();
    displayClear();
    if (PIN_STATUS_LED != PIN_NONE) digitalWrite(PIN_STATUS_LED, LOW);
    g_state = DEVICE_STATE_POWERED_OFF;
    Serial.println(F("[PWR] Logical power OFF (battery still connected)."));
    Serial.println(F("[PWR] Long press again to resume."));
  } else {
    g_state = posture.baseline().valid ? DEVICE_STATE_RUNNING : DEVICE_STATE_NEEDS_CALIBRATION;
    Serial.println(F("[PWR] Logical power ON."));
    haptics.play(VIBRATION_PATTERN_SINGLE, 70);
  }
}

void handleButton(uint32_t nowMs) {
  if (nowMs - g_lastButtonScanMs < BUTTON_SCAN_INTERVAL_MS) return;
  g_lastButtonScanMs = nowMs;

  // A single long press toggles power only after the double-press window has
  // passed, so a second press can turn it into a calibration instead.
  if (g_powerTogglePending && g_powerToggleArmed && nowMs >= g_powerToggleDeadlineMs) {
    g_powerTogglePending = false;
    g_powerToggleArmed = false;
    setLogicalPower(!g_logicalPower);
  }

  const PowerButtonEvent event = powerButton.update(nowMs);
  switch (event) {
    case POWER_BUTTON_EVENT_DOUBLE_LONG_PRESS:
      g_powerTogglePending = false;
      g_powerToggleArmed = false;
      if (!g_logicalPower) {
        Serial.println(F("[PWR] Calibration ignored while logically powered off."));
        haptics.play(VIBRATION_PATTERN_TRIPLE, 70);
        break;
      }
      Serial.println(F("[PWR] Double long press - neutral posture calibration."));
      runNeutralCalibration();  // blocking by design (~4.5 s)
      g_lastReportMs = millis();
      break;

    case POWER_BUTTON_EVENT_LONG_PRESS:
      // Logical power only: the cell stays connected (see README, "real power
      // switching"), so the device must keep the serial port alive.
      g_powerTogglePending = true;
      g_powerToggleArmed = false;
      Serial.println(F("[PWR] Long press - release and press again within 1 s to calibrate."));
      break;

    case POWER_BUTTON_EVENT_SHORT_PRESS:
      if (!g_logicalPower) {
        Serial.println(F("[PWR] Short press ignored while powered down (use a long press)."));
        break;
      }
      // A short press is the "am I okay?" button: repeat the last posture
      // evaluation through the motor, no serial needed when worn.
      Serial.printf("[PWR] Short press - posture %s (deviation %.1f deg)\n",
                    PostureDetector::stateName(posture.state()),
                    posture.result().deviationMagnitude);
      if (posture.state() == POSTURE_STATE_GOOD) {
        haptics.play(VIBRATION_PATTERN_SINGLE, 60);
      } else {
        haptics.play(VIBRATION_PATTERN_TRIPLE, 80);
      }
      break;

    case POWER_BUTTON_EVENT_RELEASED:
      Serial.printf("[PWR] Released after %lu ms\n",
                    (unsigned long)powerButton.heldMillis(nowMs));
      if (g_powerTogglePending) {
        g_powerToggleArmed = true;
        g_powerToggleDeadlineMs = nowMs + BUTTON_DOUBLE_LONG_PRESS_GAP_MS;
      }
      break;

    default:
      break;
  }
}

void serviceImu(uint32_t nowMs) {
  // Fault path: retry the bus every 5 s instead of spinning on a dead sensor.
  if (!imu.isConnected()) {
    if (g_state != DEVICE_STATE_SENSOR_FAULT) {
      g_state = DEVICE_STATE_SENSOR_FAULT;
      Serial.println(F("[IMU] Communication lost - retrying every 5 s."));
    }
    if (nowMs - g_lastImuRetryMs >= 5000) {
      g_lastImuRetryMs = nowMs;
      if (imu.reinit()) {
        Serial.println(F("[IMU] Recovered."));
        g_state = posture.baseline().valid ? DEVICE_STATE_RUNNING : DEVICE_STATE_NEEDS_CALIBRATION;
      }
    }
    return;
  }

  if (nowMs - g_lastImuSampleMs < IMU_SAMPLE_INTERVAL_MS) return;
  g_lastImuSampleMs = nowMs;

  if (!imu.update()) {
    g_lastImuSampleMs = nowMs;
    return;
  }

  const PostureResult result = posture.evaluate(imu.sample(), nowMs);
  g_readingSequence++;

  const PostureEvent event = posture.consumeEvent();
  if (event == POSTURE_EVENT_SLOUCH_CONFIRMED) {
    g_slouchAlerts++;
    const bool hapticsAllowed = g_hapticsEnabled && g_logicalPower &&
                                battery.percent() > APP_HAPTICS_DISABLE_BELOW_PCT &&
                                !battery.isCritical();
    if (hapticsAllowed) {
      haptics.playPulses(APP_ALERT_PATTERN_PULSES, APP_ALERT_INTENSITY_PCT);
    }
    Serial.printf("[POSTURE] Slouch confirmed: deviation %.1f deg (pitch %+.1f, roll %+.1f) in %lu ms%s\n",
                  result.deviationMagnitude, result.deviationPitch, result.deviationRoll,
                  (unsigned long)result.badDurationMs,
                  hapticsAllowed ? "" : " [haptics suppressed]");
  } else if (event == POSTURE_EVENT_RECOVERED) {
    Serial.printf("[POSTURE] Posture recovered: deviation %.1f deg\n", result.deviationMagnitude);
  }
}

void serviceBattery(uint32_t nowMs) {
  // update() returns false on a scheduled no-op and on a fault; a fault must
  // still reach the status handler below.
  const bool sampled = battery.update(nowMs);
  if (!sampled && !battery.isFault()) return;

  if (battery.statusChanged()) {
    switch (battery.status()) {
      case BATTERY_STATUS_LOW:
        g_hapticsEnabled = true;
        Serial.printf("[BATTERY] Low: %.2f V (%u%%). Please charge soon.\n",
                      battery.voltage(), (unsigned)battery.percent());
        break;
      case BATTERY_STATUS_CRITICAL:
        g_hapticsEnabled = false;
        Serial.printf("[BATTERY] CRITICAL: %.2f V (%u%%). Haptics disabled, charge now.\n",
                      battery.voltage(), (unsigned)battery.percent());
        break;
      case BATTERY_STATUS_FAULT:
        Serial.println(F("[BATTERY] Reading out of range - check the divider and the ADC wiring."));
        break;
      case BATTERY_STATUS_OK:
        if (g_lastLowBatteryState) g_hapticsEnabled = true;
        Serial.printf("[BATTERY] Back to normal: %.2f V\n", battery.voltage());
        break;
      default:
        break;
    }
    g_lastLowBatteryState = battery.isLow() || battery.isCritical();
  }
}

void serviceDisplay(uint32_t nowMs) {
  if (nowMs - g_lastDisplayMs < DISPLAY_UPDATE_INTERVAL_MS) return;
  g_lastDisplayMs = nowMs;
  displayShowVoltage(battery.voltage(), battery.isLow() || battery.isCritical());
}

void serviceStatusLed(uint32_t nowMs) {
#if STATUS_LED_ENABLED
  if (PIN_STATUS_LED == PIN_NONE) return;
  if (nowMs - g_lastLedMs < STATUS_LED_INTERVAL_MS) return;
  g_lastLedMs = nowMs;

  if (!g_logicalPower) {
    digitalWrite(PIN_STATUS_LED, LOW);  // off when powered down
    return;
  }
  if (g_state == DEVICE_STATE_NEEDS_CALIBRATION) {
    g_ledState = !g_ledState;  // slow blink = calibration required
  } else if (imu.isConnected()) {
    g_ledState = true;         // solid = healthy
  } else {
    g_ledState = !g_ledState;  // blink = fault
  }
  digitalWrite(PIN_STATUS_LED, g_ledState ? HIGH : LOW);
#endif
}

void serviceReports(uint32_t nowMs) {
  if (nowMs - g_lastReportMs < SERIAL_REPORT_INTERVAL_MS) return;
  g_lastReportMs = nowMs;

  const PostureResult& result = posture.result();
  Serial.printf("[%7lu] %-10s p=%5.1f r=%5.1f dev=%5.1f %-7s bat=%.2fV/%3u%% %s\n",
                (unsigned long)nowMs, deviceStateName(g_state), result.pitch, result.roll,
                result.deviationMagnitude, PostureDetector::stateName(result.state),
                battery.voltage(), (unsigned)battery.percent(), battery.statusText());

  if (nowMs - g_lastDiagnosticMs >= APP_DIAGNOSTIC_INTERVAL_MS) {
    g_lastDiagnosticMs = nowMs;
    Serial.printf("           heap=%lu imuErr=%lu alerts=%lu baseline=%s\n",
                  (unsigned long)ESP.getFreeHeap(), (unsigned long)imu.errorCount(),
                  (unsigned long)g_slouchAlerts,
                  posture.baseline().valid ? "ok" : "missing");
  }
}

// ============================================================================
//  setup / loop
// ============================================================================
void setup() {
  Serial.begin(SERIAL_BAUD_RATE);
  delay(SERIAL_SETTLE_DELAY_MS);

  serialPrintBanner("posture_corrector (main firmware)");
  serialPrintChipInfo();
  Serial.printf("Reset reason  : %s\n", serialResetReason());

#if PIN_STATUS_LED != PIN_NONE
  pinMode(PIN_STATUS_LED, OUTPUT);
  digitalWrite(PIN_STATUS_LED, LOW);
#endif

  // --- module initialisation --------------------------------------------
  posture.configure(POSTURE_ENTER_THRESHOLD_DEG, POSTURE_EXIT_THRESHOLD_DEG,
                    POSTURE_PERSISTENCE_MS, POSTURE_COOLDOWN_MS,
                    POSTURE_MIN_DOMINANT_AXIS_DEG);

  if (!haptics.begin()) {
    Serial.println(F("[WARN] Vibration motor pin not configured - haptics disabled."));
    g_hapticsEnabled = false;
  }
  battery.begin();
  powerButton.begin();
  displayBegin();

  // The network is optional: without credentials the device works exactly as
  // before and the app simply reports that it cannot reach the API.
  const NetworkActions networkActions = {buildTelemetry, calibrateFromApp,
                                         eraseCalibrationFromApp, testHapticsFromApp};
  telemetry.begin(WIFI_SSID, WIFI_PASSWORD, WIFI_HOSTNAME, networkActions);

  if (!calibrationStore.begin("posture")) {
    Serial.println(F("[WARN] NVS unavailable - the baseline will not persist."));
  }

  // --- power-up self test ------------------------------------------------
  Serial.println();
  Serial.println(F("-- power-up self test --"));

  const bool imuOk = imu.begin();
  if (imuOk) {
    Serial.printf("[OK]   MPU6050 answered at 0x%02X (WHO_AM_I 0x%02X)\n",
                  imu.address(), imu.lastWhoAmI());
    if (imu.lastWhoAmI() != 0x68) {
      Serial.println(F("[WARN] WHO_AM_I is not 0x68 - clone part, register compatible."));
    }
    runImuSelfTest();
  } else {
    Serial.printf("[FAIL] MPU6050 not responding at 0x%02X (%s)\n",
                  imu.address(), Mpu6050Handler::i2cErrorName(imu.lastI2cError()));
    g_state = DEVICE_STATE_SENSOR_FAULT;
  }

  battery.sampleNow(millis());
  if (battery.isFault()) {
    Serial.printf("[FAIL] Battery reading %.2f V is outside %.2f-%.2f V - check the divider.\n",
                  battery.voltage(), BATTERY_PLAUSIBLE_MIN_V, BATTERY_PLAUSIBLE_MAX_V);
  } else {
    Serial.printf("[OK]   Battery %.2f V (%u%%) %s\n", battery.voltage(),
                  (unsigned)battery.percent(), battery.statusText());
  }

  // --- restore the stored neutral posture -------------------------------
  StoredCalibration storedRecord = {};
  if (imuOk && calibrationStore.load(storedRecord)) {
    if (applyCalibrationRecord(storedRecord, imu, posture, millis())) {
      Serial.printf("[OK]   Baseline restored: pitch %.2f deg, roll %.2f deg\n",
                    storedRecord.baselinePitch, storedRecord.baselineRoll);
      g_state = DEVICE_STATE_RUNNING;
    } else {
      Serial.println(F("[WARN] Stored calibration rejected - recalibrate."));
      g_state = DEVICE_STATE_NEEDS_CALIBRATION;
    }
  } else {
    g_state = imuOk ? DEVICE_STATE_NEEDS_CALIBRATION : DEVICE_STATE_SENSOR_FAULT;
  }

  if (g_state == DEVICE_STATE_NEEDS_CALIBRATION) {
    Serial.println();
    Serial.println(F("=== CALIBRATION REQUIRED ==="));
    Serial.println(F("1. Fit the device: upper back, between the shoulder blades."));
    Serial.println(F("2. Sit or stand upright in your reference posture."));
    Serial.println(F("3. Send 'c' over serial, or double long-press the button (see help)."));
    haptics.play(VIBRATION_PATTERN_DOUBLE, 70);
  } else if (g_state == DEVICE_STATE_RUNNING) {
    haptics.play(VIBRATION_PATTERN_SINGLE, 80);
  }

  Serial.printf("Boot complete: state=%s, motor=%s, display=%d\n",
                deviceStateName(g_state), haptics.isActive() ? "ready" : "idle",
                SEGMENT_DISPLAY_TYPE);
  printHelp();
  g_lastReportMs = millis();
  g_lastDiagnosticMs = millis();
}

void loop() {
  const uint32_t now = millis();

  handleButton(now);
  handleSerialCommands();
  haptics.update(now);
  telemetry.update(now);

  if (!g_logicalPower) {
    // Logical power-off: sensing, display and alerts stop, the MCU keeps
    // running so the button can bring the device back.
    return;
  }

  serviceImu(now);
  serviceBattery(now);
  serviceDisplay(now);
  serviceStatusLed(now);
  serviceReports(now);
}
