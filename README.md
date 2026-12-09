# Posture Sense

Firmware for a wearable posture corrector built on an ESP32 DevKit
(ESP32-WROOM-32). The device measures upper-back inclination with an MPU6050,
compares it with a per-user neutral baseline, and gives a haptic reminder when
the wearer stays slouched beyond a configurable threshold. A 7-segment display
can show battery voltage, and a power button provides short-press status and
long-press logical power control.

The repository contains both the production firmware and a numbered bench-test
suite that validates each subsystem before the garment is assembled.

## Project status

| Item | State |
|---|---|
| Firmware source | Implemented |
| Compile validation | See `TESTING.md`; all sketches are built by `src/esp/tools/build_all.sh` |
| Physical hardware validation | **Not performed** — requires the actual board, sensor, motor and battery |
| License | No license file is included in this repository |

A successful compile is not a hardware qualification. In particular, the
battery divider, boost converter output, motor driver and sensor mounting must
be measured and verified on the bench before the device is worn.

## Features

- Register-level MPU6050 driver (no third-party IMU library).
- Per-user neutral-posture calibration persisted in NVS.
- Slouch detection with entry/exit hysteresis, persistence timer, cooldown and a
  dominant-axis check.
- Non-blocking vibration patterns driven through an N-channel MOSFET.
- Battery monitoring through a 100 kΩ/100 kΩ divider on ADC1, with a
  configurable discharge curve and low/critical warnings.
- Debounced power button with short-press status and long-press logical power.
- Optional TM1637 4-digit battery display; MAX7219, bare multiplexed and
  dedicated-meter variants are supported by the display test sketch.
- Serial diagnostics and interactive commands at 115200 baud.
- Compile-time GPIO conflict checks in `src/esp/common/pin_config.h`.
- Wi-Fi JSON API for the Flutter companion app: live readings, per-reading
  classification, calibration, calibration erase and haptic test.
- Local-network discovery over UDP; no internet or cloud service is required.
- Flutter app with live dashboard, classification history, calibration wizard
  and connection settings (`app/`).

## Hardware summary

| Component | Connection |
|---|---|
| ESP32 DevKit (ESP32-WROOM-32) | 5 V into `VIN` from the LM2577 boost converter |
| MPU6050 | 3.3 V, I2C SDA GPIO21 / SCL GPIO22 |
| Vibration motor | low-side N-MOSFET, gate GPIO25, flyback diode required |
| Battery sense | 100 kΩ/100 kΩ divider from cell + to GPIO34, 100 nF at the tap |
| Power button | GPIO27 to GND, internal pull-up |
| Status LED | GPIO2 (on-board LED on most DevKit boards) |
| 7-segment display | Optional TM1637 on GPIO18/19 (production default is `DISPLAY_NONE`) |

The cell must never be connected directly to a GPIO. The TP4056 is a charger,
not a regulator; the LM2577 is a boost converter, not a charger. Full wiring
diagrams, pin constraints and safety notes are in
[`src/esp/README.md`](src/esp/README.md).

## Repository layout

```
posture-sense/
├── app/                          Flutter companion app
├── README.md                     project overview (this file)
├── ARCHITECTURE.md               module responsibilities and data flow
├── INSTALLATION.md               toolchain, build and upload
├── DEVELOPMENT.md                conventions and extension notes
├── TESTING.md                    bench-test sequence and commands
├── CHANGELOG.md                  notable changes
├── PROJECT_AUDIT.md              initial audit findings
├── CLEANUP_PLAN.md               cleanup execution plan
├── FILE_INVENTORY.md             file-by-file inventory
├── FINAL_CLEANUP_REPORT.md       cleanup results
└── src/esp/
    ├── README.md                 hardware, wiring and firmware details
    ├── common/                   shared configuration and helpers
    ├── main/                     production firmware
    ├── tests/                    independent subsystem tests (01–07)
    └── tools/build_all.sh        compile every sketch and display variant
```

The build output directory (`.build/`) is generated and is not tracked.

## Quick start

Prerequisites: `arduino-cli` 1.6 or newer and the `esp32` Arduino core
(validated with 3.0.5). Install the core once:

```bash
arduino-cli core install esp32:esp32
```

Compile every sketch and display variant:

```bash
bash src/esp/tools/build_all.sh
```

Upload the production firmware (replace `COM5` with your port):

```bash
arduino-cli upload -p COM5 --fqbn esp32:esp32:esp32 .build/posture_corrector
```

