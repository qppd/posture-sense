# Test 02 — MPU6050 accelerometer / gyroscope

## 1. Purpose

Validate the MPU6050 on the real I2C bus and establish the two numbers the
whole project depends on: **sensor bias** and the **neutral posture baseline**.

The sketch is deliberately register-level (no third-party library), so every
value on screen can be traced back to a byte on the wire. That is what makes it
useful when a wire is loose at 2 a.m.

Covered by this test:

- I2C detection on `0x68` (AD0 → GND) and `0x69` (AD0 → 3V3)
- `WHO_AM_I` verification and register configuration read-back
- accelerometer and gyroscope values in g and °/s, plus die temperature
- pitch/roll computed from the accelerometer
- gyro zero-bias and accelerometer level-offset calibration
- neutral posture capture with movement rejection
- detection of invalid frames (all-zero, saturated, implausible |a|)
- I2C error counting with error names

## 2. Required components

| Item | Notes |
|---|---|
| ESP32 DevKit | 3.3 V logic |
| MPU6050 module (GY-521 or similar) | 3-axis accelerometer + 3-axis gyroscope |
| 4 jumper wires | SDA, SCL, 3V3, GND |
| USB cable | for power and serial |

The MPU6050 is a **3.3 V part** (supply 2.375–3.46 V per the datasheet). Most
GY-521 boards carry an LDO and accept 5 V on VCC, but the I2C lines are then
still pulled up to the board's 3.3 V rail. Feed VCC from **3V3** to keep
everything at one logic level.

## 3. Wiring connections

| MPU6050 pin | ESP32 pin | Notes |
|---|---|---|
| VCC | 3V3 | not 5 V unless the module explicitly has an LDO |
| GND | GND | common ground |
| SDA | GPIO21 | 4.7 kΩ pull-up to 3V3 (usually on the module) |
| SCL | GPIO22 | 4.7 kΩ pull-up to 3V3 |
| AD0 | GND | address 0x68; tie to 3V3 for 0x69 |
| INT | not connected | polling is used |

```
MPU6050            ESP32
 VCC  ------------ 3V3
 GND  ------------ GND
 SDA  ------------ GPIO21
 SCL  ------------ GPIO22
 AD0  ------------ GND      (0x68)
 INT      (nc)
 XDA/XCL  (nc)              (auxiliary I2C, unused)
```

## 4. GPIO assignments

| Function | GPIO | Notes |
|---|---|---|
| I2C SDA | 21 | `PIN_I2C_SDA` |
| I2C SCL | 22 | `PIN_I2C_SCL` |
| Bus clock | — | 400 kHz (`I2C_CLOCK_HZ`) |

## 5. Required libraries

Only `Wire.h`, which ships with the ESP32 Arduino core. **No external MPU6050
library is required** — this is intentional: it removes version/API mismatch as
a failure mode.

## 6. Arduino IDE setup

ESP32 core installed, board **ESP32 Dev Module**, 115200 baud monitor. See
test 01 for the full IDE setup. Because the folder name (`02_mpu6050`) differs
from the sketch name, compile/upload through the helper:

```bash
bash src/esp/tools/build_all.sh
arduino-cli upload -p COMx --fqbn esp32:esp32:esp32 .build/mpu6050_test
```

## 7. Upload instructions

1. Wire the sensor **before** powering up.
2. Upload, then open the serial monitor at 115200.
3. The sketch prints detected address, `WHO_AM_I`, and the configuration result.
4. Press `c` with the board flat and still: records bias.
5. Press `n` in your neutral posture: records the baseline.

### Determining the neutral upright posture

1. Strap the sensor on the **upper back, between the shoulder blades (T3–T5)**,
   flat against the body, with **+Z pointing up the spine** and **+X pointing
   away from the back**.
2. Sit/stand the way the device should consider *correct*: shoulders back, head
   level, natural lumbar curve. Do not over-extend — the baseline must be a
   posture you can actually hold.
3. Press `n`, stay still for ~1.2 s.
4. The output must show `Mean` and `Scatter`. Scatter above ~2° means you moved;
   the capture is rejected on purpose.
5. Confirm the live `dPitch`/`dRoll` read near 0 in that posture.
6. Slouch forward: `dPitch` should grow positive. If it does not move, the
   sensor is mounted on the wrong axis — rotate it so +X leaves the back.

## 8. Expected Serial Monitor output

```
Scanning the bus for 0x68 / 0x69...
I2C device found at 0x68, WHO_AM_I = 0x68
MPU6050 configured: +-2 g, +-250 deg/s, DLPF 44 Hz, 100 Hz ODR.
TEST 02 RESULT: sensor detected and configured.
...
[  1234] OK   aX=+0.012 aY=-0.004 aZ=+0.998 g | gX=  -0.21 gY=  +0.08 gZ=  -0.34 dps | pitch= +1.21 roll= -0.45 T=29.1C | dPitch= +0.03 dRoll= +0.01
```

After `c`:

```
Accel bias : X 142.0  Y -88.0  Z 1631.0 LSB
Gyro bias  : X 0.214  Y -0.087  Z 0.352 deg/s
Samples    : 400
```

After `n`:

```
Mean   : pitch 0.42 deg, roll -0.31 deg
Scatter: pitch 0.11 deg, roll 0.09 deg, gyro 0.42 deg/s
Neutral posture stored for this session (not persisted).
```

Bad wiring:

```
[  2400] I2C READ FAILED (code 5 = timeout), errors=17
```

## 9. Troubleshooting

| Symptom | Cause / fix |
|---|---|
| `MPU6050 NOT FOUND` | SDA/SCL swapped, no pull-ups, VCC on 5 V, or AD0 floating |
| Detected but no data | insufficient 3.3 V current — power from USB, add 100 µF near the module |
| `WHO_AM_I = 0x70/0x71` | MPU6500/9250 clone; register compatible, accepted with a warning |
| Values frozen | the module held in reset by a shared 3V3 rail sagging under the motor |
| `|a|` far from 1.000 g | sensor not at rest, wrong full-scale assumption, or a bad module |
| Angles jump by 90° | sensor axis convention not respected — re-mount so +Z is up the spine |
| Neutral capture rejected | you moved; also check for a vibrating table or motor still running |
| Gyro bias keeps drifting | temperature: allow 1–2 min warm-up before `c` |

## 10. Pass / fail validation criteria

**PASS** when:

- [ ] `WHO_AM_I` reads `0x68` (or a documented clone value) at 0x68 or 0x69
- [ ] register configuration read-back shows the device awake
- [ ] all six axes change plausibly when the board is tilted/turned
- [ ] |a| reads 0.95–1.05 g at rest
- [ ] pitch/roll respond correctly to tilt, without jumps
- [ ] `c` produces bias values stable to ±0.5 °/s across two runs
- [ ] `n` captures a baseline and live deviation returns to ±1° in that posture
- [ ] no I2C errors across a 60 s run

**FAIL** if the device is not detected, values are frozen/implausible, or the
baseline cannot be reproduced.

### Known limitation

One IMU measures its own orientation, not spinal curvature. Forward head posture
with an unchanged upper back angle, or slouching driven by the lumbar spine with
the strap rotating, cannot be distinguished reliably. The device detects change
relative to a calibrated reference, not "correct anatomy".

*Status: compile-validated only. Fill in the physical result on the bench.*
