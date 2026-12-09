# Testing

## What can and cannot be tested here

The project targets physical hardware. This repository provides:

- a compile check for every sketch and display variant;
- seven bench sketches that validate one subsystem each on real hardware;
- an integrated bench sketch that compiles the production modules together.

There is no host-side unit-test framework, no simulator and no CI hardware. The
compile check proves syntax, types and linkage; it does not prove that the
analog front end, motor driver, sensor mounting or battery behaviour is correct.

## Compile validation

```bash
CLEAN=1 bash src/esp/tools/build_all.sh
```

Validated environment:

| Tool | Version |
|---|---|
| `arduino-cli` | 1.6.0 |
| `esp32:esp32` core | 3.0.5 |
| FQBN | `esp32:esp32:esp32` |

Results are written to `.build/<target>.log`. The script exits 0 only when every
target compiles.

### Compile matrix

| Target | Source | Result |
|---|---|---|
| `esp32_basic` | `tests/01_esp32_basic/esp32_basic.ino` | See final run below |
| `mpu6050_test` | `tests/02_mpu6050/mpu6050_test.ino` | See final run below |
| `vibration_test` | `tests/03_vibration_motor/vibration_test.ino` | See final run below |
| `battery_voltage_test` | `tests/04_battery_voltage/battery_voltage_test.ino` | See final run below |
| `power_button_test` | `tests/06_power_button/power_button_test.ino` | See final run below |
| `integrated_hardware_test` | `tests/07_integrated_hardware/integrated_hardware_test.ino` | See final run below |
| `posture_corrector` | `main/posture_corrector.ino` | See final run below |
| `seven_segment_test_tm1637` | test 05, `-DSEG_DISPLAY_TYPE=1` | See final run below |
| `seven_segment_test_max7219` | test 05, `-DSEG_DISPLAY_TYPE=2` | See final run below |
| `seven_segment_test_bare` | test 05, `-DSEG_DISPLAY_TYPE=3` | See final run below |
| `seven_segment_test_meter` | test 05, `-DSEG_DISPLAY_TYPE=4` | See final run below |

## Bench sequence

Run the tests in order. A later test assumes the earlier ones pass.

| Step | Sketch | What to prove | Blocks |
|---|---|---|---|
| 1 | `01_esp32_basic` | board boots, serial works, GPIO toggles | everything |
| 2 | `02_mpu6050` | I2C bus, WHO_AM_I, plausible angles, bias | posture logic |
| 3 | `03_vibration_motor` | MOSFET stage, patterns, non-blocking loop | haptic feedback |
| 4 | `04_battery_voltage` | divider, ADC, gauge | power management |
| 5 | `05_seven_segment` | module type and display drive | battery readout |
| 6 | `06_power_button` | debounce, press types, logical power | user control |
| 7 | `07_integrated_hardware` | all four subsystems together | garment assembly |
| 8 | `main/posture_corrector` | full application, NVS baseline | field use |

Upload each target from its wrapper folder, for example:

```bash
arduino-cli upload -p COM5 --fqbn esp32:esp32:esp32 .build/esp32_basic
arduino-cli upload -p COM5 --fqbn esp32:esp32:esp32 .build/mpu6050_test
arduino-cli upload -p COM5 --fqbn esp32:esp32:esp32 .build/integrated_hardware_test
arduino-cli upload -p COM5 --fqbn esp32:esp32:esp32 .build/posture_corrector
```

Open the monitor at 115200 baud. Each test folder's README lists wiring,
expected output and a pass/fail checklist.

## Production firmware scenarios

These are the checks that matter for the assembled device.

### Boot and calibration

1. Power on with no stored calibration. The banner, chip information, IMU self
   test and battery reading must appear.
2. The state must be `NEEDS_CALIBRATION` (or `SENSOR_FAULT` if the IMU is not
   connected).
3. Send `c`, hold still through the countdown. The baseline must be stored in
   NVS and the state must become `RUNNING`.
4. Power-cycle. The baseline must be restored and the state must return to
   `RUNNING`.
5. Send `x`. The stored record and the in-memory baseline must be cleared.

### Slouch detection

1. In the calibrated posture, `deviation` must be near 0°.
2. Lean forward past 12° and hold. After about 2.5 s one alert must fire.
3. Keep leaning. No second alert may fire inside the 8 s cooldown.
4. Return below 8°, then lean again after the cooldown. A new alert must fire.
5. Lean sideways. The dominant-axis check should prevent an alert unless one
   axis exceeds 5° and the magnitude exceeds the enter threshold.

### Battery and power

1. Compare the reported voltage with a multimeter at the cell; adjust
   `POWER_ADC_CALIBRATION_FACTOR` if needed.
2. Verify `LOW`, `CRITICAL` and `FAULT` messages at the configured thresholds.
3. A short press must repeat the posture state through the motor.
4. A 2 s long press must enter logical power-off: no sensing, display or alerts.
   A second long press must resume.
5. Confirm that logical power-off does not disconnect the cell.
6. On a calibrated device, a double long press (hold 2 s, release, press again
   within ~1 s) must run the neutral capture and store a new baseline. The
   capture must be ignored while logically powered off.
7. A single long press must still toggle power, about 0.9 s after release.

### Display (if fitted)

1. `d` must show the current battery voltage.
2. In test 05, the all-segments step must light every segment; a dark segment
   indicates a wiring or driver fault.
3. For a dedicated meter (type A), no GPIO may be connected to it.

## Companion app and Wi-Fi API

Software checks:

```bash
cd app
flutter analyze
flutter test
flutter build apk --debug
```

Local-network checks with the real device (not performed here):

1. Flash the firmware with `network_secrets.h` filled in. The serial log must
   show an IP address and `API ready`.
2. From a phone on the same SSID, `GET http://<ip>/api/health` must return JSON.
3. The app's **Scan for device** must find the UDP beacon within 6 seconds.
4. `GET /api/reading` must expose `posture.label` and `severity`; confirm that
   leaning forward labels `leaning_forward` and holding it labels
   `slouching_forward`.
5. **Calibrate** must take about 4.5 s, return a baseline, and the next reading
   must classify as `upright`.
6. Erase must return the device to `uncalibrated`/`NEEDS_CALIBRATION`.
7. Confirm the API still answers while logical power is off (long press).

Router requirements: both devices on the same SSID/subnet, no client isolation,
and no captive portal. The API is plain HTTP and has no authentication; do not
expose it outside the trusted local network.

## Regression checks after a code change

- `CLEAN=1 bash src/esp/tools/build_all.sh` is green.
- No GPIO number changed without updating `pin_config.h` and the wiring tables.
- The `StoredCalibration` layout and version are unchanged unless the version
  was bumped.
- Posture thresholds, persistence, cooldown and haptic caps still match the
  documented defaults.
- The serial command table in the README matches the `switch` in
  `handleSerialCommands()`.
- No new generated files are tracked.

## Hardware limitations of this validation

- No physical ESP32, MPU6050, motor, battery or display was available during the
  cleanup. All hardware results marked "not tested" remain open.
- The battery gauge is an estimate based on a generic Li-ion discharge curve, not
  a coulomb counter.
- A single upper-back IMU cannot measure spinal curvature. See
  `src/esp/README.md` for the full limitation list.

## Final compile run

The final per-target result is recorded in `FINAL_CLEANUP_REPORT.md`, section
"Build results". If the two documents disagree, the report reflects the last
actual run.
