# Test 06 — Power button, debouncing and power-state logic

## 1. Purpose

Validate button reading, debouncing, short/long press detection and the logical
power state machine — and, just as important, document what a GPIO button
**cannot** do: disconnect the battery.

## 2. Required components

| Item | Notes |
|---|---|
| ESP32 DevKit | |
| Momentary push button | normally open, tactile or panel mount |
| 100 nF capacitor (optional) | hardware debounce across the button |
| Wires | |

No external pull-up resistor is needed: the ESP32 internal pull-up is enabled.

## 3. Wiring connections

```
GPIO27 ----+----[ button ]---- GND
           |
        [100 nF]  (optional, across the button)
           |
          GND
```

| Connection | Detail |
|---|---|
| Button terminal 1 | GPIO27 |
| Button terminal 2 | GND |
| Idle level | HIGH (internal pull-up) |
| Pressed level | LOW |

## 4. GPIO assignments

| Function | GPIO | Constraint |
|---|---|---|
| Power button | 27 | `PIN_POWER_BUTTON`, `INPUT_PULLUP`, active low |
| Debounce | — | 30 ms (`BUTTON_DEBOUNCE_MS`) |
| Short press | — | ≥ 50 ms (`BUTTON_SHORT_PRESS_MIN_MS`) |
| Long press | — | ≥ 2000 ms (`BUTTON_LONG_PRESS_MS`) |

GPIO27 is chosen because it is output-capable, is not a strapping pin, and is not
an ADC2 pin (which would conflict with WiFi later).

## 5. Required libraries

None.

## 6. Arduino IDE setup

ESP32 core installed, board **ESP32 Dev Module**, monitor 115200.

```bash
bash src/esp/tools/build_all.sh
arduino-cli upload -p COMx --fqbn esp32:esp32:esp32 .build/power_button_test
```

## 7. Upload instructions

1. Wire the button, upload, open the serial monitor.
2. Tap the button: expect `SHORT_PRESS`.
3. Hold for more than 2 s: expect `LONG_PRESS` **while still holding**, then
   `RELEASED` on let-go.
4. Press `s` for a state summary, `p` for the real power-switching notes.

## 8. Expected Serial Monitor output

```
-- wiring --
Button: GPIO27 <-> GND (momentary, normally open)
Internal pull-up is enabled by firmware; no external resistor needed.
...
TEST 06 RESULT: button pin configured, watch the press/release log.
[  3210] PRESS   (raw edge accepted after debounce)
[  3402] RELEASE (held 192 ms)
          -> SHORT_PRESS #1: posture status
          -> posture: GOOD (simulated)
[  5100] PRESS   (raw edge accepted after debounce)
[  7142] LONG_PRESS #1 (held 2042 ms) -> logical power OFF
          sensing, haptics and display would stop here.
          the cell is STILL connected (see 'p').
[  7600] RELEASE (held 2500 ms)
-- alive: power=OFF short=1 long=1 uptime=7s --
```

## 9. Troubleshooting

| Symptom | Cause / fix |
|---|---|
| Always reports PRESSED | button wired to 3V3 instead of GND, or a shorted switch |
| Never reports PRESSED | button on the wrong pin, or `POWER_BUTTON_ACTIVE_LOW` not 1 |
| Multiple events per press | bouncing switch: add the 100 nF capacitor, increase `BUTTON_DEBOUNCE_MS` |
| Long press never fires | release before 2 s, or the loop is blocked by a `delay()` elsewhere |
| Device resets when pressed | the button is wired to EN/GPIO0 instead of GPIO27 |
| Events during power-off | expected: the MCU keeps running, only the logic state changes |

## 10. Pass / fail validation criteria

**PASS** when:

- [ ] a single press produces exactly one `SHORT_PRESS`
- [ ] holding ≥ 2 s produces exactly one `LONG_PRESS`, before release
- [ ] one physical press never produces two events
- [ ] a press shorter than 50 ms is ignored
- [ ] the logical power state toggles on long press and the "alive" line continues
- [ ] `heldMillis()` reports a plausible duration (±50 ms of a stopwatch)

**FAIL** if presses are missed, doubled, or the long press fires on release only.

## What a GPIO button does NOT do (important)

**It does not disconnect the battery.** While "off", the ESP32 still draws tens
of mA and the LM2577 still boosts. On a 5000 mAh cell that is days, not months.

To get real power switching you need a hardware change:

1. **Soft-latch high-side switch.** A P-MOSFET (AO3401 / IRF4905) in the BATT+
   lead; gate held high through 100 kΩ (off by default); pulled low by an NPN
   transistor controlled by a `POWER_HOLD` GPIO; the button also pulls the gate
   low so pressing it starts the device. Firmware asserts `POWER_HOLD` first
   thing in `setup()` and releases it on long press.
2. **Load-switch IC** with an enable pin, same idea with fewer parts.
3. **Deep sleep** (~10–20 µA) with the boost converter's `EN` pin driven low —
   the usual wearable compromise, since the cell stays connected but almost
   nothing is drawn.

In every case the **TP4056 charging path must stay independent of the switch**, so
the device can charge while off.

*Status: compile-validated only. Fill in the physical result on the bench.*
