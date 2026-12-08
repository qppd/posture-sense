#ifndef ESP_COMMON_SERIAL_UTILS_H
#define ESP_COMMON_SERIAL_UTILS_H

#include <Arduino.h>
#include <esp_system.h>
#include <stdarg.h>
#include <stdio.h>
#include "config.h"

/**
 * ============================================================================
 *  Serial logging helpers shared by every sketch
 * ----------------------------------------------------------------------------
 *  Output style is intentionally identical across all tests so the bench
 *  procedure can use the same expected-output snippets everywhere:
 *
 *    [  12.345] INFO   message
 *    [  12.350] WARN   message
 *    [  12.355] ERROR  message
 *
 *  All helpers are `static inline` and header-only: including this file from
 *  several translation units cannot produce duplicate symbols.
 * ============================================================================
 */

static inline void serialPrintBanner(const char* sketchName) {
  Serial.println();
  Serial.println(F("======================================================"));
  Serial.print(F("  "));
  Serial.println(F(FW_PROJECT_NAME));
  Serial.print(F("  Firmware : "));
  Serial.println(F(FW_VERSION));
  Serial.print(F("  Sketch   : "));
  Serial.println(sketchName);
  Serial.print(F("  Built    : "));
  Serial.print(F(FW_BUILD_DATE));
  Serial.print(F(" "));
  Serial.println(F(FW_BUILD_TIME));
  Serial.println(F("======================================================"));
}

static inline void serialPrintChipInfo() {
  Serial.print(F("Chip      : "));
  Serial.println(ESP.getChipModel());
  Serial.print(F("Cores     : "));
  Serial.println(ESP.getChipCores());
  Serial.print(F("Revision  : "));
  Serial.println(ESP.getChipRevision());
  Serial.print(F("CPU clock : "));
  Serial.print(getCpuFrequencyMhz());
  Serial.println(F(" MHz"));
  Serial.print(F("Flash     : "));
  Serial.print(ESP.getFlashChipSize() / 1024);
  Serial.println(F(" KB"));
  Serial.print(F("Free heap : "));
  Serial.print(ESP.getFreeHeap());
  Serial.println(F(" bytes"));
  Serial.print(F("SDK       : "));
  Serial.println(ESP.getSdkVersion());
}

/** Human readable reset cause, useful in every test's boot log. */
static inline const char* serialResetReason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:   return "power-on reset";
    case ESP_RST_EXT:       return "external reset pin";
    case ESP_RST_SW:        return "software restart";
    case ESP_RST_PANIC:     return "panic / exception";
    case ESP_RST_INT_WDT:   return "interrupt watchdog";
    case ESP_RST_TASK_WDT:  return "task watchdog";
    case ESP_RST_WDT:       return "other watchdog";
    case ESP_RST_DEEPSLEEP: return "deep sleep wake";
    case ESP_RST_BROWNOUT:  return "brownout detector";
    case ESP_RST_SDIO:      return "SDIO reset";
    default:                return "unknown";
  }
}

static inline void serialSeparator(char c = '-', uint8_t len = 54) {
  for (uint8_t i = 0; i < len; i++) Serial.print(c);
  Serial.println();
}

// ------------------------------------------------------------------ printf ---
// Arduino-ESP32 exposes Serial.printf(); thin wrappers keep the prefix logic in
// one place instead of repeating it in every sketch.
static inline void logInfo(const char* fmt, ...) {
  char body[192];
  va_list args;
  va_start(args, fmt);
  vsnprintf(body, sizeof(body), fmt, args);
  va_end(args);
  Serial.printf("[%8lu] INFO   %s\n", (unsigned long)millis(), body);
}

static inline void logWarn(const char* fmt, ...) {
  char body[192];
  va_list args;
  va_start(args, fmt);
  vsnprintf(body, sizeof(body), fmt, args);
  va_end(args);
  Serial.printf("[%8lu] WARN   %s\n", (unsigned long)millis(), body);
}

static inline void logError(const char* fmt, ...) {
  char body[192];
  va_list args;
  va_start(args, fmt);
  vsnprintf(body, sizeof(body), fmt, args);
  va_end(args);
  Serial.printf("[%8lu] ERROR  %s\n", (unsigned long)millis(), body);
}

/** Serialise a float without printf's float support assumptions. */
static inline void serialPrintFixed(float value, uint8_t decimals) {
  Serial.print(value, decimals);
}

#endif  // ESP_COMMON_SERIAL_UTILS_H
