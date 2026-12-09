#ifndef POWER_BUTTON_H
#define POWER_BUTTON_H

#include <Arduino.h>
#include "../../common/config.h"
#include "../../common/pin_config.h"

/**
 * ============================================================================
 *  Power button - debounced short/long press detector (non-blocking)
 * ----------------------------------------------------------------------------
 *  WHAT THIS CANNOT DO:
 *    A GPIO button cannot physically disconnect the battery. The ESP32 keeps
 *    drawing current (tens of mA awake, ~10 uA in deep sleep) and the LM2577
 *    keeps running. "Power off" in this firmware is a *logical* state change
 *    (haptics/sensing stop, status LED off); the cell is still connected.
 *
 *  HOW TO GET REAL POWER SWITCHING (documented, not implemented here because
 *  it is a hardware change):
 *    Option 1 - high-side P-MOSFET load switch (IRF4905/ AO3401) in the battery
 *      positive lead, gate pulled up by 100k, driven low by an NPN/ N-MOSFET
 *      that is controlled by a "POWER_HOLD" GPIO. The button also pulls the
 *      gate low through a diode/resistor, so pressing it powers the rail.
 *      Firmware then asserts POWER_HOLD immediately at boot and releases it on
 *      long press -> the device really turns off. This is the standard
 *      "soft-latch" circuit.
 *    Option 2 - use the load/EN pin of a dedicated load switch IC.
 *    Option 3 - keep the button on the ESP32 EN pin for reset, and use deep
 *      sleep for "off" (~10-20 uA with the boost converter disabled via its
 *      EN pin). This is what most wearables do.
 *  In all cases the button must not interrupt the TP4056 charging path.
 *
 *  GESTURES:
 *    short press            -> SHORT_PRESS
 *    hold >= 2 s            -> LONG_PRESS (fired once, while still held)
 *    long press, release,
 *    press again within
 *    BUTTON_DOUBLE_LONG_PRESS_GAP_MS -> DOUBLE_LONG_PRESS (calibration)
 *  The double gesture is recognised on the second press-down, so the caller can
 *  safely defer the single-long-press action by the same gap and cancel it when
 *  DOUBLE_LONG_PRESS arrives.
 * ============================================================================
 */

enum PowerButtonEvent : uint8_t {
  POWER_BUTTON_EVENT_NONE = 0,
  POWER_BUTTON_EVENT_SHORT_PRESS,
  POWER_BUTTON_EVENT_LONG_PRESS,
  POWER_BUTTON_EVENT_DOUBLE_LONG_PRESS,
  POWER_BUTTON_EVENT_RELEASED
};

class PowerButton {
 public:
  PowerButton();

  void begin();

  /**
   * Debounces the pin and returns at most one event per call.
   * Call from loop(); the function itself is non-blocking.
   */
  PowerButtonEvent update(uint32_t nowMs);

  bool isPressed() const { return _pressed; }
  uint32_t heldMillis(uint32_t nowMs) const;
  bool longPressFired() const { return _longPressConsumed; }
  uint16_t pressCount() const { return _pressCount; }
  uint32_t lastEventMs() const { return _lastEventMs; }

  static const char* eventName(PowerButtonEvent event);

 private:
  bool readRawPressed() const;

  bool _stablePressed;
  bool _lastRawPressed;
  bool _pressed;
  bool _longPressConsumed;
  bool _awaitingSecondPress;
  bool _doublePressActive;
  uint16_t _pressCount;
  uint32_t _lastRawChangeMs;
  uint32_t _pressStartedMs;
  uint32_t _longPressReleasedMs;
  uint32_t _lastEventMs;
};

#endif  // POWER_BUTTON_H
