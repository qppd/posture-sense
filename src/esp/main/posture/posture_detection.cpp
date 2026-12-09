#pragma once
// posture_detection.cpp - included by the sketch translation unit.

#include "posture_detection.h"

PostureDetector::PostureDetector()
    : _enterThreshold(POSTURE_ENTER_THRESHOLD_DEG),
      _exitThreshold(POSTURE_EXIT_THRESHOLD_DEG),
      _minDominantAxis(POSTURE_MIN_DOMINANT_AXIS_DEG),
      _persistenceMs(POSTURE_PERSISTENCE_MS),
      _cooldownMs(POSTURE_COOLDOWN_MS),
      _baseline{0.0f, 0.0f, false, 0},
      _state(POSTURE_STATE_UNKNOWN),
      _result{},
      _pendingEvent(POSTURE_EVENT_NONE),
      _badTimerActive(false),
      _badSinceMs(0),
      _alerted(false),
      _hasAlerted(false),
      _lastAlertMs(0),
      _alertCount(0),
      _classifier(nullptr),
      _classifierContext(nullptr) {
  _result.state = POSTURE_STATE_UNKNOWN;
}

void PostureDetector::configure(float enterThresholdDeg, float exitThresholdDeg,
                                uint16_t persistenceMs, uint16_t cooldownMs,
                                float minDominantAxisDeg) {
  _enterThreshold = fabsf(enterThresholdDeg);
  // The exit threshold must always be below the enter threshold, otherwise the
  // hysteresis window is inverted and the state would latch.
  _exitThreshold = fabsf(exitThresholdDeg);
  if (_exitThreshold >= _enterThreshold) {
    _exitThreshold = _enterThreshold * 0.66f;
  }
  _persistenceMs = persistenceMs;
  _cooldownMs = cooldownMs;
  _minDominantAxis = fabsf(minDominantAxisDeg);
}

void PostureDetector::setBaseline(float pitchDeg, float rollDeg, uint32_t nowMs) {
  _baseline.pitch = pitchDeg;
  _baseline.roll = rollDeg;
  _baseline.valid = true;
  _baseline.capturedAtMs = nowMs;
  _state = POSTURE_STATE_GOOD;
  _badTimerActive = false;
  _alerted = false;
  _pendingEvent = POSTURE_EVENT_NONE;
  _result = PostureResult{};
  _result.state = POSTURE_STATE_GOOD;
}

void PostureDetector::clearBaseline() {
  _baseline = PostureBaseline{0.0f, 0.0f, false, 0};
  _state = POSTURE_STATE_UNKNOWN;
  _alerted = false;
  _hasAlerted = false;
  _badTimerActive = false;
  _alertCount = 0;
  _lastAlertMs = 0;
  _pendingEvent = POSTURE_EVENT_NONE;
  _result = PostureResult{};
  _result.state = POSTURE_STATE_UNKNOWN;
}

void PostureDetector::reset(uint32_t nowMs) {
  _badTimerActive = false;
  _alerted = false;
  _pendingEvent = POSTURE_EVENT_NONE;
  _state = _baseline.valid ? POSTURE_STATE_GOOD : POSTURE_STATE_UNKNOWN;
  _result.state = _state;
  _result.badDurationMs = 0;
  (void)nowMs;
}

float PostureDetector::angularDifference(float a, float b) {
  float diff = fmodf(a - b + 540.0f, 360.0f) - 180.0f;
  if (diff < -180.0f) diff += 360.0f;
  return diff;
}

void PostureDetector::raiseAlert(uint32_t nowMs) {
  _state = POSTURE_STATE_POOR;
  _alerted = true;
  _hasAlerted = true;
  _lastAlertMs = nowMs;
  _alertCount++;
  _pendingEvent = POSTURE_EVENT_SLOUCH_CONFIRMED;
}

