#ifndef VIBRATION_HANDLER_H
#define VIBRATION_HANDLER_H

#include <Arduino.h>
#include "../../common/config.h"
#include "../../common/pin_config.h"

/**
 * ============================================================================
 *  Vibration motor handler - non-blocking haptic patterns
 * ----------------------------------------------------------------------------
 *  ELECTRICAL SAFETY (this is not optional):
 *    GPIO25 -> 100 ohm -> MOSFET gate, 10 kOhm gate-to-GND, MOSFET source to
 *    GND, drain to the motor's negative lead, motor positive lead to +3V3, and
 *    a flyback diode (1N4148 / SS14) across the motor with the cathode on +3V3.
 *    A GPIO must never source motor current directly: the ESP32 pin is rated
 *    for ~12 mA continuous / 40 mA absolute peak, while a coin vibration motor
 *    draws 60-100 mA. Note that with a low-side switch the motor sees 3.3 V,
 *    not the 3.7 V of the cell; a 5 V motor should instead be switched on the
 *    5 V rail with a suitable MOSFET (logic-level, Vgs(th) < 2.5 V).
 *
 *  The driver never blocks: play()/start() only latch state and update() is
 *  called from loop().
 * ============================================================================
 */

enum VibrationPattern : uint8_t {
  VIBRATION_PATTERN_SINGLE = 0,   // one pulse
  VIBRATION_PATTERN_DOUBLE,       // two short pulses
  VIBRATION_PATTERN_TRIPLE,       // three short pulses
  VIBRATION_PATTERN_LONG,         // one long reminder
  VIBRATION_PATTERN_PULSE_TRAIN,  // five quick pulses
  VIBRATION_PATTERN_COUNT
};

class VibrationHandler {
 public:
  VibrationHandler();

  /** Configures the PWM channel. Returns false if the pin is not fitted. */
  bool begin();

  /** Starts a single timed pulse (non-blocking). */
  void start(uint16_t durationMs, uint8_t intensityPercent = VIBRATION_DEFAULT_INTENSITY_PCT);

  /** Plays a pattern (non-blocking). */
  void play(VibrationPattern pattern,
            uint8_t intensityPercent = VIBRATION_DEFAULT_INTENSITY_PCT);

  /** Plays `pulses` repetitions of a 250 ms on / 150 ms off pattern. */
  void playPulses(uint8_t pulses, uint8_t intensityPercent = VIBRATION_DEFAULT_INTENSITY_PCT);

  /** Stops immediately and releases the motor. */
  void stop();

  /** Must be called every loop pass; advances the pattern player. */
  void update(uint32_t nowMs);

  /** Sets the intensity used by the next start/play, 0..100 %. */
  void setIntensity(uint8_t percent);

  bool isActive() const { return _active; }
  uint8_t intensity() const { return _intensityPercent; }
  VibrationPattern currentPattern() const { return _pattern; }
  static const char* patternName(VibrationPattern pattern);

 private:
  void writeDuty(uint16_t duty);
  void setOutputPercent(uint8_t percent);
  uint16_t dutyFromPercent(uint8_t percent) const;
  static const uint16_t* patternData(VibrationPattern pattern, uint8_t* stepCount);

  bool _ready;
  bool _active;
  bool _phaseOn;
  uint8_t _intensityPercent;
  uint8_t _stepIndex;
  uint8_t _stepCount;
  const uint16_t* _steps;      // interleaved onMs/offMs pairs
  uint16_t _dynamicSteps[2];   // backing store for start()
  uint32_t _phaseStartedMs;
  uint32_t _activeSinceMs;
  VibrationPattern _pattern;
};

#endif  // VIBRATION_HANDLER_H
