#ifndef ESP_COMMON_CONFIG_H
#define ESP_COMMON_CONFIG_H

/**
 * ============================================================================
 *  Posture Sense - shared firmware configuration
 * ----------------------------------------------------------------------------
 *  Every value in this file is a *tunable*: no sketch should hardcode a baud
 *  rate, threshold or interval. Test sketches and the main firmware both
 *  include this header so the bench tests validate the same numbers that the
 *  final application runs with.
 *
 *  Hardware target : ESP32 DevKit (ESP32-WROOM-32) - Arduino ESP32 core 2.0.x
 *                    and 3.x are both supported (see the PWM/I2C compatibility
 *                    guards in the module sources).
 *  Framework       : Arduino for ESP32
 * ============================================================================
 */

// ---------------------------------------------------------------- identity --
#define FW_PROJECT_NAME   "Posture Sense"
#define FW_VERSION        "1.0.0"
#define FW_BUILD_DATE     __DATE__
#define FW_BUILD_TIME     __TIME__

// ------------------------------------------------------------------- serial --
#define SERIAL_BAUD_RATE          115200
#define SERIAL_SETTLE_DELAY_MS    1200   // USB-UART bridge settle time at boot

// ------------------------------------------------------ loop rates (millis) --
// All periodic work is millis()-scheduled. Nothing in this firmware blocks
// except the user-initiated calibration routines.
#define IMU_SAMPLE_INTERVAL_MS        20      // 50 Hz sample rate
#define SERIAL_REPORT_INTERVAL_MS     250     // 4 Hz human readable report
#define BATTERY_SAMPLE_INTERVAL_MS    1000    // 1 Hz battery gauge
#define BUTTON_SCAN_INTERVAL_MS       5       // 200 Hz debounce scan
#define STATUS_LED_INTERVAL_MS        500

// --------------------------------------------------- posture: defaults ------
// Angles are absolute deviations from the calibrated neutral posture, in
// degrees, measured in the sensor plane. See posture_detection.cpp for the
// definition of the deviation magnitude.
#define POSTURE_ENTER_THRESHOLD_DEG      12.0f  // deviation that starts "slouch"
#define POSTURE_EXIT_THRESHOLD_DEG        8.0f  // deviation that clears "slouch"
#define POSTURE_PERSISTENCE_MS           2500   // must persist this long
#define POSTURE_COOLDOWN_MS              8000   // no new alert within this window
#define POSTURE_SAMPLE_ALPHA              0.25f  // accelerometer low-pass (0..1)
// A slouch candidate must also exceed this value on at least one axis. Without
// it, two small deviations on both axes could sum past the enter threshold and
// produce a false alert for a mostly sideways lean.
#define POSTURE_MIN_DOMINANT_AXIS_DEG     5.0f

// Neutral posture capture.
#define POSTURE_CALIBRATION_SAMPLES        120
#define POSTURE_CALIBRATION_INTERVAL_MS     10     // -> ~1.2 s of samples
#define POSTURE_CALIBRATION_TIMEOUT_MS     4000    // abort a stuck capture
#define POSTURE_CALIBRATION_MAX_TILT_STDDEV_DEG  2.0f  // movement rejection
#define POSTURE_CALIBRATION_MAX_GYRO_DPS         12.0f // rotation rejection
#define POSTURE_CALIBRATION_MIN_VALID_RATIO      0.80f

// ------------------------------------------------- vibration feedback -------
#define VIBRATION_DEFAULT_DURATION_MS     600
#define VIBRATION_DEFAULT_INTENSITY_PCT   100
#define VIBRATION_PWM_FREQUENCY_HZ        2000   // above the audible band
#define VIBRATION_PWM_RESOLUTION_BITS     10     // duty 0..1023
#define VIBRATION_MAX_CONTINUOUS_MS       3000   // safety cap, protects the coin motor

// ---------------------------------------------------------- power button ----
#define BUTTON_DEBOUNCE_MS          30
#define BUTTON_SHORT_PRESS_MIN_MS   50
#define BUTTON_LONG_PRESS_MS        2000
#define BUTTON_REPEAT_SUPPRESS_MS   250   // ignore re-triggers after a long press
// A long press is held back by this window before it toggles logical power: a
// second press inside the window is the "double long press" that starts the
// neutral-posture calibration instead. See controls/power_button.h.
#define BUTTON_DOUBLE_LONG_PRESS_GAP_MS  900

// ------------------------------------------------------------- status LED ---
#define STATUS_LED_ENABLED 1

// ------------------------------------------------------------- debug flags --
#define DEBUG_IMU_RAW_VALUES   0   // dump raw LSB values instead of deg/s, g
#define DEBUG_VERBOSE_I2C      0   // log every failed I2C transaction

#endif  // ESP_COMMON_CONFIG_H
