# Test 03 — Vibration motor driver

## 1. Purpose

Verify the haptic actuator: MOSFET driver stage, PWM intensity, timed pulses and
multi-pulse patterns, all **without blocking the loop**.

This matters because the main firmware triggers vibration from the same loop
that samples the IMU. If the motor code used `delay()`, posture sampling would
stall exactly when the device is telling the user to sit up.

## 2. Required components

| Item | Notes |
|---|---|
| ESP32 DevKit | 3.3 V logic |
| Coin / pancake vibration motor | typical 3 V, 60–100 mA |
| N-channel MOSFET | logic level, e.g. AO3400A, 2N7002, IRLML2502 |
| 100 Ω resistor | gate series resistor |
| 10 kΩ resistor | gate pull-down |
| 1N4148 or SS14 diode | flyback across the motor |
| Breadboard + wires | |

A **GPIO must never drive the motor directly**: the ESP32 pin is rated around
12 mA continuous (40 mA absolute maximum) while the motor needs 60–100 mA, and
the inductive kickback would destroy the pin.

## 3. Wiring connections

```
        +3V3
          |
      [ motor ]              (motor "+" to +3V3)
          |
          +------|>|------+   flyback diode, cathode (band) to +3V3
          |               |
          |               |
          D               |
     +----|  MOSFET       |
     |    S               |
     |    |               |
GPIO25 --[100R]-- G       |
          |               |
        [10k]             |
          |               |
         GND ------------ GND
```

| Connection | Detail |
|---|---|
| GPIO25 → gate | through 100 Ω |
| gate → GND | 10 kΩ pull-down (motor stays off during boot) |
| source → GND | common ground with the ESP32 |
| drain → motor (−) | low-side switch |
| motor (+) → +3V3 | from the DevKit 3V3 pin for bench testing |
| diode | across the motor, cathode to +3V3 |

> **Important:** with a low-side switch on the 3.3 V rail the motor sees 3.3 V.
> If your motor is a 5 V type, switch it on the **5 V rail** instead and use a
> MOSFET whose gate threshold is well below 3 V — with a common ground.
> In the final device the motor should be fed from the LM2577 5 V rail, not from
> the ESP32 regulator.

## 4. GPIO assignments

| Function | GPIO | Constraint |
|---|---|---|
| Motor gate | 25 | output-capable, not a strapping pin; `PIN_VIBRATION_MOTOR` |
| LEDC channel | 0 | only used by core 2.x (`VIBRATION_LEDC_CHANNEL`) |

## 5. Required libraries

None. `ledcSetup`/`ledcAttachPin` (core 2.x) and `ledcAttach` (core 3.x) are part
of the ESP32 core and are selected automatically at compile time.

## 6. Arduino IDE setup

ESP32 core installed, board **ESP32 Dev Module**, monitor 115200. Upload through
the helper because the folder name differs from the sketch name:

```bash
bash src/esp/tools/build_all.sh
arduino-cli upload -p COMx --fqbn esp32:esp32:esp32 .build/vibration_test
```

## 7. Upload instructions

1. Build the driver stage **before** connecting the motor.
2. Upload and open the serial monitor.
3. The boot self-test runs ON/OFF/ON (300 ms each) — the motor must buzz twice.
4. Use the commands below to exercise the rest.

| Command | Action |
|---|---|
| `1` … `6` | single, double, triple, long, pulse-train, repeat ×3 |
| `+` / `-` | intensity ±10 % |
| `i` | intensity sweep 20 → 100 % (400 ms per step) |
| `o` | hold ON for 1 s at full intensity |
| `x` | stop |
| `a` | toggle the auto demo |
| `h` | help + wiring |

## 8. Expected Serial Monitor output

```
GPIO25 -> 100R -> MOSFET gate (AO3400 / 2N7002)
...
LEDC (core 3.x, pin based) attached: yes
Motor self test: ON 300 ms, OFF 300 ms, ON 300 ms...
TEST 03 RESULT: motor driver exercised. ...
[  1500] pattern 'single' start (1 step(s), 100% intensity)
[  1900] motor off (pattern complete)
[  2000] loop alive | playing=no cycles=1 heap=3xxxxx
[  3000] pattern 'double' start (2 step(s), 100% intensity)
[  1000] loop alive | playing=yes cycles=1 heap=3xxxxx     <-- loop never stalls
```

The heartbeat must keep printing **once per second while a pattern plays**. That
is the proof the player is non-blocking.

## 9. Troubleshooting

| Symptom | Cause / fix |
|---|---|
| Motor never buzzes | MOSFET pinout wrong (G/D/S), gate not driven, or no common ground |
| Motor runs continuously at boot | missing 10 kΩ gate pull-down, or GPIO25 held high by another sketch |
| Weak buzz | motor on 3.3 V while rated 5 V, or PWM duty low — try `+` |
| Clicking only | PWM frequency too low for the coin motor; the default is 2 kHz |
| Motor twitches when the IMU is read | supply sag — add 100 µF across the motor's supply and a separate 100 nF at the IMU |
| ESP32 resets when the motor starts | inductive kickback: flyback diode missing or reversed |
| Pattern never finishes | `VIBRATION_MAX_CONTINUOUS_MS` safety cap fired (3 s) — expected behaviour |
| Intensity has no effect | you are on the `o` command (fixed full power) rather than a pattern |

## 10. Pass / fail validation criteria

**PASS** when:

- [ ] the boot ON/OFF/ON sequence is clearly felt
- [ ] all six patterns are distinguishable by feel
- [ ] intensity changes are perceptible at 20 %, 50 %, 100 %
- [ ] the heartbeat keeps printing at 1 Hz during every pattern (non-blocking)
- [ ] the motor is completely silent when idle
- [ ] no ESP32 reset or I2C dropout occurs during 20 consecutive patterns

**FAIL** if the motor is silent, always on, or the loop stalls/resets.

*Status: compile-validated only. Fill in the physical result on the bench.*
