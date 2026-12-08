# Test 04 — Battery voltage monitoring

## 1. Purpose

Verify the battery sensing chain end to end: divider → ADC → volts → state of
charge → low-battery warning, and prove the measurement is **safe** for the
ESP32 ADC.

## 2. Required components

| Item | Notes |
|---|---|
| ESP32 DevKit | ADC1 on GPIO34 |
| 100 kΩ resistor ×2 | 1 % preferred; R1 battery side, R2 ground side |
| 100 nF ceramic capacitor | from the divider tap to GND |
| Li-ion cell 3.7 V 5000 mAh | or a bench supply set to 3.0–4.2 V |
| TP4056 module | charging only (see the warning below) |
| Multimeter | required for calibration |

### What the TP4056 and LM2577 are — and are not

- **TP4056** is a **linear Li-ion charger** (CC/CV, 4.2 V termination). It is not
  a regulator. Do not power the ESP32 from its `OUT+/OUT-` pins expecting a
  stable 3.3 V or 5 V.
- **LM2577** is a **step-up (boost) DC-DC converter**. It is not a charger and
  must never be used to charge the cell.
- The divider measures the **cell**, not the boost output.

## 3. Wiring connections

```
  BATT+ (3.0-4.2 V) ---[ R1 100k ]---+---[ R2 100k ]--- GND
                                     |
                                  [100 nF]
                                     |
                                     +------ GPIO34 (ADC1_CH6)

  Battery negative --------------------- GND (common with ESP32 GND)
```

| Connection | Detail |
|---|---|
| R1 | BATT+ to the ADC tap |
| R2 | ADC tap to GND |
| 100 nF | tap to GND — required, see the note below |
| GPIO34 | the tap |

### Why this divider is safe

- 4.20 V at the cell becomes **2.10 V** at the pin.
- The ESP32 ADC with the default 11 dB attenuation is usable up to about
  **3.1 V**. A divider ratio of 2.0 keeps a comfortable margin.
- GPIO34 is **input only** and on **ADC1**, which stays usable when WiFi is on
  (ADC2 is shared with the radio).
- Divider current is only ~21 µA at 4.2 V.
- **Never** connect the cell to a GPIO, and never exceed 3.3 V on any ADC pin.

### Accuracy note (read this before blaming the firmware)

With 100 kΩ/100 kΩ the source impedance seen by the ADC is 50 kΩ — high for the
ESP32 sample-and-hold. The 100 nF capacitor is what makes the reading stable. If
you still see more than ~0.05 V of noise, use 47 kΩ/47 kΩ (46 µA) or buffer the
tap with an op-amp (MCP6002). This is a documented limitation, not a bug.

## 4. GPIO assignments

| Function | GPIO | Constraint |
|---|---|---|
| Battery ADC | 34 | `PIN_BATTERY_ADC`, ADC1_CH6, input only |
| Divider ratio | — | 2.0 (`POWER_DIVIDER_RATIO`) |
| ADC samples | — | 16 averaged (`POWER_ADC_SAMPLES`) |

## 5. Required libraries

None — `analogRead`, `analogReadMilliVolts` and `analogReadResolution` are in the
ESP32 core. `analogReadMilliVolts()` applies the chip's eFuse calibration, which
is why it is used instead of `counts * 3.3 / 4095`.

## 6. Arduino IDE setup

ESP32 core installed, board **ESP32 Dev Module**, monitor 115200.

```bash
bash src/esp/tools/build_all.sh
arduino-cli upload -p COMx --fqbn esp32:esp32:esp32 .build/battery_voltage_test
```

## 7. Upload instructions

1. Wire the divider and the capacitor before applying power.
2. Upload, open the serial monitor.
3. Compare `reported` against a multimeter reading of BATT+ to GND.
4. Follow the on-screen calibration procedure if the error exceeds 0.03 V.

### ADC calibration procedure

1. Charge the cell, disconnect the charger, wait one minute (surface charge).
2. Measure BATT+ to GND with the multimeter.
3. Note the firmware's reported voltage at the same moment.
4. Compute `factor = multimeter_volts / reported_volts`.
5. Set `POWER_ADC_CALIBRATION_FACTOR` in `src/esp/common/power_config.h` to the
   current factor multiplied by that ratio, and re-flash.
6. Verify the error is below 0.03 V.

## 8. Expected Serial Monitor output

```
R1 = 100000 ohm (battery side), R2 = 100000 ohm (ground side)
Ratio          : 2.000  (battery volts per ADC volt)
4.20 V cell    -> 2.100 V at GPIO34
ADC input limit: 3100 mV -> max measurable 6.20 V
Divider current: 21.0 uA at 4.2 V
...
TEST 04 RESULT: first reading below must be within 0.1 V of a multimeter.
  time     raw   pin_mV   battery   %   status
[  1000] raw=1302 pin=1051 mV  -> 4.102 V   97%  OK
[  2000] raw=1301 pin=1050 mV  -> 4.098 V   96%  OK
[ 12000] raw=1104 pin= 891 mV  -> 3.478 V   12%  LOW - charge soon
!!! LOW BATTERY WARNING: 3.478 V (12%) - 1 warning(s) so far
```

Fault case:

```
[  3000] raw=   3 pin=   2 mV  -> 0.004 V  FAULT: outside 2.50-4.45 V
         Check: divider connected? GPIO34 correct? 100 nF fitted?
```

## 9. Troubleshooting

| Symptom | Cause / fix |
|---|---|
| Always 0.00 V | R1/R2 swapped or open, wrong pin, or measuring after the switch while off |
| Always ~2× the real value | ratio setting wrong for your resistors |
| Reading clipped near 3.10 V | ratio too low — R1 too small; recalculate for < 3.1 V at 4.2 V |
| Noisy by ±0.2 V | missing 100 nF, long unshielded wires, or motor sharing the rail |
| Reading rises while charging | expected: the TP4056 holds the cell at 4.2 V; percentage will read high |
| Percentage jumps | normal near the flat part of the Li-ion curve (3.7–3.9 V) |
| GPIO34 reads 0 all the time | GPIO34 is input-only — make sure nothing drives it |
| `FAULT` at 4.3 V | plausible-window limit; raise `BATTERY_PLAUSIBLE_MAX_V` only if you really use a 4.35 V chemistry |

## 10. Pass / fail validation criteria

**PASS** when:

- [ ] reported voltage is within ±0.05 V of a multimeter (after calibration)
- [ ] raw counts change smoothly, without dropouts, over a full discharge
- [ ] `4.20 V → 100 %` and `3.20 V → 0 %` on the configured curve
- [ ] the low warning fires once on crossing 3.50 V (edge triggered, not spam)
- [ ] CRITICAL is reported at/below 3.35 V
- [ ] pulling the divider makes the sketch report `FAULT` instead of a fake value
- [ ] no ADC pin exceeds 3.1 V at any cell voltage

**FAIL** if the reading is more than 0.1 V off after calibration, is stuck, or a
fault is reported as a valid value.

*Status: compile-validated only. Fill in the physical result on the bench.*
