#pragma once
// vibration_handler.cpp - included by the sketch translation unit.
// See README: modules live in sub-folders, so they are compiled as part of the
// .ino instead of being separate translation units.

#include "vibration_handler.h"

// ------------------------------------------------------- PWM API shims ------
// Arduino-ESP32 3.x replaced the channel-based LEDC API (ledcSetup +
// ledcAttachPin) with the pin-based ledcAttach(). Both are supported here so
// the same source compiles on core 2.0.x and 3.x without deprecation warnings.
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
#define VIBRATION_USE_PIN_LEDC 1
#else
#define VIBRATION_USE_PIN_LEDC 0
#endif

namespace {
// Pattern tables: {onMs, offMs} pairs. The last offMs is 0 (pattern ends).
const uint16_t kSingle[]     = {400, 0};
const uint16_t kDouble[]     = {250, 150, 250, 0};
const uint16_t kTriple[]     = {180, 120, 180, 120, 180, 0};
const uint16_t kLong[]       = {1200, 0};
const uint16_t kPulseTrain[] = {120, 120, 120, 120, 120, 120, 120, 120, 120, 0};

const uint16_t kMaxDuty = (1u << VIBRATION_PWM_RESOLUTION_BITS) - 1u;
}  // namespace

VibrationHandler::VibrationHandler()
    : _ready(false),
      _active(false),
      _phaseOn(false),
      _intensityPercent(VIBRATION_DEFAULT_INTENSITY_PCT),
      _stepIndex(0),
      _stepCount(0),
      _steps(nullptr),
      _dynamicSteps{0, 0},
      _phaseStartedMs(0),
      _activeSinceMs(0),
      _pattern(VIBRATION_PATTERN_SINGLE) {}

bool VibrationHandler::begin() {
#if PIN_VIBRATION_MOTOR == PIN_NONE
  _ready = false;
  return false;
#else
  // Ensure the motor is off before the pin becomes an output, otherwise a
  // floating gate can twitch the motor during boot.
  digitalWrite(PIN_VIBRATION_MOTOR, LOW);
  pinMode(PIN_VIBRATION_MOTOR, OUTPUT);

#if VIBRATION_USE_PIN_LEDC
  const bool ok = ledcAttach(PIN_VIBRATION_MOTOR, VIBRATION_PWM_FREQUENCY_HZ,
                             VIBRATION_PWM_RESOLUTION_BITS);
#else
  ledcSetup(VIBRATION_LEDC_CHANNEL, VIBRATION_PWM_FREQUENCY_HZ,
            VIBRATION_PWM_RESOLUTION_BITS);
  ledcAttachPin(PIN_VIBRATION_MOTOR, VIBRATION_LEDC_CHANNEL);
  const bool ok = true;
#endif

  writeDuty(0);
  _ready = ok;
  return _ready;
#endif
}

uint16_t VibrationHandler::dutyFromPercent(uint8_t percent) const {
  const uint8_t clamped = constrain(percent, (uint8_t)0, (uint8_t)100);
  return (uint16_t)(((uint32_t)clamped * kMaxDuty) / 100u);
}

void VibrationHandler::writeDuty(uint16_t duty) {
#if PIN_VIBRATION_MOTOR == PIN_NONE
  (void)duty;
#elif VIBRATION_USE_PIN_LEDC
  ledcWrite(PIN_VIBRATION_MOTOR, duty);
#else
  ledcWrite(VIBRATION_LEDC_CHANNEL, duty);
#endif
}

void VibrationHandler::setOutputPercent(uint8_t percent) {
  writeDuty(dutyFromPercent(percent));
}

void VibrationHandler::setIntensity(uint8_t percent) {
  _intensityPercent = constrain(percent, (uint8_t)1, (uint8_t)100);
}

void VibrationHandler::start(uint16_t durationMs, uint8_t intensityPercent) {
  setIntensity(intensityPercent);

  // One generated step: on for durationMs, then stop.
  _dynamicSteps[0] = durationMs;
  _dynamicSteps[1] = 0;
  _steps = _dynamicSteps;
  _stepCount = 1;
  _stepIndex = 0;
  _phaseOn = true;
  _phaseStartedMs = millis();
  _activeSinceMs = _phaseStartedMs;
  _active = true;
  _pattern = VIBRATION_PATTERN_SINGLE;
  setOutputPercent(_intensityPercent);
}

