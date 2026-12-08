# File Inventory

Inventory of the maintained repository. Line counts are approximate and exclude
blank lines.

## Root

| File | Purpose |
|---|---|
| `README.md` | Project overview, features, hardware summary, quick start, documentation index |
| `ARCHITECTURE.md` | Module responsibilities, data flow, state machine, scheduling |
| `INSTALLATION.md` | Toolchain, build helper, upload and IDE procedures |
| `DEVELOPMENT.md` | Coding conventions, extension rules, hardware-change checklist |
| `TESTING.md` | Compile matrix, bench sequence, production scenarios, limitations |
| `CHANGELOG.md` | Notable changes in the maintained baseline |
| `PROJECT_AUDIT.md` | Initial audit findings with severity and resolutions |
| `CLEANUP_PLAN.md` | Execution plan and deferred items |
| `FILE_INVENTORY.md` | This file |
| `FINAL_CLEANUP_REPORT.md` | What was actually changed and validated |
| `.gitignore` | Ignores `.build/`, legacy logs and editor/OS metadata |

## Shared firmware headers — `src/esp/common/`

| File | Purpose |
|---|---|
| `config.h` | Product identity, serial rate, loop intervals, posture thresholds, haptic limits, button timing, debug flags |
| `pin_config.h` | GPIO map for I2C, motor, ADC, button, LED and display options; compile-time conflict checks |
| `power_config.h` | Divider math, ADC sampling helpers, discharge curve, battery thresholds |
| `serial_utils.h` | Banner, chip information, reset reason, separators and `logInfo`/`logWarn`/`logError` |

## Production firmware — `src/esp/main/`

| File | Purpose |
|---|---|
| `posture_corrector.ino` | `setup()`, `loop()`, device state machine, serial commands, display driver, module wiring |
| `config.h` | Display selection and application policy |
| `sensors/mpu6050_handler.h` | IMU data structures and driver interface |
| `sensors/mpu6050_handler.cpp` | Register-level MPU6050 driver, filtering, self test, bias calibration |
| `actuators/vibration_handler.h` | Vibration pattern and handler interface |
| `actuators/vibration_handler.cpp` | LEDC PWM output, non-blocking pattern player, safety cap |
| `power/battery_monitor.h` | Battery reading/status interface |
| `power/battery_monitor.cpp` | ADC sampling, plausibility checks, IIR filter, status classification |
| `controls/power_button.h` | Button event and debounce interface |
| `controls/power_button.cpp` | Debounce state machine, short/long press detection |
| `posture/posture_detection.h` | Posture state, baseline, result and classifier interface |
| `posture/posture_detection.cpp` | Deviation calculation, persistence, hysteresis, cooldown, alert events |
| `utils/calibration.h` | NVS record, capture outcome and calibration API |
| `utils/calibration.cpp` | NVS persistence, checksum, neutral capture, record apply/build |

## Bench tests — `src/esp/tests/`

| File | Purpose |
|---|---|
| `01_esp32_basic/esp32_basic.ino` | Board, serial, chip info, GPIO output and task loop |
| `01_esp32_basic/README.md` | Wiring, expected output, troubleshooting, pass criteria |
| `02_mpu6050/mpu6050_test.ino` | Register-level IMU test, bias, neutral capture, raw dump |
| `02_mpu6050/README.md` | IMU wiring, calibration procedure, expected output |
| `03_vibration_motor/vibration_test.ino` | MOSFET driver, PWM intensity, pattern player |
| `03_vibration_motor/README.md` | Driver wiring and safety notes, commands, pass criteria |
| `04_battery_voltage/battery_voltage_test.ino` | Divider math, ADC diagnostics, gauge statistics |
| `04_battery_voltage/README.md` | Divider wiring and calibration procedure |
| `05_seven_segment/seven_segment_test.ino` | TM1637, MAX7219, bare and dedicated-meter variants |
| `05_seven_segment/README.md` | Module identification, wiring, commands |
| `06_power_button/power_button_test.ino` | Debounce, press types, logical power state |
| `06_power_button/README.md` | Button wiring and power-path discussion |
| `07_integrated_hardware/integrated_hardware_test.ino` | Integration of all production modules |
| `07_integrated_hardware/README.md` | Full harness wiring, expected output, pass criteria |

## Firmware documentation

| File | Purpose |
|---|---|
| `src/esp/README.md` | Hardware table, power path, GPIO table, wiring diagrams, library policy, build/upload notes, posture limitations, validation checklist |

## Build tooling

| File | Purpose |
|---|---|
| `src/esp/tools/build_all.sh` | Creates wrapper sketches, compiles every target, writes `.build/*.log`, returns non-zero on failure |

## Generated and untracked

| Path | Contents |
|---|---|
| `.build/` | Wrapper sketches, `compile_commands.json`, core objects, ELF/BIN/MAP files, per-target logs |
| `build_all.log` | Legacy root build log; ignored and no longer written |

The `.build/` tree is recreated by `src/esp/tools/build_all.sh`. It is not part
of the source distribution.

## Removed from version control

| Path | Reason |
|---|---|
| `.build/**` | Compiled output; reproducible from source |
| `build_all.log` | Stale log from a previous absolute path |

## No longer present

| Item | Reason |
|---|---|
| Host-side unit tests | None existed; the project is hardware-oriented |
| Third-party libraries | None required |
| CI configuration | None existed; the build script is the compile check |
| License file | None existed; owner decision required |
