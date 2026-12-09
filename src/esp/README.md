# Posture Sense — ESP32 firmware

Modular Arduino-for-ESP32 firmware for a wearable posture corrector: MPU6050
orientation monitoring, calibration-based slouch detection, haptic feedback,
battery monitoring and power-button handling.

Everything here is split into **independently uploadable component tests** plus
one **production application**. Each test validates exactly one subsystem on the
bench, so a failure is localised instead of being buried in an integration.

```
src/esp/
├── README.md                     <- this file
├── common/                       shared, header-only configuration
│   ├── config.h                  timings, thresholds, feedback defaults
│   ├── pin_config.h              GPIO map + compile-time conflict checks
│   ├── power_config.h            divider, ADC, discharge curve, helpers
│   └── serial_utils.h            banner / chip info / logging helpers
├── tests/
│   ├── 01_esp32_basic/           board, serial, GPIO, task loop
│   ├── 02_mpu6050/               IMU detection, angles, calibration
│   ├── 03_vibration_motor/       MOSFET driver, PWM, patterns
│   ├── 04_battery_voltage/       divider, ADC calibration, gauge
│   ├── 05_seven_segment/         4 module types, display test
│   ├── 06_power_button/          debounce, press types, power logic
│   └── 07_integrated_hardware/   all four subsystems together
├── main/                         production firmware
│   ├── posture_corrector.ino
│   ├── config.h
│   ├── sensors/mpu6050_handler.{h,cpp}
│   ├── actuators/vibration_handler.{h,cpp}
│   ├── power/battery_monitor.{h,cpp}
│   ├── controls/power_button.{h,cpp}
│   ├── posture/posture_detection.{h,cpp}
│   └── utils/calibration.{h,cpp}
└── tools/
    └── build_all.sh              compiles every sketch + all display variants
```

---

## 1. Hardware

| # | Component | Electrical notes (verify before wiring) |
|---|---|---|
| 1 | ESP32 DevKit (ESP32-WROOM-32) | 3.3 V logic, 5 V into `VIN`, ~240 mA WiFi peaks |
| 2 | MPU6050 module | 3.3 V supply (2.375–3.46 V per datasheet), I2C, ±2 g / ±250 °/s used here |
| 3 | Vibration motor module | coin type ≈ 3 V / 60–100 mA — **needs a MOSFET** |
| 4 | 7-segment battery display | type must be identified: see test 05 |
| 5 | Power button | momentary, to GND, internal pull-up |
| 6 | Li-ion 3.7 V 5000 mAh | 4.20 V full, 3.20 V practical empty |
| 7 | TP4056 module | **charger only** — not a regulator |
| 8 | LM2577 module | **boost converter only** — not a charger; set to 5.0 V before connecting the DevKit |

### Power path

```
[ 3.7 V Li-ion 5000 mAh ]
     |                                   TP4056: charges the cell.
     +--> TP4056 B+/B-                   Its OUT+/OUT- is NOT a 3.3 V or 5 V rail.
     |
     +--> LM2577 boost, set to 5.0 V --> ESP32 VIN (5V pin)
     |                                   The DevKit's own regulator makes 3.3 V,
     |                                   which feeds the ESP32, MPU6050 and display.
     |
     +--> 100k/100k divider --> GPIO34 (ADC1)   battery sense, 2.1 V max
```

Rules that must hold:

- The cell never touches a GPIO. Only the divider tap reaches the ADC.
- No GPIO drives the motor. A logic-level N-MOSFET does, with a flyback diode.
- TP4056 does not power the ESP32; LM2577 does not charge the cell.
- All grounds are common (cell, TP4056, boost converter, ESP32, driver stage).
- Set the LM2577 output to 5.0 V **with the battery connected and no load**
  before wiring it to the DevKit. A boost converter set too high will destroy
  the board.

---

## 2. Testing sequence

Run in order. Each step is a precondition for the next; the integrated test only
makes sense when the individual pieces already pass.

| Step | Sketch | Validates | Blocks next step |
|---|---|---|---|
| 1 | `01_esp32_basic` | board, serial, GPIO | everything |
| 2 | `02_mpu6050` | IMU bus, angles, bias | posture logic |
| 3 | `03_vibration_motor` | driver stage, patterns | haptic feedback |
| 4 | `04_battery_voltage` | divider, ADC, gauge | power management |
| 5 | `05_seven_segment` | display type + drive | battery readout |
| 6 | `06_power_button` | debounce, press types | user control |
| 7 | `07_integrated_hardware` | all together, threshold → pulse | the garment |
| 8 | `main/posture_corrector` | full application, NVS baseline | field use |