`arduino-cli` cannot open the numbered test folders directly because Arduino
requires the sketch folder name to match the `.ino` name. The build script
creates a thin wrapper for each target under `.build/`; the original sketches
are compiled unchanged. See `INSTALLATION.md` for details and IDE use.

### Companion app

The app needs the router credentials in
`src/esp/common/network_secrets.h` (ignored by Git; copy the `.example` file).
Flash the firmware, then run:

```bash
cd app
flutter pub get
flutter run
```

The ESP32 prints its IP address at boot; the app can also discover it over UDP.
The phone and the device must be on the same router, but no internet connection
is used. See [`app/README.md`](app/README.md).

## Configuration

All tunables are headers under `src/esp/common/` and `src/esp/main/`:

| File | Contents |
|---|---|
| `common/config.h` | serial rate, loop intervals, posture thresholds, haptics, button timing |
| `common/pin_config.h` | GPIO map and compile-time conflict checks |
| `common/power_config.h` | divider, ADC sampling, discharge curve, battery thresholds |
| `main/config.h` | display selection and application policy |

Change values there rather than hardcoding them in a sketch. Do not change the
GPIO map without checking the constraints documented in `pin_config.h`.

## Serial commands

The production firmware exposes these commands at 115200 baud:

| Key | Action |
|---|---|
| `h` | help |
| `s` | status snapshot |
| `c` | capture neutral posture (3 s countdown; hold still) |
| `g` | gyro zero-bias calibration |
| `i` | IMU self test |
| `b` | battery detail |
| `m` | haptic test |
| `d` | 7-segment display test |
| `x` | erase stored calibration |
| `l` | print the GPIO assignment |
| `w` | Wi-Fi / app API status |

A short button press repeats the current posture evaluation through the motor.
A 2 s long press toggles logical power. Logical power-off stops sensing, display
and alerts; it does **not** disconnect the cell.

## Posture detection

The detector compares live pitch/roll with a calibrated baseline:

```
accel -> pitch/roll -> deviation from baseline
      -> magnitude + dominant axis
      -> enter threshold (12 deg) -> persistence (2.5 s)
      -> alert + cooldown (8 s) -> rearm below exit threshold (8 deg)
```

The baseline is per wearer and must be recaptured after refitting. A single IMU
on the upper back measures its own inclination, not spinal curvature; forward
head posture and lumbar slouching that do not tilt the upper back are outside
what this sensor can observe. The full limitation list is in
`src/esp/README.md`.

## Testing

Run the bench tests in order; each one isolates a subsystem:

| Step | Sketch | Validates |
|---|---|---|
| 1 | `01_esp32_basic` | board, serial, GPIO, task loop |
| 2 | `02_mpu6050` | IMU bus, angles, bias, neutral capture |
| 3 | `03_vibration_motor` | MOSFET driver, PWM, patterns |
| 4 | `04_battery_voltage` | divider, ADC, gauge |
| 5 | `05_seven_segment` | display type and drive |
| 6 | `06_power_button` | debounce, press types, power logic |
| 7 | `07_integrated_hardware` | all four subsystems together |
| 8 | `main/posture_corrector` | full application, NVS baseline |

Each test has its own README with wiring, expected output and pass/fail
criteria. Compile commands, the validation matrix and hardware limitations are
in `TESTING.md`.

## Documentation

- [`ARCHITECTURE.md`](ARCHITECTURE.md) — modules, state machine and data flow.
- [`INSTALLATION.md`](INSTALLATION.md) — toolchain, building, uploading.
- [`DEVELOPMENT.md`](DEVELOPMENT.md) — source layout and extension rules.
- [`TESTING.md`](TESTING.md) — build/test commands and validation status.
- [`app/README.md`](app/README.md) — companion app, API and local-network setup.
- [`src/esp/README.md`](src/esp/README.md) — hardware, wiring and safety.

## Safety

- Never connect a Li-ion cell directly to a GPIO or an ADC pin.
- Set the LM2577 output to 5.0 V before connecting the DevKit.
- Drive the motor only through a logic-level MOSFET with a flyback diode and a
  gate pull-down.
- Keep the ADC tap below 3.1 V at a full charge.
- Do not use GPIO6–11 (SPI flash), GPIO1/3 (UART0) or GPIO34–39 as outputs.
- Charge the device on a non-flammable surface and do not leave a charging
  Li-ion cell unattended.

## License

No license file is included. Add an explicit license before distributing the
project or derived hardware/firmware.
