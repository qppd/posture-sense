#ifndef ESP_COMMON_POWER_CONFIG_H
#define ESP_COMMON_POWER_CONFIG_H

#include <Arduino.h>
#include "pin_config.h"

/**
 * ============================================================================
 *  Power path and battery gauge configuration
 * ----------------------------------------------------------------------------
 *  Intended power chain (each block has exactly one job):
 *
 *    [ Li-ion 3.7 V 5000 mAh ]
 *            |                         TP4056 : charges the cell only.
 *            +--> TP4056 B+/B-             It is NOT a regulator and its
 *            |                              OUT+/OUT- must never feed the
 *            |                              ESP32 3V3 rail directly.
 *            +--> LM2577 boost (5.0 V out) -> ESP32 DevKit 5V/VIN pin
 *            |                              (the DevKit's own 3.3 V regulator
 *            |                               then powers the ESP32 and the
 *            |                               MPU6050 / display).
 *            +--> 100k/100k divider -> GPIO34 (ADC1_CH6)  <- battery sense
 *
 *  Why 5 V into VIN: the ESP32 DevKit regulator (AMS1117-3.3) needs >4.4 V
 *  dropout headroom. Feeding a boosted 5 V into VIN is the intended use; the
 *  5 V rail also feeds the vibration motor driver.
 *
 *  LM2577 output must be adjusted to 5.0 V *before* connecting the DevKit,
 *  with the battery connected and no load, using its feedback trimmer.
 * ============================================================================
 */

// ---------------------------------------------------------- voltage divider --
// R1 = battery side (to BATT+), R2 = ground side (to ADC tap).
#define POWER_DIVIDER_R1_OHMS      100000.0f
#define POWER_DIVIDER_R2_OHMS      100000.0f

// Ratio "battery volts per ADC volt". With 100k/100k this is 2.0, so a fully
// charged 4.20 V cell presents 2.10 V to the ADC - inside the ~3.1 V limit of
// the 11 dB attenuation setting.
#define POWER_DIVIDER_RATIO  ((POWER_DIVIDER_R1_OHMS + POWER_DIVIDER_R2_OHMS) / POWER_DIVIDER_R2_OHMS)

// Absolute input limits. `analogReadMilliVolts()` saturates near 3100 mV with
// the default 11 dB attenuation, so a divider ratio below 1.4 would clip.
#define POWER_ADC_MAX_MV            3100.0f
#define POWER_DIVIDER_MAX_SAFE_V    (POWER_ADC_MAX_MV * POWER_DIVIDER_RATIO / 1000.0f)

// ------------------------------------------------------------ ADC sampling --
#define POWER_ADC_SAMPLES           16       // averaged per measurement
#define POWER_ADC_SAMPLE_DELAY_US   300      // lets the ADC input settle
#define POWER_ADC_OVERSAMPLE_SHIFT  2        // extra 16x oversampling (0 = off)

// Trimpot for the real-world mismatch between the theoretical ratio, the
// resistor tolerance and the ADC's residual error. Measure with a multimeter
// and adjust: calibrationFactor = measuredVolts / reportedVolts.
#define POWER_ADC_CALIBRATION_FACTOR 1.000f

// -------------------------------------------------------- cell characteristics
#define BATTERY_NOMINAL_VOLTAGE     3.70f
#define BATTERY_FULL_VOLTAGE        4.20f
#define BATTERY_EMPTY_VOLTAGE       3.20f
#define BATTERY_CAPACITY_MAH        5000.0f

// Warning thresholds (measured under the actual device load).
#define BATTERY_LOW_WARNING_V       3.50f    // show "low battery" advisory
#define BATTERY_CRITICAL_V          3.35f    // stop haptic feedback soon
#define BATTERY_SHUTDOWN_V          3.20f    // ask the user to charge the device

// Readings outside this window are treated as a wiring/ADC fault, not as a
// real battery voltage (open divider, shorted tap, ADC unconnected).
#define BATTERY_PLAUSIBLE_MIN_V     2.50f
#define BATTERY_PLAUSIBLE_MAX_V     4.45f

/**
 * Configurable Li-ion discharge curve (open-circuit approximations).
 * Percentages are interpolated linearly between the points, high to low.
 * 5000 mAh cells are typically 4.35-4.40 V chemistries, but the TP4056 stops
 * at 4.2 V, so the curve tops out at 4.2 V.
 */
struct BatteryCurvePoint {
  float voltage;
  uint8_t percent;
};

static const BatteryCurvePoint kBatteryDischargeCurve[] = {
    {4.20f, 100}, {4.10f, 90}, {4.00f, 80}, {3.92f, 70}, {3.85f, 60},
    {3.80f, 50},  {3.75f, 40}, {3.72f, 30}, {3.68f, 20}, {3.60f, 10},
    {3.45f, 5},   {3.30f, 2},  {3.20f, 0},
};
static const uint8_t kBatteryDischargeCurveLength =
    sizeof(kBatteryDischargeCurve) / sizeof(kBatteryDischargeCurve[0]);

// ============================================================================
//  Shared helpers - the single implementation used by every sketch.
// ============================================================================

/** Averaged, eFuse-calibrated millivolts at the ADC pin (not the battery). */
static inline uint32_t powerReadAdcMilliVolts() {
  uint32_t sum = 0;
  for (uint8_t i = 0; i < POWER_ADC_SAMPLES; i++) {
    sum += analogReadMilliVolts(PIN_BATTERY_ADC);
    delayMicroseconds(POWER_ADC_SAMPLE_DELAY_US);
  }
  return sum / POWER_ADC_SAMPLES;
}

/** Averaged raw ADC counts (0..4095) - only used for diagnostics. */
static inline uint16_t powerReadAdcRaw() {
  uint32_t sum = 0;
  for (uint8_t i = 0; i < POWER_ADC_SAMPLES; i++) {
    sum += (uint32_t)analogRead(PIN_BATTERY_ADC);
    delayMicroseconds(POWER_ADC_SAMPLE_DELAY_US);
  }
  return (uint16_t)(sum / POWER_ADC_SAMPLES);
}

/** Battery terminal voltage in volts, divider ratio and trim applied. */
static inline float powerReadBatteryVolts() {
  const float pinVolts = (powerReadAdcMilliVolts() / 1000.0f) * POWER_DIVIDER_RATIO;
  return pinVolts * POWER_ADC_CALIBRATION_FACTOR;
}

/** Linear interpolation over kBatteryDischargeCurve, clamped to 0..100. */
static inline uint8_t powerVoltsToPercent(float volts) {
  if (volts >= kBatteryDischargeCurve[0].voltage) return 100;
  const uint8_t last = kBatteryDischargeCurveLength - 1;
  if (volts <= kBatteryDischargeCurve[last].voltage) return 0;

  for (uint8_t i = 0; i < last; i++) {
    const float hiV = kBatteryDischargeCurve[i].voltage;
    const float loV = kBatteryDischargeCurve[i + 1].voltage;
    if (volts <= hiV && volts >= loV) {
      const float span = hiV - loV;
      const float t = (span <= 0.0f) ? 0.0f : (volts - loV) / span;
      const float hiP = kBatteryDischargeCurve[i].percent;
      const float loP = kBatteryDischargeCurve[i + 1].percent;
      return (uint8_t)(loP + t * (hiP - loP) + 0.5f);
    }
  }
  return 0;
}

#endif  // ESP_COMMON_POWER_CONFIG_H
