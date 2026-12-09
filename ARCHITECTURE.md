# Architecture

## Overview

Posture Sense is a single-threaded Arduino-for-ESP32 firmware. `loop()` polls
every subsystem with `millis()` scheduling; the only blocking operations are
user-initiated calibration routines and a short serial settle delay at boot.
There are no tasks, ISRs or dynamic allocations in the application path.

The production sketch is intentionally thin. Behaviour lives in modules under
`src/esp/main/`, and the same modules are compiled into the integrated hardware
test. The numbered tests 01–06 are independent sketches that validate one
subsystem each; they do not link against the production modules, which keeps a
component test usable when another module is broken.

```
src/esp/
├── common/                 header-only shared configuration
│   ├── config.h            identity, loop rates, posture/haptic/button defaults
│   ├── pin_config.h        GPIO map and compile-time conflict checks
│   ├── power_config.h      divider math, ADC helpers, discharge curve
│   └── serial_utils.h      banner, chip info, log helpers
├── main/
│   ├── posture_corrector.ino   setup(), loop(), state machine, serial commands
│   ├── config.h                display selection and application policy
│   ├── sensors/mpu6050_handler.{h,cpp}
│   ├── actuators/vibration_handler.{h,cpp}
│   ├── power/battery_monitor.{h,cpp}
│   ├── controls/power_button.{h,cpp}
│   ├── posture/posture_detection.{h,cpp}
│   ├── utils/calibration.{h,cpp}
│   └── network/telemetry_server.{h,cpp}
├── tests/                  01–07 independent bench sketches
└── tools/build_all.sh      compile helper
```

## Why the module `.cpp` files are included from the sketch

Arduino compiles the sketch root and a `src/` subfolder, not arbitrary
subfolders. Files in `sensors/`, `power/` and so on would be ignored and the
link would fail. `posture_corrector.ino` therefore includes the module `.cpp`
files directly:

```cpp
#include "sensors/mpu6050_handler.cpp"
```

Each module `.cpp` starts with `#pragma once`, so accidental double inclusion is
harmless. This keeps the documented directory layout working in both the
Arduino IDE and `arduino-cli` without a custom build system. If the project is
migrated to PlatformIO or CMake, remove these includes and compile the `.cpp`
files as normal translation units.

## Module responsibilities

### `Mpu6050Handler` (`main/sensors`)

Register-level MPU6050 driver over `Wire`. It:

- configures the sensor for ±2 g, ±250 °/s, a 44 Hz DLPF and a 100 Hz internal
  sample rate;
- reads the 14-byte accel/temperature/gyro frame and converts it to g, °C and
  °/s;
- applies a first-order low-pass filter to pitch and roll (`POSTURE_SAMPLE_ALPHA`);
- rejects all-zero, saturated and implausible frames;
- counts I2C errors and faults out after three consecutive read failures;
- supports re-initialisation, gyro zero-bias calibration, accelerometer level
  trim and a self test.

Mounting convention: +X out of the wearer's back, +Y to the wearer's left, +Z up
the spine. With that convention, upright posture reads approximately `(0, 0, +1 g)`.

Pitch and roll are computed from the accelerometer only:

```
pitch = atan2(ax, sqrt(ay^2 + az^2))   (+ = forward lean)
roll  = atan2(ay, sqrt(ax^2 + az^2))   (+ = lean to wearer's left)
```

The gyroscope is used for motion rejection during calibration and diagnostics;
it is not integrated, so there is no gyro drift.

### `PostureDetector` (`main/posture`)

Compares live pitch/roll with the stored neutral baseline:

```
deviationPitch = angularDifference(pitch, baselinePitch)
deviationRoll  = angularDifference(roll,  baselineRoll)
deviation      = sqrt(deviationPitch^2 + deviationRoll^2)
```

A slouch candidate requires all of:

1. deviation >= enter threshold (default 12°);
2. the larger absolute axis deviation >= `POSTURE_MIN_DOMINANT_AXIS_DEG` (5°);
3. no veto from an optional classifier callback.

The candidate must persist for `POSTURE_PERSISTENCE_MS` (2.5 s) and the cooldown
must have expired. The state is cleared only below the exit threshold (default
8°), which provides hysteresis. Confirmed alerts are exposed as an edge event
through `consumeEvent()`; the main loop plays the haptic pattern. A classifier
can veto or confirm an alert but cannot bypass persistence or cooldown.

### `VibrationHandler` (`main/actuators`)

Drives the MOSFET gate with LEDC PWM and plays non-blocking patterns. `play()`
and `start()` only latch state; `update()` advances the pattern from `loop()`.
A safety cap stops the motor after `VIBRATION_MAX_CONTINUOUS_MS` (3 s). The
implementation supports both the Arduino-ESP32 2.x channel API and the 3.x
pin-based LEDC API.

### `BatteryMonitor` (`main/power`)

Samples the divider on GPIO34 through the helpers in `common/power_config.h`.
`analogReadMilliVolts()` uses the chip's eFuse calibration, and the result is
averaged, scaled by the divider ratio and adjusted by
`POWER_ADC_CALIBRATION_FACTOR`. An IIR filter smooths the voltage. Readings
outside the plausible window (2.50–4.45 V) are reported as `FAULT` instead of
being filtered. The discharge curve is interpolated linearly from 4.20 V (100 %)
to 3.20 V (0 %).

### `PowerButton` (`main/controls`)

