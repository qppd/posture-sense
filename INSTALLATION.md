# Installation

## Requirements

| Tool | Version used for validation | Purpose |
|---|---|---|
| `arduino-cli` | 1.6.0 | compile and upload |
| `esp32` Arduino core | 3.0.5 | ESP32 toolchain and libraries |
| Bash | Git Bash on Windows, or a POSIX shell | run `src/esp/tools/build_all.sh` |
| USB driver | CP210x or CH340, depending on the DevKit | serial port |

The source also guards the LEDC API differences between Arduino-ESP32 2.x and
3.x, so a 2.0.x core can compile the sketches. The validated configuration is
core 3.0.5.

No third-party Arduino libraries are required. `Wire`, `SPI`, `Preferences` and
`esp_system` ship with the ESP32 core.

## Install the toolchain

1. Install `arduino-cli` from <https://arduino.github.io/arduino-cli/> and make
   sure it is on `PATH`.
2. Install the ESP32 core:

   ```bash
   arduino-cli core update-index
   arduino-cli core install esp32:esp32
   ```

3. Confirm the installation:

   ```bash
   arduino-cli version
   arduino-cli core list
   ```

   The output must contain a line beginning with `esp32:esp32`.

## Build every sketch

From the repository root:

```bash
bash src/esp/tools/build_all.sh
```

The script compiles the six single-subsystem bench sketches, the four display
variants of test 05, and the production firmware: eleven targets in total. It
creates wrapper sketches and logs under `.build/`, which is generated output and
not tracked.

Useful options:

```bash
# wipe previous build output first
CLEAN=1 bash src/esp/tools/build_all.sh

# use a different board definition
FQBN=esp32:esp32:esp32da bash src/esp/tools/build_all.sh

# use a non-default arduino-cli binary
ARDUINO_CLI=/path/to/arduino-cli bash src/esp/tools/build_all.sh
```

A target is reported as `PASS` when it compiles. The exit code is 0 only if every
target compiled. Compilation does not prove that the hardware works.

### Why the build helper exists

Arduino requires the sketch folder name to match the `.ino` file name. This
repository uses numbered folders such as `02_mpu6050/mpu6050_test.ino`, so
neither the IDE nor `arduino-cli` can open them directly. For each target the
script writes a one-line wrapper:

```
.build/<target>/<target>.ino
    #include "../../src/esp/tests/.../sketch.ino"
```

The real sketch is compiled unchanged, including its relative includes. Upload
from the generated folder.

## Upload

Connect the board, find the port, then upload:

```bash
arduino-cli board list
arduino-cli upload -p COM5 --fqbn esp32:esp32:esp32 .build/posture_corrector
```

Common targets:

| Target | Wrapper folder |
|---|---|
| Production firmware | `.build/posture_corrector` |
| ESP32 bring-up | `.build/esp32_basic` |
| MPU6050 test | `.build/mpu6050_test` |
| Vibration test | `.build/vibration_test` |
| Battery test | `.build/battery_voltage_test` |
| TM1637 display test | `.build/seven_segment_test_tm1637` |
| MAX7219 display test | `.build/seven_segment_test_max7219` |
| Bare display test | `.build/seven_segment_test_bare` |
| Dedicated meter check | `.build/seven_segment_test_meter` |
| Power-button test | `.build/power_button_test` |
| Integrated hardware test | `.build/integrated_hardware_test` |

If upload stalls at `Connecting...`, hold the **BOOT** button (GPIO0) while the
upload starts and release it after `Writing at 0x...`. Lower the upload speed to
115200 if the default speed is unreliable.

Open the serial monitor at **115200 baud, 8N1**:

```bash
arduino-cli monitor -p COM5 -c baudrate=115200
```

## Using the Arduino IDE

1. Install Arduino IDE 2.x.
2. Add the boards manager URL in Preferences:
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
3. Install **esp32 by Espressif Systems** in Boards Manager.
4. Select **ESP32 Dev Module** and the correct port.

The IDE cannot open the numbered test folders directly. Either run the build
helper and open the generated `.build/<target>` folder, or copy a `.ino` into a
folder with the same name and open that copy. Do not rename the repository
folders; the build helper and the documented commands depend on them.

## Board settings

| Setting | Value |
|---|---|
| Board | ESP32 Dev Module (`esp32:esp32:esp32`) |
| Upload speed | 921600 (fall back to 115200) |
| Flash size | 4 MB |
| Partition scheme | Default |
| CPU frequency | 240 MHz |
| Serial monitor | 115200 baud, 8N1 |

The firmware does not require a special partition table.

## Wi-Fi and companion app

The app and the ESP32 join the same router/SSID; no internet access is used.
Credentials are kept out of version control:

```bash
cp src/esp/common/network_secrets.example.h src/esp/common/network_secrets.h
```

Edit `network_secrets.h`:

```cpp
#define WIFI_SSID       "YOUR_ROUTER_SSID"
#define WIFI_PASSWORD   "YOUR_ROUTER_PASSWORD"
```

Then rebuild and flash the production firmware. At boot the serial monitor
prints the IP address and `http://<ip>/api/reading`; send `w` to print it again.
Without credentials the network module stays idle and the device behaves as
before.

Build and run the Flutter app:

```bash
cd app
flutter pub get
flutter run
```

The app discovers the device with a UDP beacon on port `4210`, or accepts a
manually entered IP. The phone must be on the same subnet. Disable AP/client
isolation if the router provides it; guest networks often block local traffic.
See [`app/README.md`](app/README.md).

## Configuration before flashing

Check these headers before building a device:

- `src/esp/common/network_secrets.h` — local Wi-Fi SSID/password (not tracked).
- `src/esp/common/pin_config.h` — GPIO map; the compile-time checks reject
  collisions and illegal output pins.
- `src/esp/common/power_config.h` — divider resistors, ADC calibration factor
  and battery thresholds.
- `src/esp/common/config.h` — posture thresholds, persistence, cooldown and
  haptic limits.
- `src/esp/main/config.h` — display selection and application policy.

`POWER_ADC_CALIBRATION_FACTOR` is 1.000 by default. Measure the real battery
voltage with a multimeter and set the factor to
`measured_volts / reported_volts` after the first flash. The procedure is also
printed by test 04.

## Troubleshooting

| Symptom | Fix |
|---|---|
| `arduino-cli: command not found` | add the binary directory to `PATH` |
| `Platform 'esp32:esp32' not found` | run `arduino-cli core install esp32:esp32` |
| Sketch folder name error | use `src/esp/tools/build_all.sh`; do not open numbered folders directly |
| No serial port | install the CP210x/CH340 driver; use a data cable, not charge-only |
| Garbage serial output | wrong baud rate or a noisy supply; use 115200 and USB power |
| Upload cannot connect | hold BOOT during connect; lower upload speed |
| Build cache error mentioning `core.a` | run `CLEAN=1 bash src/esp/tools/build_all.sh` and retry |
| App cannot find the device | same SSID, client isolation off, and the ESP32 serial log must show an IP |
| App connects but times out | check the IP/port; Android release builds must allow cleartext HTTP (already configured) |
| Board resets when the motor starts | check the flyback diode, gate pull-down and supply headroom |

For hardware-specific failures, see the README in the relevant test folder and
`src/esp/README.md`.
