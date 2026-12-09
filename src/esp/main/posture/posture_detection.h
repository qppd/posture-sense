#ifndef POSTURE_DETECTION_H
#define POSTURE_DETECTION_H

#include <Arduino.h>
#include "../../common/config.h"
#include "../sensors/mpu6050_handler.h"

/**
 * ============================================================================
 *  Posture detection - calibration based, with persistence and hysteresis
 * ----------------------------------------------------------------------------
 *  WHY THERE IS NO MAGIC ANGLE:
 *    A single MPU6050 measures its own orientation, not the spine's curvature.
 *    No fixed pitch value means "slouching" for every wearer, because the
 *    sensor's mounting tilt differs per body and per fitting. This module
 *    therefore compares the live orientation with a per-user *neutral baseline*
 *    captured while the wearer sits/stands upright:
 *
 *        deviationPitch = pitch - baselinePitch
 *        deviationRoll  = roll  - baselineRoll
 *        deviation      = sqrt(deviationPitch^2 + deviationRoll^2)
 *
 *  DECISION PIPELINE (each stage exists for a reason):
 *    1. Enter threshold  -> a slouch candidate appears.
 *    2. Dominant axis    -> a candidate must also commit on one axis; a small
 *                           error on both axes must not sum into an alert.
 *    3. Persistence      -> the deviation must hold for POSTURE_PERSISTENCE_MS,
 *                           which rejects stretching/reaching movements.
 *    4. Hysteresis        -> the slouch is only cleared below the *exit*
 *                           threshold, so the state does not chatter.
 *    5. Cooldown          -> after an alert the motor stays quiet for
 *                           POSTURE_COOLDOWN_MS to avoid nagging.
 *
 *  LIMITATIONS (must be repeated in the user manual):
 *    * Forward head posture with an unchanged upper-back angle is invisible to
 *      a single sensor on the upper back.
 *    * A loose strap or a sensor that rotates on the body silently shifts the
 *      baseline; the baseline must be recaptured after refitting.
 *    * Absolute spinal curvature cannot be measured - only the inclination of
 *      the sensor relative to gravity.
 *    * Recommended mounting: T3-T5 (between the shoulder blades), sensor plane
 *      vertical, +Z up the spine, +X pointing away from the back, firmly
 *      against the body with a non-stretch strap.
 * ============================================================================
 */

enum PostureState : uint8_t {
  POSTURE_STATE_UNKNOWN = 0,   // no baseline yet
  POSTURE_STATE_GOOD,
  POSTURE_STATE_WARNING,       // deviation present, not yet confirmed
  POSTURE_STATE_POOR           // slouch confirmed
};

enum PostureEvent : uint8_t {
  POSTURE_EVENT_NONE = 0,
  POSTURE_EVENT_SLOUCH_CONFIRMED,
  POSTURE_EVENT_RECOVERED
};

struct PostureBaseline {
  float pitch;          // deg
  float roll;           // deg
  bool valid;
  uint32_t capturedAtMs;
};

struct PostureResult {
  PostureState state;
  float pitch;                 // current, deg
  float roll;                  // current, deg
  float deviationPitch;        // deg, signed
  float deviationRoll;         // deg, signed
  float deviationMagnitude;    // deg, unsigned
  uint32_t badDurationMs;      // how long the current deviation has persisted
  bool inCooldown;
  bool alertActive;            // motor should be buzzing for this event
};

/**
 * Human/machine readable classification of one evaluation. The label is a
 * stable identifier for the app; the detail is presentation text. Severity is
 * 0 = good/neutral, 1 = watch, 2 = confirmed slouch, 3 = fault.
 */
struct PostureClassification {
  const char* label;
  const char* detail;
  uint8_t severity;
};

/** Classifies every reading, including uncalibrated, fault and power-off states. */
PostureClassification classifyPosture(const PostureResult& result, bool baselineValid,
                                      bool imuConnected, bool powered);

class PostureDetector {
 public:
  PostureDetector();

  void configure(float enterThresholdDeg = POSTURE_ENTER_THRESHOLD_DEG,
                 float exitThresholdDeg = POSTURE_EXIT_THRESHOLD_DEG,
                 uint16_t persistenceMs = POSTURE_PERSISTENCE_MS,
                 uint16_t cooldownMs = POSTURE_COOLDOWN_MS,
                 float minDominantAxisDeg = POSTURE_MIN_DOMINANT_AXIS_DEG);

  /** Stores the neutral reference captured during user calibration. */
  void setBaseline(float pitchDeg, float rollDeg, uint32_t nowMs);

  /** Clears the baseline (the detector then reports UNKNOWN and never alerts). */
  void clearBaseline();

  PostureBaseline baseline() const { return _baseline; }

  /** Runs one detection step. Call at IMU_SAMPLE_INTERVAL_MS. */
  PostureResult evaluate(const ImuSample& sample, uint32_t nowMs);

  /** Reads and clears the pending event (edge-triggered alerts). */
  PostureEvent consumeEvent();

  PostureState state() const { return _state; }
  const PostureResult& result() const { return _result; }
  uint16_t alertCount() const { return _alertCount; }
  uint32_t lastAlertMs() const { return _lastAlertMs; }

  /** Restarts persistence/cooldown timers without touching the baseline. */
  void reset(uint32_t nowMs);

  /**
   * Extension point for future machine-learning classification.
   * The callback receives the live sample and the baseline and returns the
   * state it believes in. Return POSTURE_STATE_UNKNOWN to fall back to the
   * angular thresholds. A returned GOOD vetoes the haptic alert; a returned
   * POOR feeds the same persistence/cooldown pipeline as a threshold breach,
   * so a classifier can never turn the motor on permanently.
   */
  typedef PostureState (*ClassifierFn)(const ImuSample& sample,
                                       const PostureBaseline& baseline,
                                       void* context);
  void setClassifier(ClassifierFn fn, void* context) {
    _classifier = fn;
    _classifierContext = context;
  }

  static const char* stateName(PostureState state);
  static const char* eventName(PostureEvent event);

  /** Shortest signed angular distance between two angles, in -180..+180. */
  static float angularDifference(float a, float b);

 private:
  void raiseAlert(uint32_t nowMs);

  float _enterThreshold;
  float _exitThreshold;
  float _minDominantAxis;
  uint16_t _persistenceMs;
  uint16_t _cooldownMs;

  PostureBaseline _baseline;
  PostureState _state;
  PostureResult _result;
  PostureEvent _pendingEvent;

  bool _badTimerActive;
  uint32_t _badSinceMs;
  bool _alerted;
  bool _hasAlerted;
  uint32_t _lastAlertMs;
  uint16_t _alertCount;

  ClassifierFn _classifier;
  void* _classifierContext;
};

#endif  // POSTURE_DETECTION_H
