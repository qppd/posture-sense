#ifndef BATTERY_MONITOR_H
#define BATTERY_MONITOR_H

#include <Arduino.h>
#include "../../common/power_config.h"

/**
 * ============================================================================
 *  Battery monitor - divider ADC -> volts -> percent -> status
 * ----------------------------------------------------------------------------
 *  SAFETY: the cell never reaches a GPIO. It only reaches the ADC through the
 *  100k/100k divider, which halves 4.20 V to 2.10 V. Maximum divider input
 *  with the ESP32's 11 dB attenuation is 3.1 V * 2 = 6.2 V, so even a wrong
 *  battery (e.g. 2 cells in series) would be clipped, not destroyed - but a
 *  2-cell pack must never be connected to this hardware.
 *
 *  Accuracy notes:
 *   * analogReadMilliVolts() uses the eFuse ADC calibration of the chip, so it
 *     is far better than a raw counts * 3.3/4095 conversion.
 *   * The divider's Thevenin impedance is 50 kOhm with 100k/100k, which is high
 *     for the ESP32 ADC. The 100 nF capacitor at the tap is required; if the
 *     readings are noisy, drop to 47k/47k or buffer with an op-amp.
 *   * Under load the cell voltage droops. The percentage is therefore an
 *     estimate, not a fuel gauge; it is calibrated for a settled reading.
 * ============================================================================
 */

enum BatteryStatus : uint8_t {
  BATTERY_STATUS_UNKNOWN = 0,
  BATTERY_STATUS_OK,
  BATTERY_STATUS_LOW,
  BATTERY_STATUS_CRITICAL,
  BATTERY_STATUS_FAULT
};

struct BatteryReading {
  bool valid;             // false when the value is outside the plausible window
  float volts;            // filtered battery terminal voltage
  uint8_t percent;        // 0..100 estimate
  uint16_t rawAdc;        // averaged raw counts, diagnostics only
  uint32_t timestampMs;
  BatteryStatus status;
};

class BatteryMonitor {
 public:
  BatteryMonitor();

  /** Configures the ADC pin. Call once in setup(). */
  void begin();

  /** Samples at most once per BATTERY_SAMPLE_INTERVAL_MS. Returns true on a new reading. */
  bool update(uint32_t nowMs);

  /** Forces an immediate sample (used by interactive diagnostics). */
  bool sampleNow(uint32_t nowMs);

  const BatteryReading& reading() const { return _reading; }
  float voltage() const { return _reading.volts; }
  uint8_t percent() const { return _reading.percent; }
  BatteryStatus status() const { return _reading.status; }
  bool isValid() const { return _reading.valid; }
  bool isLow() const { return _reading.status == BATTERY_STATUS_LOW; }
  bool isCritical() const { return _reading.status == BATTERY_STATUS_CRITICAL; }
  bool isFault() const { return _reading.status == BATTERY_STATUS_FAULT; }

  /** True exactly once after the status changes (edge detection for alerts). */
  bool statusChanged();

  float minimumVolts() const { return _minVolts; }
  float maximumVolts() const { return _maxVolts; }

  const char* statusText() const;
  void printReport(Stream& out) const;

  static const char* statusName(BatteryStatus status);

 private:
  BatteryReading _reading;
  BatteryStatus _lastReportedStatus;
  uint32_t _lastSampleMs;
  bool _primed;
  float _minVolts;
  float _maxVolts;
};

#endif  // BATTERY_MONITOR_H
