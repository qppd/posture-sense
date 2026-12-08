/**
 * ============================================================================
 *  TEST 04 - Battery voltage monitoring
 * ----------------------------------------------------------------------------
 *  MEASUREMENT CIRCUIT (do not shortcut it):
 *
 *    BATT+ (3.0-4.2 V) ---[ R1 100k ]---*---[ R2 100k ]--- GND
 *                                       |
 *                                  ----+---- 100 nF to GND
 *                                       |
 *                                   GPIO34 (ADC1_CH6)
 *
 *  * 4.20 V at the cell becomes 2.10 V at the pin: inside the ~3.1 V limit of
 *    the ESP32 ADC (11 dB attenuation). Never exceed 3.3 V on an ADC pin.
 *  * GPIO34 is input-only. That is fine (we only read) and it is on ADC1, which
 *    keeps working when WiFi is enabled later (ADC2 is shared with the radio).
 *  * 100k/100k draws 21 uA from the cell. The 100 nF capacitor is what makes
 *    this work: the ADC needs a low impedance source, and the divider alone is
 *    50 kOhm. If readings are noisy or 0.1 V off, use 47k/47k (46 uA) or add an
 *    op-amp buffer such as MCP6002.
 *  * The TP4056 is a CHARGER, not a regulator, and the LM2577 is a BOOST
 *    CONVERTER, not a charger. The divider measures the cell itself, before the
 *    boost converter. While charging, the measured voltage is the charger's
 *    output (up to ~4.2 V), not the settled cell voltage.
 * ============================================================================
 */

#include <Arduino.h>
#include "../../common/config.h"
#include "../../common/pin_config.h"
#include "../../common/power_config.h"
#include "../../common/serial_utils.h"

static const char* kSketchName = "04_battery_voltage";

static uint32_t g_lastSampleMs = 0;
static uint32_t g_lastReportMs = 0;
static float g_minVolts = 99.0f;
static float g_maxVolts = 0.0f;
static uint32_t g_warningCount = 0;
static bool g_lastLowState = false;

void printDividerMath() {
  Serial.println();
  Serial.println(F("-- divider --"));
  Serial.printf("R1 = %.0f ohm (battery side), R2 = %.0f ohm (ground side)\n",
                POWER_DIVIDER_R1_OHMS, POWER_DIVIDER_R2_OHMS);
  Serial.printf("Ratio          : %.3f  (battery volts per ADC volt)\n", POWER_DIVIDER_RATIO);
  Serial.printf("4.20 V cell    -> %.3f V at GPIO%d\n",
                BATTERY_FULL_VOLTAGE / POWER_DIVIDER_RATIO, PIN_BATTERY_ADC);
  Serial.printf("ADC input limit: %.0f mV -> max measurable %.2f V\n",
                POWER_ADC_MAX_MV, POWER_DIVIDER_MAX_SAFE_V);
  Serial.printf("Divider current: %.1f uA at 4.2 V\n",
                (BATTERY_FULL_VOLTAGE / (POWER_DIVIDER_R1_OHMS + POWER_DIVIDER_R2_OHMS)) * 1e6f);

  if (POWER_DIVIDER_MAX_SAFE_V < BATTERY_PLAUSIBLE_MAX_V) {
    Serial.println(F("WARNING: the divider ratio does not cover the full cell range."));
    Serial.println(F("         Increase R1 or lower R2 so that 4.2 V maps below 3.1 V."));
  }
}

void printCalibrationInstructions() {
  Serial.println();
  Serial.println(F("------------------------------------------------------"));
  Serial.println(F(" ADC CALIBRATION PROCEDURE"));
  Serial.println(F("------------------------------------------------------"));
  Serial.println(F(" 1. Charge the cell, disconnect the charger, wait 1 minute."));
  Serial.println(F(" 2. Measure BATT+ to GND with a multimeter (e.g. 4.11 V)."));
  Serial.println(F(" 3. Compare with the 'reported' value in the output below."));
  Serial.println(F(" 4. Set POWER_ADC_CALIBRATION_FACTOR in common/power_config.h to"));
  Serial.println(F("        factor = multimeter_volts / reported_volts"));
  Serial.println(F("    (the current factor is multiplied in, so adjust relatively)."));
  Serial.println(F(" 5. Re-flash and confirm the error is below 0.03 V."));
  Serial.println(F(" Analog read uses the chip's eFuse calibration via"));
  Serial.println(F(" analogReadMilliVolts(), so the residual error is mostly the"));
  Serial.println(F(" resistor tolerance of the divider, not the ADC."));
  Serial.println(F("------------------------------------------------------"));
}

void printHelp() {
  Serial.println();
  Serial.println(F("Commands:"));
  Serial.println(F("  h  help            s  statistics"));
  Serial.println(F("  d  dump 20 samples (raw counts + millivolts)"));
  Serial.println(F("  r  reset min/max   i  divider + calibration info"));
}

