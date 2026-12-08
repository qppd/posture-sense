# Test 05 — 7-segment battery display

## 1. Purpose

Drive the 7-segment module from the ESP32 and show the battery voltage on it —
**after identifying which of four very different modules you actually have**.

Not all "7-segment battery displays" are programmable. A dedicated battery
voltage meter contains its own measurement circuit, has two wires and cannot be
driven by firmware at all. Writing GPIO code for it would be wasted work and
connecting it to GPIOs would be a wiring error.

## 2. Required components

| Item | Notes |
|---|---|
| ESP32 DevKit | |
| One 7-segment module | type A / B / C / D — see below |
| 4 wires (B), 5 wires (C), 12+ wires and driver transistors (D) | |
| Battery divider from test 04 | needed to show a real voltage |

### Module identification — do this first

| Type | Pins | What it is | Firmware |
|---|---|---|---|
| **A** Dedicated battery voltage meter | 2 (red +, black −) | self-contained voltmeter, usually 2.5–30 V range | **none** — wire across the cell |
| **B** TM1637 module | 4: VCC, GND, CLK, DIO | 4-digit display with driver chip | supported (recommended) |
| **C** MAX7219 / MAX7221 | 5: VCC, GND, DIN, CS, CLK | SPI display driver, up to 8 digits | supported |
| **D** Bare 7-segment | 8 segment pins + 1 common per digit | raw LEDs, needs resistors and digit transistors | supported |

If the module shows a voltage the moment you connect it to a battery and has no
CLK/DIN pins, it is **type A**.

## 3. Wiring connections

### Type A — dedicated meter (no firmware)

```
BATT+ ────────── meter + (red)
BATT- / GND ───── meter - (black)
```

Do not connect it to GPIOs. See the verification procedure in section 8.

### Type B — TM1637 (default build)

| Module pin | ESP32 |
|---|---|
| VCC | 3V3 |
| GND | GND |
| CLK | GPIO18 |
| DIO | GPIO19 |

### Type C — MAX7219

| Module pin | ESP32 |
|---|---|
| VCC | 5 V (module has its own regulator) |
| GND | GND |
| DIN | GPIO23 |
| CLK | GPIO18 |
| CS | GPIO5 |

### Type D — bare display (common cathode assumed)

| Segment | GPIO | | Digit | GPIO |
|---|---|---|---|---|
| a | 13 | | D1 | 4 |
| b | 14 | | D2 | 5 |
| c | 16 | | D3 | 26 |
| d | 17 | | D4 | 33 |
| e | 18 | | | |
| f | 19 | | | |
| g | 23 | | | |
| dp | 32 | | | |

Each segment needs a **220 Ω** series resistor. Each digit common goes to the
collector of an NPN transistor (2N3904) with a 1 kΩ base resistor; the emitter
to GND. Segment current is multiplexed: at any instant only one digit conducts.

## 4. GPIO assignments

| Option | Pins used |
|---|---|
| A | none |
| B | CLK 18, DIO 19 |
| C | DIN 23, CLK 18, CS 5 |
| D | 13, 14, 16, 17, 18, 19, 23, 32 (segments) + 4, 5, 26, 33 (digits) |

These options are **mutually exclusive**: selecting one means the others are not
wired, which is why the same pins can appear twice.

## 5. Required libraries

None. The TM1637 protocol is implemented directly (bit-banged, 5 µs edges) and
the MAX7219 uses `SPI.h` from the core. This avoids the abandonware `TM1637`
libraries and their pin/API differences.

## 6. Arduino IDE setup

Select the module type either by editing `SEG_DISPLAY_TYPE` at the top of the
sketch or by passing a define:

| Value | Type |
|---|---|
| `1` | TM1637 |
| `2` | MAX7219 |
| `3` | bare 7-segment |
| `4` | dedicated meter |

```bash
arduino-cli compile --fqbn esp32:esp32:esp32 \
  --build-property "compiler.cpp.extra_flags=-DSEG_DISPLAY_TYPE=1" \
  .build/seven_segment_test_tm1637
```

or simply `bash src/esp/tools/build_all.sh`, which builds all four variants.

## 7. Upload instructions

1. Wire the module for your type.
2. Upload the matching variant.
3. Open the serial monitor at 115200.
4. The self-test lights **all segments for 1 s**, then counts 0–9, then shows the
   battery voltage.

Commands: `v` voltage, `t` all segments, `c` count, `o` off, `+`/`-` brightness,
`d` identification guide.

## 8. Expected Serial Monitor output

Type B/C/D:

```
Module: TM1637 4-digit (type B)
VCC -> 3V3 | GND -> GND | CLK -> GPIO18 | DIO -> GPIO19
Self test: all segments 1 s, then 0-9 count, then voltage.
TEST 05 RESULT: display driven. ...
[  6000] 3.921 V (87%) OK
```

Type A (dedicated meter) — no GPIO activity:

```
This sketch was compiled for a DEDICATED BATTERY VOLTAGE METER.
That module measures the battery itself. It needs NO firmware.

-- wiring for a dedicated voltage meter --
Meter '+' (usually red) -> battery positive (after the TP4056 B+).
Meter '-' (usually black) -> battery negative (B-), common ground.
...
[  1000] firmware reads 3.918 V - the meter should show a matching value.
```

### Verification procedure for a type A module

1. Power the device from the charged cell.
2. Compare the meter reading with the firmware reading from test 04.
   They must agree within ~0.1 V; if not, the meter is not measuring the cell.
3. Disconnect the charger and watch the meter drop over hours — a meter that
   reads a constant 4.20 V while discharging is measuring its own supply, not
   the cell.
4. Measure the meter's own current draw (series multimeter) — usually 5–20 mA,
   which is a real drain on a 5000 mAh cell over days.
5. Decide: keep it permanently wired (accept the drain) or wire it after the
   power switch.

## 9. Troubleshooting

| Symptom | Cause / fix |
|---|---|
| Display completely dark | VCC/GND reversed; on 5 V-only modules 3.3 V is too low |
| All digits show the same value | DIO/CLK swapped (type B) |
| Ghosting / faint segments (type D) | missing blanking between digits, or base resistors absent |
| One segment dead | that segment's resistor or wire; swap segment pins to confirm |
| Wrong digits | font mismatch (common anode vs common cathode) — invert the masks |
| Garbage after motor fires | shared 5 V rail sagging; add 100 µF at the display |
| MAX7219 shows nothing | `CS` not toggling, or SPI pins not matching `SPI.begin()` |
| Type A meter reads 0 | meter range above the cell voltage, or reversed polarity |

## 10. Pass / fail validation criteria

**PASS** when:

- [ ] the module type is positively identified and documented
- [ ] type A: the meter tracks the test 04 reading within 0.1 V, verified
- [ ] type B/C/D: every segment lights in the all-segments test
- [ ] the displayed voltage matches test 04 within one display step
- [ ] `Lo` is shown at or below 3.50 V
- [ ] brightness control works (B and C)
- [ ] no flicker visible at arm's length (D: multiplexing is stable)

**FAIL** if any segment is dead, the value is wrong, or the module cannot be
identified at all — in that last case, photograph the silkscreen and request the
datasheet rather than guessing the wiring.

*Status: compile-validated only. Fill in the physical result on the bench.*
