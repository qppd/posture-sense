# Changelog

All notable changes to this project are documented here.

## [Unreleased]

### Added

- Double long press on the power button starts the neutral-posture calibration,
  so a worn device can be calibrated without serial or the app. The single
  long-press power toggle is deferred by `BUTTON_DOUBLE_LONG_PRESS_GAP_MS`
  (900 ms) after release so the second press can cancel it.

### Changed

- The dashboard replaces the live view with a "Calibration required" card while
  the device reports no baseline, and the app switches to the Calibrate tab
  once per uncalibrated episode.
- Calibration timing text now matches the firmware constants: 3 s settle plus
  120 samples at 10 ms, about 4.5 s in total.

## [1.0.0] — 2026-12-09

Initial maintained baseline after a repository-wide audit and cleanup.

### Fixed

- `integrated_hardware_test` now compiles: `POSTURE_MIN_DOMINANT_AXIS_DEG`
  moved to `common/config.h`, where both the application and the bench test see
  it.
- Battery `FAULT` readings now reach the main loop's status handler instead of
  being dropped before the edge check.
- The calibration `SENSOR_INVALID` outcome is reachable; attempts are counted
  separately from valid samples.
- Stored calibration records now apply their gyro bias before the boot-time
  refresh. Plausibility limits reject corrupt values.
- `PostureDetector` now uses the shared `POSTURE_MIN_DOMINANT_AXIS_DEG` value
  instead of a duplicate literal for its dominant-axis check.
- `VibrationHandler::playPulses()` reports `PULSE_TRAIN` instead of `DOUBLE`.
- Test 01's manual blink command no longer writes to an unconfigured pin.
- Test 02's saturation test no longer calls `abs()` on `INT16_MIN`.
- The main sketch's `l` command comment now matches the implementation.

### Added

- Flutter companion app (`app/`) with live dashboard, per-reading
  classification, calibration wizard, classification history and connection
  settings.
- ESP32 Wi-Fi station + HTTP JSON API (`/api/health`, `/api/reading`,
  `/api/calibrate`, `/api/calibration/erase`, `/api/haptics/test`) and a UDP
  discovery beacon on port 4210.
- `classifyPosture()` produces stable labels (`upright`, `leaning_forward`,
  `slouching_left`, `sensor_fault`, `uncalibrated`, `powered_off`, …) with a
  severity for every reading.
- `network_config.h` plus an ignored `network_secrets.example.h` template.
- Serial command `w` prints the Wi-Fi/API status.

### Changed

- Product name unified to **Posture Sense** in the serial banner and
  documentation.
- Display options standardized: A = dedicated meter, B = TM1637, C = MAX7219,
  D = bare 7-segment.
- `build_all.sh` checks that `arduino-cli` is available before running.
- The root README, architecture, installation, development, testing, inventory
  and audit documents were added or rewritten.

### Removed

- Unused `APP_SHUTDOWN_ADVISORY_V` and `POWER_ADC_OVERSAMPLE_SHIFT` macros.
- Unused `serialPrintFixed()` helper.
- Redundant critical-battery branch.
- Write-only `CalibrationStore::_nameSpace` member.
- Duplicate button initialisation in test 07.
- Tracked `.build/` output and the stale root `build_all.log`.
- Prompt/template residue and outdated statements in the firmware README and
  test documentation.

### Validation

- All eleven compile targets pass with `arduino-cli` 1.6.0 and `esp32:esp32`
  3.0.5. See `TESTING.md`.
- No hardware-in-the-loop test was performed. GPIO assignments, sensor
  configuration, motor timing and NVS layout are unchanged except for the
  calibration bias restoration described above.