void printStatistics() {
  Serial.println();
  Serial.println(F("-- statistics --"));
  Serial.printf("Samples min/max : %.3f V / %.3f V\n",
                g_minVolts > 90.0f ? 0.0f : g_minVolts, g_maxVolts);
  Serial.printf("Low warnings    : %lu\n", (unsigned long)g_warningCount);
  Serial.printf("Thresholds      : low %.2f V, critical %.2f V, shutdown %.2f V\n",
                BATTERY_LOW_WARNING_V, BATTERY_CRITICAL_V, BATTERY_SHUTDOWN_V);
  Serial.printf("Plausible window: %.2f - %.2f V\n",
                BATTERY_PLAUSIBLE_MIN_V, BATTERY_PLAUSIBLE_MAX_V);
  Serial.printf("Curve points    : %u\n", (unsigned)kBatteryDischargeCurveLength);
}

void setup() {
  Serial.begin(SERIAL_BAUD_RATE);
  delay(SERIAL_SETTLE_DELAY_MS);

  serialPrintBanner(kSketchName);
  analogReadResolution(12);
  pinMode(PIN_BATTERY_ADC, INPUT);

  Serial.printf("ADC pin: GPIO%d (ADC1), %u samples averaged per reading\n",
                PIN_BATTERY_ADC, POWER_ADC_SAMPLES);
  printDividerMath();
  printCalibrationInstructions();
  printHelp();

  Serial.println();
  Serial.println(F("TEST 04 RESULT: first reading below must be within 0.1 V of a multimeter."));
  Serial.println(F("  time     raw   pin_mV   battery   %%   status"));
}

void loop() {
  const uint32_t now = millis();

  if (now - g_lastSampleMs >= BATTERY_SAMPLE_INTERVAL_MS) {
    g_lastSampleMs = now;

    const uint16_t raw = powerReadAdcRaw();
    const uint32_t pinMillivolts = powerReadAdcMilliVolts();
    const float volts = powerReadBatteryVolts();
    const uint8_t percent = powerVoltsToPercent(volts);

    const bool plausible = (volts > BATTERY_PLAUSIBLE_MIN_V) &&
                           (volts < BATTERY_PLAUSIBLE_MAX_V);

    if (plausible) {
      if (volts < g_minVolts) g_minVolts = volts;
      if (volts > g_maxVolts) g_maxVolts = volts;
    }

    const bool isLow = plausible && (volts <= BATTERY_LOW_WARNING_V);
    const bool isCritical = plausible && (volts <= BATTERY_CRITICAL_V);

    if (!plausible) {
      Serial.printf("[%6lu] raw=%4u pin=%4lu mV  -> %.3f V  FAULT: outside %.2f-%.2f V\n",
                    (unsigned long)now, raw, (unsigned long)pinMillivolts, volts,
                    BATTERY_PLAUSIBLE_MIN_V, BATTERY_PLAUSIBLE_MAX_V);
      Serial.println(F("         Check: divider connected? GPIO34 correct? 100 nF fitted?"));
    } else {
      Serial.printf("[%6lu] raw=%4u pin=%4lu mV  -> %.3f V  %3u%%  %s%s\n",
                    (unsigned long)now, raw, (unsigned long)pinMillivolts, volts,
                    (unsigned)percent,
                    isCritical ? "CRITICAL" : (isLow ? "LOW" : "OK"),
                    isCritical ? " - charge now, do not keep discharging the cell"
                               : (isLow ? " - charge soon" : ""));
    }

    // Edge-triggered warnings only, so the log is readable.
    if (plausible && (isLow != g_lastLowState)) {
      g_lastLowState = isLow;
      if (isLow) {
        g_warningCount++;
        Serial.printf("!!! LOW BATTERY WARNING: %.3f V (%u%%) - %lu warning(s) so far\n",
                      volts, (unsigned)percent, (unsigned long)g_warningCount);
      } else {
        Serial.println(F("Battery back above the warning threshold."));
      }
    }

    // 10 s summary line, keeps long bench sessions readable.
    if (now - g_lastReportMs >= 10000) {
      g_lastReportMs = now;
      Serial.printf("-- 10 s summary: now %.3f V, min %.3f V, max %.3f V, heap %lu --\n",
                    volts, g_minVolts, g_maxVolts, (unsigned long)ESP.getFreeHeap());
    }
  }

  while (Serial.available() > 0) {
    const char c = (char)Serial.read();
    switch (c) {
      case 's': printStatistics(); break;
      case 'i': printDividerMath(); printCalibrationInstructions(); break;
      case 'r': g_minVolts = 99.0f; g_maxVolts = 0.0f;
        Serial.println(F("Min/max reset."));
        break;
      case 'd':
        Serial.println(F("-- raw samples (raw counts | pin mV | computed battery V) --"));
        for (uint8_t i = 0; i < 20; i++) {
          const uint16_t raw = powerReadAdcRaw();
          const uint32_t mv = powerReadAdcMilliVolts();
          Serial.printf("%4u | %4lu mV | %.3f V\n", raw, (unsigned long)mv,
                        powerReadBatteryVolts());
          delay(20);
        }
        break;
      case 'h': printHelp(); break;
      case '\r': case '\n': break;
      default: Serial.printf("Unknown command '%c'.\n", c); break;
    }
  }
}
