# Test 07 — Integrated hardware validation

## 1. Purpose

Prove that the four subsystems work **together** on one harness before anything
is sewn into the garment: IMU + haptic driver + battery sense + button, sharing
one loop, one ground, and one supply.

This sketch is **not** the application. It has no NVS, no display, no power
management and no long-term statistics — only "do the parts coexist and does a
threshold breach produce a pulse?".

Unlike tests 01–06 it deliberately reuses the **production modules** from
`src/esp/main/` (sensor, actuator, power, controls, posture). A bug found here is
a bug in the shipped code, not in a test-only reimplementation.

## 2. Required components

Everything from tests 02–06:

| Item | Notes |
|---|---|
| ESP32 DevKit | |
| MPU6050 | on 3V3, SDA 21 / SCL 22 |
| Vibration motor + MOSFET stage | gate on GPIO25, 100 Ω + 10 kΩ, flyback diode |
| Divider 100 kΩ / 100 kΩ + 100 nF | tap to GPIO34 |
| Push button | GPIO27 to GND |
| Battery + TP4056 + LM2577 | see the master README for the power path |

## 3. Wiring connections

The sum of tests 02–06 on one breadboard, with a **single common ground**.

```
                       ESP32 DevKit
        +--------------------------------------------------+
        |  3V3 ---- MPU6050 VCC      GPIO21 ---- MPU6050 SDA
        |  GND ---- MPU6050 GND      GPIO22 ---- MPU6050 SCL
        |                                                  |
        |  GPIO25 --[100R]-- MOSFET G   (motor low-side)    |
        |  GPIO34 --------- divider tap (100k/100k)         |
        |  GPIO27 --------- button ----- GND                |
        +--------------------------------------------------+
             |                |                    |
            5V/VIN            GND                 GND
             |                |                    |
        LM2577 OUT+ ----------+--------------------+
             |
        LM2577 IN+ ---- TP4056 OUT+ ---- BATT+
```

## 4. GPIO assignments

| Function | GPIO | Note |
|---|---|---|
| I2C SDA / SCL | 21 / 22 | 400 kHz |
| Motor gate | 25 | PWM 2 kHz, 10-bit |
| Battery ADC | 34 | ADC1_CH6, input only |
| Power button | 27 | internal pull-up, active low |
| Status LED | 2 | on-board LED |

## 5. Required libraries

None beyond the ESP32 core (`Wire`, `SPI` not needed here). The production
modules are compiled from source.

## 6. Arduino IDE setup

```bash
bash src/esp/tools/build_all.sh
arduino-cli upload -p COMx --fqbn esp32:esp32:esp32 .build/integrated_hardware_test
```

Budget check before you start: ESP32 ~120 mA average (240 mA peaks), motor
~80 mA, IMU ~4 mA, display ~20 mA. The LM2577 must supply ~5 V at 400 mA from a
3.7 V cell — well within its capability, but verify the 5 V rail with a scope
while the motor fires.

## 7. Upload instructions

1. Wire everything, double-check the divider (GPIO34 must never see > 3.1 V).
2. Upload and open the serial monitor at 115200.
3. On boot the sketch runs the component init log, calibrates the gyro, and
   captures a neutral baseline (hold still, upright).
4. Slouch past the threshold (`POSTURE_ENTER_THRESHOLD_DEG`, 12° by default) and
   hold it: after 2.5 s you must get a double pulse.
5. Press `c` to recapture the baseline after refitting.

## 8. Expected Serial Monitor output

```
Posture threshold: 12.0 deg (exit 8.0), cooldown 8000 ms

-- component init --
Vibration motor : PWM ready
Battery monitor : 4.02 V (85%) OK
Power button    : pin 27 idle
MPU6050         : ok at 0x68 (WHO_AM_I 0x68)
  accel at rest : 0.998 g (plausible)
  gyro at rest  : quiet
  gyro bias     : calibrated

Hold the neutral upright posture, capturing baseline...
Baseline: pitch 0.42 deg, roll -0.31 deg (threshold 12.0 deg)

TEST 07 RESULT: integration up. ...
[   5000] OK        a=(+0.01,-0.00,+1.00)g g=(+0.2,-0.1,+0.3)dps p= +0.43 r= -0.29 dev= 0.02 GOOD    | 4.02V  85% OK | btn=up
[   9000] OK        a=(+0.21,-0.02,+0.98)g g=(+0.3,-0.1,+0.2)dps p=+12.10 r= -0.35 dev=11.68 WARNING | 4.02V  85% OK | btn=up
[  11500] OK        a=(+0.30,-0.02,+0.95)g g=(+0.2,-0.1,+0.3)dps p=+17.52 r= -0.40 dev=17.10 POOR    | 4.02V  85% OK | btn=up
[TRIGGER] deviation 17.1 deg (pitch +17.1, roll -0.1) after 2510 ms
```

Fault case:

```
[FAULT] MPU6050 lost: NACK address (device missing) (errors 42) - retrying
```

## 9. Troubleshooting

| Symptom | Cause / fix |
|---|---|
| Motor fires but the IMU drops to FAULT | supply sag / ground bounce — separate the motor supply, add 100 µF |
| Baseline capture refused | device moving, or gyro not calibrated (wait 1 s, retry) |
| Never triggers | deviation stays small: wrong mounting axis, or the baseline was captured while already slouched |
| Triggers constantly | threshold too small for the strap looseness, or the sensor is rotating on the body |
| Battery reads FAULT only here | the motor shares the ADC rail — check the divider tap is not near the motor ground |
| Button toggles twice | switch bounce — add 100 nF and/or raise `BUTTON_DEBOUNCE_MS` |
| Random resets | brownout: the LM2577 cannot hold 5 V during motor start; add bulk capacitance |
| All readings fine but no vibration | MOSFET stage from test 03 failed — re-run test 03 |

## 10. Pass / fail validation criteria

**PASS** when:

- [ ] all four subsystems initialise without a fault line at boot
- [ ] the IMU reports a plausible |a| ≈ 1.00 g and quiet gyro at rest
- [ ] the baseline capture succeeds and deviation returns to within ±1°
- [ ] a slouch past the threshold, held for the persistence window, produces
      exactly one double pulse
- [ ] a second slouch inside the cooldown window produces **no** pulse
- [ ] recovering below the exit threshold and slouching again after the cooldown
      produces a new pulse
- [ ] battery voltage agrees with a multimeter (±0.05 V)
- [ ] short press prints status; long press toggles logical power
- [ ] 10 minutes of motor activity causes no reset, no I2C error burst, and no
      visible heap growth

**FAIL** if any subsystem faults out, vibration desynchronises from the IMU, or
the loop stalls (report rate drops below 4 Hz).

*Status: compile-validated only. Fill in the physical result on the bench.*