---

## 3. GPIO assignment table

| Signal | GPIO | Direction | Why this pin |
|---|---|---|---|
| I2C SDA | 21 | I/O | default ESP32 I2C, not a strapping pin |
| I2C SCL | 22 | I/O | default ESP32 I2C |
| Motor gate (MOSFET) | 25 | output | safe at boot, output-capable, not ADC2 |
| Battery ADC | 34 | analog in | ADC1, input-only, keeps working with WiFi |
| Power button | 27 | input | output-capable, not strapping, not ADC2 |
| Status LED | 2 | output | on-board LED on most DevKit boards |
| TM1637 CLK | 18 | output | display option B |
| TM1637 DIO | 19 | I/O | display option B |
| MAX7219 DIN / CLK / CS | 23 / 18 / 5 | output | display option C |
| Bare segments a…g, dp | 13, 14, 16, 17, 18, 19, 23, 32 | output | display option D |
| Bare digit commons D1…D4 | 4, 5, 26, 33 | output | display option D |

Deliberately **not used**: GPIO6–11 (SPI flash), GPIO1/3 (UART0), GPIO0/12/15
(boot strapping), and GPIO34–39 for anything that must drive a load.

Display options are mutually exclusive — only one is ever wired, which is why
some pins appear in more than one option.

`common/pin_config.h` rejects duplicate or illegal assignments at compile time
with `#error`, so a pin conflict cannot reach the hardware silently.

---

## 4. Wiring diagrams

Full bench harness (all tests):

```
                          3V3 ---+----------------------- MPU6050 VCC
                                 |
                                 +--- TM1637 VCC (option B)
                                 |
                                 +--- 100k (R1) ----+---- GPIO34
                                                    |
                                                 100k (R2)
                                                    |
                                                   GND
                                
  GPIO21 ------------------------ MPU6050 SDA
  GPIO22 ------------------------ MPU6050 SCL
  GND --------------------------- MPU6050 GND, button, MOSFET source, divider, display

  GPIO25 --[100R]-- G(gate)
                    |                MOSFET (AO3400)
                  [10k]              D --- motor (-)
                    |                S --- GND
                   GND               motor (+) --- 3V3 (bench) / 5V (device)
                                     flyback diode across the motor

  GPIO27 ------------------------ button ------------------------ GND

  BATT+ --[100k]--+--[100k]-- GND        (100 nF from tap to GND)
                  |
                GPIO34
```

Motor driver detail (mandatory):

```
   +3V3 / +5V
       |
   [ motor ]
       |
       +----|>|----+     diode cathode (band) to +3V3/+5V
       |           |
       D           |
  G ---+  MOSFET   |
  |        S       |
 100R      |       |
  |        +-------+
 GPIO25    |
          GND
```

MPU6050 mounting (mechanical requirement):

```
        +Y (wearer's left)
         ^
         |
  +X <---+---> (out of the back)
         |
         v
        +Z up the spine (toward the head)     upright posture => gravity ~ (0, 0, +1 g)
```

Mount on the upper back between the shoulder blades, sensor plane vertical, held
firmly against the body with a non-stretch strap.

---

## 5. Required Arduino libraries

**None beyond the ESP32 Arduino core** (`Wire.h`, `SPI.h`, `Preferences.h`,
`WiFi.h`, `WebServer.h`, `ESPmDNS.h`, `WiFiUdp.h`, `esp_system.h` are all part
of it).

This is a deliberate engineering choice:

- no MPU6050 library → no version drift, no "Wire vs I2Cdev" conflicts, and the
  register access is visible for debugging;
- no TM1637 library → the popular ones are unmaintained; the protocol is 40 lines;
- `Preferences` (NVS) comes with the core and persists the calibration baseline.

Install the core: Boards Manager → **esp32 by Espressif Systems** (2.0.x or 3.x;
the LEDC API differences are handled in `vibration_handler.cpp`).

---

## 6. Building and upload instructions

### The folder-name problem (and how this project solves it)

Arduino requires the sketch folder name to match the `.ino` file name:

```
error: main file missing from sketch: .../02_mpu6050/02_mpu6050.ino
```

This project uses numbered folders (`02_mpu6050/mpu6050_test.ino`) as required by
the project layout, so `arduino-cli`/the IDE will refuse to open them directly.

`tools/build_all.sh` creates a thin wrapper per target in `.build/<name>/` whose
folder name matches the sketch name and which includes the real `.ino` by
relative path. The real sketch is compiled **unchanged**, relative includes and
all. Upload from the generated folder:

```bash
bash src/esp/tools/build_all.sh

arduino-cli upload -p COM5 --fqbn esp32:esp32:esp32 .build/esp32_basic
arduino-cli upload -p COM5 --fqbn esp32:esp32:esp32 .build/mpu6050_test
arduino-cli upload -p COM5 --fqbn esp32:esp32:esp32 .build/vibration_test
arduino-cli upload -p COM5 --fqbn esp32:esp32:esp32 .build/battery_voltage_test
arduino-cli upload -p COM5 --fqbn esp32:esp32:esp32 .build/seven_segment_test_tm1637
arduino-cli upload -p COM5 --fqbn esp32:esp32:esp32 .build/power_button_test
arduino-cli upload -p COM5 --fqbn esp32:esp32:esp32 .build/integrated_hardware_test
arduino-cli upload -p COM5 --fqbn esp32:esp32:esp32 .build/posture_corrector
```

Prefer the IDE? Copy the `.ino` into a folder with the same name and open that.

### Why the module `.cpp` files are included from the `.ino`

Arduino's builder compiles only the sketch root and a `src/` subfolder — files in
`sensors/`, `power/`, etc. would be ignored, and linking would fail. The main
sketch therefore includes them:

```cpp
#include "sensors/mpu6050_handler.cpp"
```

Each module guards itself with `#pragma once`, so double inclusion is harmless.
This keeps the specified directory layout working in both the IDE and
`arduino-cli` without a custom build system. If you later move to PlatformIO or
CMake, drop those includes and compile the `.cpp` files as normal translation
units — no source changes required.

### Serial commands (main firmware)

| Key | Action |
|---|---|
| `h` | help |
| `s` | status snapshot |
| `c` | capture neutral posture (3 s countdown, must hold still) |
| `g` | gyro zero-bias calibration |
| `i` | IMU self test |
| `b` | battery detail |
| `m` | haptic test |
| `d` | display test |
| `x` | erase stored calibration |
| `l` | print GPIO map |
| `w` | Wi-Fi / app API status |

Short press = posture feedback through the motor. Long press (2 s) = logical
power off/on. Double long press (hold 2 s, release, press again within
`BUTTON_DOUBLE_LONG_PRESS_GAP_MS` = 900 ms) = capture the neutral posture,
so the device can be calibrated while worn, without serial or the app.

### Companion app and Wi-Fi API

The production firmware can join the same Wi-Fi router as the phone and serve
the Flutter app in `app/`. No internet connection is used.

1. Copy `common/network_secrets.example.h` to `common/network_secrets.h` and
   fill in the router SSID/password. The real file is ignored by Git.
2. Flash the firmware. The serial log prints the device IP and
   `http://<ip>/api/reading`; `w` prints it again.
3. Run the app (`cd app && flutter run`) and use **Scan for device**, or enter
   the IP manually.

API endpoints:

| Method | Path | Purpose |
|---|---|---|
| GET | `/api/health` | identity, IP, RSSI, uptime |
| GET | `/api/reading` | live angles, battery and classification |
| POST | `/api/calibrate` | capture the neutral posture |
| POST | `/api/calibration/erase` | delete the stored baseline |
| POST | `/api/haptics/test` | fire one vibration |

The device broadcasts a UDP discovery beacon on port `4210`. The phone must be
on the same subnet; routers with AP/client isolation or a captive portal will
block discovery and HTTP. The API is plain HTTP and unauthenticated by design —
keep it on a trusted local network.

Calibration runs the same blocking capture as serial `c` (3 s settle + 120
samples at 10 ms), so the HTTP request takes about 4.5 s. The app uses a 30 s
timeout.

---

## 7. Posture detection: how it decides, and what it cannot do

### Pipeline

```
accel -> pitch/roll -> deviation from calibrated baseline
      -> magnitude + dominant axis
      -> enter threshold (12°) -> persistence (2.5 s)
      -> alert + cooldown (8 s) -> needs deviation < exit threshold (8°) to rearm
```

- **Baseline, not an absolute angle.** No single pitch value means "slouching";
  the neutral posture is captured per user per fitting and stored in NVS.
- **Persistence** rejects reaching, stretching and chair adjustments.
- **Hysteresis** (enter 12° / exit 8°) prevents chatter at the threshold.
- **Cooldown** stops repeated nagging.
- **Dominant-axis check** stops two small errors on both axes from summing into
  a false alert.
- **ML hook**: `PostureDetector::setClassifier()` accepts a callback that can
  veto or confirm an alert, but can never bypass persistence/cooldown. That is
  the intended integration point for a future classifier.

### Limitations (state these in the user manual)

1. A single IMU measures **its own orientation**, not spinal curvature. It cannot
   measure absolute spinal posture.