PostureResult PostureDetector::evaluate(const ImuSample& sample, uint32_t nowMs) {
  _result.pitch = sample.pitch;
  _result.roll = sample.roll;

  if (!_baseline.valid || !sample.valid) {
    // Without a baseline (or with a broken sensor) there is nothing to judge.
    // Report UNKNOWN but keep the deviation fields at zero so callers cannot
    // accidentally act on stale numbers.
    _result.state = _baseline.valid ? _state : POSTURE_STATE_UNKNOWN;
    _result.deviationPitch = 0.0f;
    _result.deviationRoll = 0.0f;
    _result.deviationMagnitude = 0.0f;
    _result.badDurationMs = 0;
    _result.inCooldown = false;
    _result.alertActive = false;
    if (!_baseline.valid) _state = POSTURE_STATE_UNKNOWN;
    _result.state = _state;
    return _result;
  }

  const float dp = angularDifference(sample.pitch, _baseline.pitch);
  const float dr = angularDifference(sample.roll, _baseline.roll);
  const float magnitude = sqrtf(dp * dp + dr * dr);
  const float dominant = max(fabsf(dp), fabsf(dr));

  _result.deviationPitch = dp;
  _result.deviationRoll = dr;
  _result.deviationMagnitude = magnitude;

  // Optional classifier gate (future ML integration). It can veto or confirm,
  // but never bypasses the persistence / cooldown pipeline below.
  bool classifierVeto = false;
  bool classifierConfirm = false;
  if (_classifier != nullptr) {
    const PostureState predicted = _classifier(sample, _baseline, _classifierContext);
    if (predicted == POSTURE_STATE_GOOD) classifierVeto = true;
    if (predicted == POSTURE_STATE_POOR) classifierConfirm = true;
  }

  const bool aboveEnter = (magnitude >= _enterThreshold) &&
                          (dominant >= _minDominantAxis) &&
                          !classifierVeto;

  if (aboveEnter || classifierConfirm) {
    if (!_badTimerActive) {
      _badTimerActive = true;
      _badSinceMs = nowMs;
    }
    _result.badDurationMs = nowMs - _badSinceMs;

    if (_state != POSTURE_STATE_POOR) _state = POSTURE_STATE_WARNING;

    const bool persisted = _result.badDurationMs >= _persistenceMs;
    const bool cooldownOver = !_hasAlerted || (nowMs - _lastAlertMs >= _cooldownMs);

    if (persisted && !_alerted) {
      if (cooldownOver) {
        raiseAlert(nowMs);          // -> POOR + SLOUCH_CONFIRMED event
      } else {
        // Still poor, but the wearer was just reminded: report the state
        // without firing another haptic pulse.
        _state = POSTURE_STATE_POOR;
        _alerted = true;
      }
    }
  } else if (magnitude < _exitThreshold) {
    // Below the exit threshold: the wearer has recovered.
    if (_state == POSTURE_STATE_POOR && _alerted) {
      _pendingEvent = POSTURE_EVENT_RECOVERED;
    }
    _badTimerActive = false;
    _alerted = false;
    _state = POSTURE_STATE_GOOD;
  }
  // Between exit and enter thresholds: hold the previous state (hysteresis).

  _result.state = _state;
  _result.inCooldown = _hasAlerted && (nowMs - _lastAlertMs < _cooldownMs);
  _result.alertActive = (_state == POSTURE_STATE_POOR) && _alerted &&
                        (nowMs - _lastAlertMs <= 1000);  // motor window
  return _result;
}

PostureEvent PostureDetector::consumeEvent() {
  const PostureEvent event = _pendingEvent;
  _pendingEvent = POSTURE_EVENT_NONE;
  return event;
}

const char* PostureDetector::stateName(PostureState state) {
  switch (state) {
    case POSTURE_STATE_GOOD:    return "GOOD";
    case POSTURE_STATE_WARNING: return "WARNING";
    case POSTURE_STATE_POOR:    return "POOR";
    default:                    return "UNKNOWN";
  }
}

const char* PostureDetector::eventName(PostureEvent event) {
  switch (event) {
    case POSTURE_EVENT_SLOUCH_CONFIRMED: return "SLOUCH_CONFIRMED";
    case POSTURE_EVENT_RECOVERED:        return "RECOVERED";
    default:                             return "NONE";
  }
}

namespace {

enum LeanDirection { LEAN_FORWARD, LEAN_BACKWARD, LEAN_LEFT, LEAN_RIGHT };

LeanDirection leanDirection(float deviationPitch, float deviationRoll) {
  if (fabsf(deviationPitch) >= fabsf(deviationRoll)) {
    return deviationPitch >= 0.0f ? LEAN_FORWARD : LEAN_BACKWARD;
  }
  return deviationRoll >= 0.0f ? LEAN_LEFT : LEAN_RIGHT;
}

const char* warningLabel(LeanDirection direction) {
  switch (direction) {
    case LEAN_FORWARD:  return "leaning_forward";
    case LEAN_BACKWARD: return "leaning_backward";
    case LEAN_LEFT:     return "leaning_left";
    case LEAN_RIGHT:    return "leaning_right";
    default:            return "leaning";
  }
}

const char* slouchLabel(LeanDirection direction) {
  switch (direction) {
    case LEAN_FORWARD:  return "slouching_forward";
    case LEAN_BACKWARD: return "slouching_backward";
    case LEAN_LEFT:     return "slouching_left";
    case LEAN_RIGHT:    return "slouching_right";
    default:            return "slouching";
  }
}

}  // namespace

PostureClassification classifyPosture(const PostureResult& result, bool baselineValid,
                                      bool imuConnected, bool powered) {
  if (!powered) {
    return {"powered_off", "Device is in logical power-off.", 0};
  }
  if (!imuConnected) {
    return {"sensor_fault", "The IMU is not responding; readings are invalid.", 3};
  }
  if (!baselineValid || result.state == POSTURE_STATE_UNKNOWN) {
    return {"uncalibrated", "Capture a neutral posture before relying on the result.", 0};
  }

  const LeanDirection direction = leanDirection(result.deviationPitch, result.deviationRoll);
  switch (result.state) {
    case POSTURE_STATE_GOOD:
      return {"upright", "Within the calibrated neutral zone.", 0};
    case POSTURE_STATE_WARNING:
      return {warningLabel(direction),
              "Deviation is present but has not persisted long enough to alert.", 1};
    case POSTURE_STATE_POOR:
      return {slouchLabel(direction),
              result.alertActive ? "Slouch confirmed; the haptic reminder is active."
                                 : "Slouch confirmed; the alert is in cooldown.",
              2};
    default:
      return {"uncalibrated", "Capture a neutral posture before relying on the result.", 0};
  }
}
