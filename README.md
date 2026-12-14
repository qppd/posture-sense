# Posture Sense

A wearable posture corrector built on an ESP32. Measures upper-back inclination with an MPU6050, provides haptic reminder when slouching beyond a configurable threshold. Includes 7-segment display and companion Flutter app.

## About

This project provides the firmware and companion Flutter application for a low-cost, battery-operated posture-monitoring device intended for personal use. The firmware is organized into modular components that can be tested individually and integrated for full-system validation.

## Features

- Register-level MPU6050 driver (no third-party IMU library)
- Per-user neutral-posture calibration persisted in NVS
- Slouch detection with hysteresis, persistence timer, cooldown and dominant-axis check
- Non-blocking vibration patterns driven through an N-channel MOSFET
- Battery monitoring via 100kΩ/100kΩ divider on ADC1
- Debounced power button: short-press status, long-press logical power control, double-long-press calibration
- Optional 7-segment TM1637 display
- Serial diagnostics at 115200 baud
- Wi-Fi JSON API for the Flutter companion app
- Local-network discovery over UDP (no internet required)

## Repository Structure

```
posture-sense/
├── app/                     Flutter companion app
├── src/esp/                 ESP32 firmware
│   ├── common/              Shared configuration and helpers
│   ├── tests/               Independent subsystem tests
│   └── main/                Production firmware
├── README.md                This file
├── ARCHITECTURE.md          Module responsibilities and data flow
├── INSTALLATION.md          Toolchain, build and upload procedures
├── DEVELOPMENT.md           Conventions and extension notes
├── TESTING.md               Bench-test sequence and commands
└── CHANGELOG.md             Notable changes
```

## Quick Start

1. Install Arduino CLI 1.6+ and ESP32 core 3.0.5:
   ```bash
   arduino-cli core install esp32:esp32
   ```

2. Build all sketches:
   ```bash
   bash src/esp/tools/build_all.sh
   ```

3. Upload firmware:
   ```bash
   arduino-cli upload -p COM5 --fqbn esp32:esp32:esp32 .build/posture_corrector
   ```

## Documentation

- [ARCHITECTURE.md](ARCHITECTURE.md) – Module design and data flow
- [INSTALLATION.md](INSTALLATION.md) – Build and upload guide
- [DEVELOPMENT.md](DEVELOPMENT.md) – Development conventions
- [TESTING.md](TESTING.md) – Hardware-in-the-loop validation
- [src/esp/README.md](src/esp/README.md) – Hardware details and wiring

## License

Add an MIT or Apache 2.0 license before distribution.