2. **Forward head posture** with an unchanged upper-back angle is invisible to an
   upper-back sensor.
3. Lumbar slouching that does not tilt the upper back is missed.
4. A loose strap or a sensor rotating on the body silently shifts the baseline —
   **recalibrate after refitting**.
5. Static posture only: the accelerometer-based angle is meaningful at rest;
   vigorous movement produces transient deviations (hence the persistence timer).
6. Recommended mounting: T3–T5, between the shoulder blades, vertical plane,
   +Z up the spine, +X out of the back, firm non-stretch strap.

---

## 8. Validation status

Two independent columns — a sketch that compiles is **not** a tested device.

| Target | Compiles | Hardware tested | Notes |
|---|---|---|---|
| `01_esp32_basic` | ✅ | ⬜ not tested | |
| `02_mpu6050` | ✅ | ⬜ not tested | |
| `03_vibration_motor` | ✅ | ⬜ not tested | |
| `04_battery_voltage` | ✅ | ⬜ not tested | |
| `05_seven_segment` (TM1637) | ✅ | ⬜ not tested | |
| `05_seven_segment` (MAX7219) | ✅ | ⬜ not tested | |
| `05_seven_segment` (bare) | ✅ | ⬜ not tested | |
| `05_seven_segment` (dedicated meter) | ✅ | ⬜ not tested | |
| `06_power_button` | ✅ | ⬜ not tested | |
| `07_integrated_hardware` | ✅ | ⬜ not tested | |
| `main/posture_corrector` | ✅ | ⬜ not tested | |

Status key: ⬜ not tested · ✅ passed · ❌ failed.

Compilation was performed with `arduino-cli` 1.6.0 against **esp32:esp32 3.0.5**,
FQBN `esp32:esp32:esp32`, using `tools/build_all.sh`. Re-run it after any change.

**Everything marked "not tested" requires the physical hardware.** Do not ship on
the strength of a successful compile.

---

## 9. Remaining physical validation tasks

1. Measure the LM2577 output **before** connecting the DevKit; confirm 5.0 V ±0.1 V
   at no load and ≥ 4.8 V with the motor running.
2. Confirm the battery divider never exceeds 3.1 V at the ADC with a fully
   charged cell (measure, don't assume).
3. Scope the 3V3 and 5V rails during motor start-up; add bulk capacitance if the
   dip exceeds ~0.3 V.
4. Confirm the motor is fully off when idle (measure current: should be ~0 mA).
5. Run test 04 through a real discharge and record the gauge error at 3.9 / 3.8 /
   3.7 / 3.6 V; adjust the curve if needed.
6. Capture the neutral baseline on at least three different wearers and confirm
   the 12° threshold is comfortable for all of them.
7. Wear the device for one hour and log false-positive/false-negative counts.
8. Verify the strap does not let the sensor rotate (mark the mounting angle with
   a reference line before and after the session).
9. Confirm the power button cannot be triggered accidentally by the strap.
10. Verify charging while running (TP4056 + LM2577 in parallel) does not overheat
    the cell or trip the protection board.

---

## 10. Specifications that must be confirmed (not assumed)

These hardware questions are still open:

| Item | Why it matters | What is needed |
|---|---|---|
| 7-segment module type | decides whether firmware or wiring is required | photo of the silkscreen / part number |
| Vibration motor rated voltage and current | 3 V vs 5 V changes which rail and MOSFET | motor label or measured current |
| MOSFET part number | gate threshold must be < 2.5 V for 3.3 V drive | part number |
| MPU6050 board variant (AD0 state, LDO present) | address and supply voltage | board photo |
| LM2577 module version and setpoint | output must be 5.0 V before connection | measured output |
| Cell chemistry (4.20 V vs 4.35 V) | changes the 100 % point of the gauge | cell datasheet |
| Strap/mounting position | determines the axis mapping and baseline stability | mechanical drawing |

Until each is confirmed, the firmware uses the documented defaults in
`common/*.h`, which are safe for the parts listed in section 1 — not for unknown
substitutes.

---

## 11. Safety summary

- 3.7 V cell → never to a GPIO, never reverse-polarity, never without protection.
- TP4056 charges; LM2577 boosts; neither substitutes for the other.
- Motor → always through a MOSFET with a flyback diode and a gate pull-down.
- ADC pins → ≤ 3.1 V (11 dB attenuation) and never above 3.3 V.
- Set the boost output before connecting the ESP32.
- Charge with the device off and on a non-flammable surface; do not leave a
  charging Li-ion cell unattended.
- Do not use GPIO6–11, GPIO0/12/15, or GPIO34–39 as outputs.
