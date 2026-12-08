#pragma once
// battery_monitor.cpp - included by the sketch translation unit.

#include "battery_monitor.h"

namespace {
constexpr float kSmoothingAlpha = 0.30f;   // new-sample weight of the IIR filter
}  // namespace

BatteryMonitor::BatteryMonitor()
    : _reading{false, 0.0f, 0, 0, 0, BATTERY_STATUS_UNKNOWN},
      _lastReportedStatus(BATTERY_STATUS_UNKNOWN),
      _lastSampleMs(0),
      _primed(false),
      _minVolts(99.0f),
      _maxVolts(0.0f) {}

void BatteryMonitor::begin() {
  analogReadResolution(12);
  // Default attenuation on ESP32 is 11 dB (~0-3.1 V usable); the divider keeps
  // the tap at 2.1 V max, so no attenuation change is required. This is left
  // untouched on purpose to avoid version-specific ADC enum names.
  pinMode(PIN_BATTERY_ADC, INPUT);
  _reading.timestampMs = millis();
}

bool BatteryMonitor::update(uint32_t nowMs) {
  if (nowMs - _lastSampleMs < BATTERY_SAMPLE_INTERVAL_MS) return false;
  return sampleNow(nowMs);
}

bool BatteryMonitor::sampleNow(uint32_t nowMs) {
  _lastSampleMs = nowMs;

  const uint16_t raw = powerReadAdcRaw();
  const float voltsRaw = powerReadBatteryVolts();

  // Reject implausible values: an open divider reads ~0 V, a shorted divider
  // reads close to the cell voltage times 1 (i.e. > 4.45 V after the ratio).
  const bool plausible = (voltsRaw > BATTERY_PLAUSIBLE_MIN_V) &&
                         (voltsRaw < BATTERY_PLAUSIBLE_MAX_V);

  _reading.rawAdc = raw;
  _reading.timestampMs = nowMs;
  _reading.valid = plausible;

  if (!plausible) {
    // Do not smear a fault into the filter; report the raw value and flag it.
    _reading.volts = voltsRaw;
    _reading.percent = 0;
    _reading.status = BATTERY_STATUS_FAULT;
    return false;
  }

  if (!_primed) {
    _reading.volts = voltsRaw;
    _primed = true;
  } else {
    _reading.volts = kSmoothingAlpha * voltsRaw + (1.0f - kSmoothingAlpha) * _reading.volts;
  }

  _reading.percent = powerVoltsToPercent(_reading.volts);

  // BATTERY_SHUTDOWN_V is the lower end of the same critical band; both values
  // are reported as CRITICAL, the application decides when to advise charging.
  if (_reading.volts <= BATTERY_CRITICAL_V) {
    _reading.status = BATTERY_STATUS_CRITICAL;
  } else if (_reading.volts <= BATTERY_LOW_WARNING_V) {
    _reading.status = BATTERY_STATUS_LOW;
  } else {
    _reading.status = BATTERY_STATUS_OK;
  }

  if (_reading.volts < _minVolts) _minVolts = _reading.volts;
  if (_reading.volts > _maxVolts) _maxVolts = _reading.volts;
  return true;
}

bool BatteryMonitor::statusChanged() {
  if (_reading.status == _lastReportedStatus) return false;
  _lastReportedStatus = _reading.status;
  return true;
}

const char* BatteryMonitor::statusText() const { return statusName(_reading.status); }

const char* BatteryMonitor::statusName(BatteryStatus status) {
  switch (status) {
    case BATTERY_STATUS_OK:       return "OK";
    case BATTERY_STATUS_LOW:      return "LOW";
    case BATTERY_STATUS_CRITICAL: return "CRITICAL";
    case BATTERY_STATUS_FAULT:    return "FAULT";
    default:                      return "UNKNOWN";
  }
}

void BatteryMonitor::printReport(Stream& out) const {
  out.printf("Battery : %.3f V (%u%%) %s | raw=%u | range %.3f..%.3f V\n",
             _reading.volts,
             (unsigned)_reading.percent,
             statusText(),
             (unsigned)_reading.rawAdc,
             _minVolts > 90.0f ? 0.0f : _minVolts,
             _maxVolts);
}