Debounces GPIO27 and emits one event per call: `SHORT_PRESS`, `LONG_PRESS`,
`DOUBLE_LONG_PRESS` or `RELEASED`. A long press fires once while the button is
held; the following release does not produce a short press. If a new press
starts within `BUTTON_DOUBLE_LONG_PRESS_GAP_MS` (900 ms) of that release, the
pair is reported as `DOUBLE_LONG_PRESS` and the firmware starts the neutral
capture instead of toggling power. The single-long-press power toggle is
therefore deferred by that gap. The button cannot disconnect the battery;
power-off is a logical state.

### `TelemetryServer` (`main/network`)

Connects the ESP32 to the same Wi-Fi router as the phone (station mode) and
serves the companion app. It is optional: with no credentials the device runs
exactly as before. It provides:

- `GET /api/health` — identity, IP, RSSI and uptime;
- `GET /api/reading` — the latest `PostureResult`, battery state and
  `classifyPosture()` label/severity;
- `POST /api/calibrate` — calls the same blocking neutral-capture routine as
  serial `c`;
- `POST /api/calibration/erase` and `POST /api/haptics/test`;
- a UDP beacon every two seconds on port `4210`, used by the app for discovery.

The HTTP handlers execute in `loop()`. A calibration request blocks the loop for
about 4.5 s by design (3 s settle + 120 samples at 10 ms); polling resumes
afterwards. Plain HTTP is used because
the device has no certificate infrastructure and the traffic never leaves the
local network.

### Companion app (`app/`)

The Flutter app is a separate client. It polls `/api/reading` every 600 ms,
keeps an in-memory classification history, renders the latest label and
deviation, and calls the calibration endpoints. It uses `dart:io` for HTTP and
UDP and `shared_preferences` only for the last device address. It does not
contain posture logic: the device is the single source of truth for
classification.

### `CalibrationStore` (`main/utils`)

Persists the user baseline and gyro bias in NVS under the `posture` namespace.
The record contains a magic value, version, baseline pitch/roll, gyro bias,
capture timestamp and an FNV-1a checksum over the preceding bytes. A record with
the wrong size, magic, version or checksum is rejected.

`captureNeutralPosture()` is a blocking, user-initiated routine. It collects a
fixed number of samples, rejects movement above the tilt-scatter and
angular-rate limits, and returns a descriptive outcome. `applyCalibrationRecord()`
restores the stored baseline, applies a plausible stored gyro bias, then attempts
a short still-period gyro refresh.

## Application state machine

`posture_corrector.ino` keeps a `DeviceState`:

```
SELF_TEST -> RUNNING
          -> NEEDS_CALIBRATION
          -> SENSOR_FAULT
          -> POWERED_OFF (logical)
```

- Boot runs the IMU self test, samples the battery and tries to restore NVS
  calibration.
- `RUNNING` means a valid baseline exists.
- `NEEDS_CALIBRATION` is entered when no valid baseline exists or the stored
  record is rejected.
- `SENSOR_FAULT` is entered when the IMU does not answer; the loop retries the
  bus every 5 s.
- A long press toggles `POWERED_OFF`. Sensing, display and alerts stop, but the
  MCU and serial console stay alive.
- A double long press starts the neutral-posture calibration while powered on;
  it is ignored while `POWERED_OFF`.

## Loop scheduling

All periodic work is scheduled in `loop()`:

| Work | Interval | Source |
|---|---|---|
| Button scan | 5 ms | `BUTTON_SCAN_INTERVAL_MS` |
| IMU sample | 20 ms | `IMU_SAMPLE_INTERVAL_MS` |
| Battery sample | 1000 ms | `BATTERY_SAMPLE_INTERVAL_MS` |
| Display refresh | 1000 ms | `DISPLAY_UPDATE_INTERVAL_MS` |
| Status LED | 500 ms | `STATUS_LED_INTERVAL_MS` |
| Serial report | 250 ms | `SERIAL_REPORT_INTERVAL_MS` |
| Diagnostics line | 5000 ms | `APP_DIAGNOSTIC_INTERVAL_MS` |
| HTTP client service | every pass | WebServer has no interval |
| UDP discovery beacon | 2000 ms | `WIFI_BEACON_INTERVAL_MS` |

`haptics.update()` and the network service run every pass, including while
logical power is off, so a running pattern can finish cleanly and the app can
still read the power-off state.

## Display variants

`SEGMENT_DISPLAY_TYPE` in `main/config.h` selects the display:

| Value | Name | Firmware support |
|---|---|---|
| 0 | `DISPLAY_NONE` | no display |
| 1 | `DISPLAY_TM1637` | production firmware |
| 2 | `DISPLAY_MAX7219` | test 05 only |
| 3 | `DISPLAY_BARE_7SEG` | test 05 only |
| 4 | `DISPLAY_DEDICATED_METER` | no GPIO; self-contained voltmeter |

The production build rejects MAX7219 and bare-display options at compile time
because those drivers are only maintained in the test sketch. Option 4 needs no
firmware at all.

## External dependencies

Only the ESP32 Arduino core is required: `Arduino.h`, `Wire.h`, `SPI.h`,
`Preferences.h` and `esp_system.h`. There are no third-party libraries.

## Validation boundary

Compilation validates syntax, types and linkage. It does not validate the analog
front end, motor driver, sensor mounting, battery behaviour or timing on real
hardware. Those checks are listed in `TESTING.md` and in the individual test
READMEs.
