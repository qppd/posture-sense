# Development

## Source layout

| Path | Responsibility |
|---|---|
| `src/esp/common/` | header-only configuration and small helpers shared by tests and firmware |
| `src/esp/main/` | production firmware modules |
| `src/esp/tests/` | independent bench sketches; each folder has its own README |
| `src/esp/tools/build_all.sh` | compile every target and display variant |

The common headers are included by both the tests and the production sketch so
the bench procedure exercises the same thresholds and pin map as the device.

## Build workflow

```bash
CLEAN=1 bash src/esp/tools/build_all.sh
```

Use `CLEAN=1` after changing a header, after moving the repository, or when the
build cache reports an error. The script prints one line per target and exits
non-zero if any target fails.

The generated `.build/` directory and the wrapper sketches inside it are not
source files. Do not edit them; they are recreated on every run.

## Coding conventions

- C++11-compatible Arduino code; no third-party libraries.
- Two-space indentation, braces on the same line, 100-column soft limit.
- `static` or an anonymous namespace for file-local helpers.
- `constexpr` for compile-time constants; `static inline` for header-only
  helpers.
- Use the types from `<stdint.h>` (`uint8_t`, `uint32_t`) rather than `int`
  where the width matters.
- Prefix application globals with `g_`; prefix private class members with `_`.
- Keep `loop()` non-blocking. Use `millis()` deadlines. `delay()` is only
  acceptable in user-initiated calibration or a bench self-test, and must be
  documented.
- Check every I2C and NVS return value. Do not silently continue with invalid
  sensor data.

Comments should explain hardware constraints, protocols, safety rules or
non-obvious decisions. Do not restate what the next line of code does.

## Adding a module

1. Put the header and implementation under a new folder in `src/esp/main/`.
2. Guard the header with an include guard and the `.cpp` with `#pragma once`.
3. Include the `.cpp` from `posture_corrector.ino` (and from the integrated test
   if it should be exercised there).
4. Add the module to `ARCHITECTURE.md` and, if it has a bench procedure, to
   `TESTING.md`.
5. Run `CLEAN=1 bash src/esp/tools/build_all.sh`.

Do not add a module as a separate translation unit unless the build system is
changed. Arduino will not compile it from a non-`src/` subfolder.

## Configuration rules

- Add a tunable to the appropriate header, not to a sketch.
- Keep defaults consistent with the documented hardware. If a default depends
  on a component that has not been confirmed, say so in the comment.
- Preserve the compile-time pin checks in `pin_config.h`. If a pin moves, update
  every affected check and the wiring tables in `src/esp/README.md`.
- Keep `main/config.h` limited to application policy; shared bench values belong
  in `common/config.h`.

## Hardware-related changes

These require bench verification and must be called out in the change
description:

- GPIO assignment or peripheral bus changes;
- PWM frequency, resolution or duty limits;
- ADC attenuation, divider values or calibration factor;
- battery thresholds or discharge curve;
- posture thresholds, persistence, cooldown or calibration acceptance limits;
- motor timing or the continuous-run safety cap;
- NVS record layout or checksum algorithm.

A change to the `StoredCalibration` layout must increment
`kCalibrationVersion` so old records are rejected rather than reinterpreted.

## Error handling

- `Mpu6050Handler::begin()` returning false is a hard fault; do not use the
  readings.
- A failed `imu.update()` invalidates the sample. The posture detector must not
  act on stale data.
- Battery readings outside the plausible window are faults, not low voltages.
- NVS failure is non-fatal: the device runs but cannot persist the baseline.
- Haptics failure disables feedback; the rest of the application continues.

## Testing expectations

At minimum, every change must keep `build_all.sh` green. Changes to posture
logic should also be checked against the scenarios in `TESTING.md` on hardware
when available. If hardware is not available, say so explicitly in the change
report; do not claim a physical test that was not run.

## Generated and local files

The repository ignores:

- `.build/` — compile output, wrappers and logs;
- `build_all.log` — legacy root-level build log (no longer written);
- editor and OS metadata.

Keep generated binaries, NVS dumps and personal serial logs out of commits.