const uint16_t* VibrationHandler::patternData(VibrationPattern pattern, uint8_t* stepCount) {
  switch (pattern) {
    case VIBRATION_PATTERN_DOUBLE:      *stepCount = 2; return kDouble;
    case VIBRATION_PATTERN_TRIPLE:      *stepCount = 3; return kTriple;
    case VIBRATION_PATTERN_LONG:        *stepCount = 1; return kLong;
    case VIBRATION_PATTERN_PULSE_TRAIN: *stepCount = 5; return kPulseTrain;
    case VIBRATION_PATTERN_SINGLE:
    default:                            *stepCount = 1; return kSingle;
  }
}

void VibrationHandler::play(VibrationPattern pattern, uint8_t intensityPercent) {
  if (pattern >= VIBRATION_PATTERN_COUNT) pattern = VIBRATION_PATTERN_SINGLE;
  setIntensity(intensityPercent);

  uint8_t steps = 1;
  _steps = patternData(pattern, &steps);
  _stepCount = steps;
  _stepIndex = 0;
  _pattern = pattern;

  _phaseOn = true;
  _phaseStartedMs = millis();
  _activeSinceMs = _phaseStartedMs;
  _active = true;
  setOutputPercent(_intensityPercent);
}

void VibrationHandler::playPulses(uint8_t pulses, uint8_t intensityPercent) {
  // Fixed-slot buffer: max 8 pulses (on/off pairs), keeps the API allocation
  // free so it is safe to call from an ISR-adjacent context in the future.
  static uint16_t pulseBuffer[16];
  const uint8_t count = constrain(pulses, (uint8_t)1, (uint8_t)8);

  for (uint8_t i = 0; i < count; i++) {
    pulseBuffer[i * 2] = 250;
    pulseBuffer[i * 2 + 1] = (i + 1 == count) ? 0 : 150;
  }

  setIntensity(intensityPercent);
  _steps = pulseBuffer;
  _stepCount = count;
  _stepIndex = 0;
  _pattern = VIBRATION_PATTERN_PULSE_TRAIN;
  _phaseOn = true;
  _phaseStartedMs = millis();
  _activeSinceMs = _phaseStartedMs;
  _active = true;
  setOutputPercent(_intensityPercent);
}

void VibrationHandler::stop() {
  _active = false;
  _phaseOn = false;
  _steps = nullptr;
  _stepCount = 0;
  _stepIndex = 0;
  writeDuty(0);
}

void VibrationHandler::update(uint32_t nowMs) {
  if (!_active) return;

  // Safety cap: a stuck pattern must never hold the motor on indefinitely.
  if (nowMs - _activeSinceMs > VIBRATION_MAX_CONTINUOUS_MS) {
    stop();
    return;
  }

  const uint32_t onMs = (_steps != nullptr) ? _steps[_stepIndex * 2] : 0;
  const uint32_t offMs = (_steps != nullptr) ? _steps[_stepIndex * 2 + 1] : 0;

  if (_phaseOn && (nowMs - _phaseStartedMs >= onMs)) {
    writeDuty(0);
    _phaseOn = false;
    _phaseStartedMs = nowMs;
    if (offMs == 0) {
      _stepIndex++;
      if (_stepIndex >= _stepCount) {
        stop();
        return;
      }
      _phaseOn = true;
      _phaseStartedMs = nowMs;
      setOutputPercent(_intensityPercent);
    }
    return;
  }

  if (!_phaseOn && (nowMs - _phaseStartedMs >= offMs)) {
    _stepIndex++;
    if (_stepIndex >= _stepCount) {
      stop();
      return;
    }
    _phaseOn = true;
    _phaseStartedMs = nowMs;
    setOutputPercent(_intensityPercent);
  }
}

const char* VibrationHandler::patternName(VibrationPattern pattern) {
  switch (pattern) {
    case VIBRATION_PATTERN_SINGLE:      return "single";
    case VIBRATION_PATTERN_DOUBLE:      return "double";
    case VIBRATION_PATTERN_TRIPLE:      return "triple";
    case VIBRATION_PATTERN_LONG:        return "long";
    case VIBRATION_PATTERN_PULSE_TRAIN: return "pulse-train";
    default:                            return "unknown";
  }
}
