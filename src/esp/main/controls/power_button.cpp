#pragma once
// power_button.cpp - included by the sketch translation unit.

#include "power_button.h"

PowerButton::PowerButton()
    : _stablePressed(false),
      _lastRawPressed(false),
      _pressed(false),
      _longPressConsumed(false),
      _awaitingSecondPress(false),
      _doublePressActive(false),
      _pressCount(0),
      _lastRawChangeMs(0),
      _pressStartedMs(0),
      _longPressReleasedMs(0),
      _lastEventMs(0) {}

void PowerButton::begin() {
#if POWER_BUTTON_ACTIVE_LOW
  // Internal pull-up: idle = HIGH, pressed = LOW. A 100 nF cap from the pin to
  // GND (optional) plus this software debounce is enough for a tactile switch.
  pinMode(PIN_POWER_BUTTON, INPUT_PULLUP);
#else
  pinMode(PIN_POWER_BUTTON, INPUT_PULLDOWN);
#endif
  _lastRawPressed = readRawPressed();
  _stablePressed = _lastRawPressed;
  _pressed = _lastRawPressed;
  _lastRawChangeMs = millis();
}

bool PowerButton::readRawPressed() const {
#if POWER_BUTTON_ACTIVE_LOW
  return digitalRead(PIN_POWER_BUTTON) == LOW;
#else
  return digitalRead(PIN_POWER_BUTTON) == HIGH;
#endif
}

uint32_t PowerButton::heldMillis(uint32_t nowMs) const {
  if (!_pressed) return 0;
  return nowMs - _pressStartedMs;
}

PowerButtonEvent PowerButton::update(uint32_t nowMs) {
  const bool raw = readRawPressed();

  // Any change restarts the debounce window.
  if (raw != _lastRawPressed) {
    _lastRawPressed = raw;
    _lastRawChangeMs = nowMs;
  }

  // The window for the second press of a double long press has expired.
  if (_awaitingSecondPress &&
      (nowMs - _longPressReleasedMs) > BUTTON_DOUBLE_LONG_PRESS_GAP_MS) {
    _awaitingSecondPress = false;
  }

  // A transition is only accepted once the level has been stable long enough.
  if (raw != _stablePressed && (nowMs - _lastRawChangeMs) >= BUTTON_DEBOUNCE_MS) {
    _stablePressed = raw;
    _lastRawChangeMs = nowMs;

    if (raw) {
      const bool doublePress = _awaitingSecondPress;
      _awaitingSecondPress = false;
      _pressed = true;
      _pressStartedMs = nowMs;
      // A double press must not also report a long press for this hold.
      _longPressConsumed = doublePress;
      _doublePressActive = doublePress;
      _pressCount++;
      if (doublePress) {
        _lastEventMs = nowMs;
        return POWER_BUTTON_EVENT_DOUBLE_LONG_PRESS;
      }
    } else {
      const uint32_t held = nowMs - _pressStartedMs;
      _pressed = false;
      _lastEventMs = nowMs;

      if (_doublePressActive) {
        // End of the second press: do not re-arm for a third one.
        _doublePressActive = false;
        return POWER_BUTTON_EVENT_RELEASED;
      }

      // A long press is reported while held; its release is not a short press.
      if (_longPressConsumed) {
        _awaitingSecondPress = true;
        _longPressReleasedMs = nowMs;
        return POWER_BUTTON_EVENT_RELEASED;
      }
      if (held >= BUTTON_SHORT_PRESS_MIN_MS) return POWER_BUTTON_EVENT_SHORT_PRESS;
      return POWER_BUTTON_EVENT_RELEASED;
    }
  }

  // Long press fires while the button is still held, exactly once per press.
  if (_pressed && !_longPressConsumed &&
      (nowMs - _pressStartedMs) >= BUTTON_LONG_PRESS_MS) {
    _longPressConsumed = true;
    _lastEventMs = nowMs;
    return POWER_BUTTON_EVENT_LONG_PRESS;
  }

  return POWER_BUTTON_EVENT_NONE;
}

const char* PowerButton::eventName(PowerButtonEvent event) {
  switch (event) {
    case POWER_BUTTON_EVENT_SHORT_PRESS:        return "SHORT_PRESS";
    case POWER_BUTTON_EVENT_LONG_PRESS:         return "LONG_PRESS";
    case POWER_BUTTON_EVENT_DOUBLE_LONG_PRESS:  return "DOUBLE_LONG_PRESS";
    case POWER_BUTTON_EVENT_RELEASED:           return "RELEASED";
    default:                                    return "NONE";
  }
}
