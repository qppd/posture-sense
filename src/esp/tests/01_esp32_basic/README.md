# Test 01 — ESP32 basic bring-up

## 1. Purpose

Prove that the board, the USB serial link and a GPIO output work before any
sensor is wired. If this test fails, nothing else can pass, so it is the first
step of the bench sequence.

What it verifies:

- the ESP32 boots and the reset cause is readable
- the serial monitor works at **115200 baud**
- chip / flash / heap values are sane
- a GPIO can drive an output (on-board LED on GPIO2 on most DevKit boards)
- the non-blocking `millis()` task pattern used by every other sketch runs
  without blocking the loop

## 2. Required components

| Item | Notes |
|---|---|
| ESP32 DevKit (ESP32-WROOM-32) | any ESP32 DevKit variant works |
| USB cable | data cable, not charge-only |
| Optional: LED + 330 Ω | only if the board has no on-board LED on GPIO2 |

No sensor, motor or battery is needed for this test.

## 3. Wiring connections

| Signal | ESP32 pin | Notes |
|---|---|---|
| Status LED | GPIO2 | on-board LED on most DevKit clones; optional external LED + 330 Ω to GND |
| USB | micro-USB / USB-C | power + serial |

Optional external LED: `GPIO2 → 330 Ω → LED anode`, `LED cathode → GND`.

## 4. GPIO assignments

| Function | GPIO | Constraint |
|---|---|---|
| Status LED | 2 | output; also a strapping pin, harmless for an LED |
| UART0 TX / RX | 1 / 3 | reserved for USB serial, never reused |

## 5. Required libraries

None beyond the ESP32 Arduino core.

## 6. Arduino IDE setup

1. Install **Arduino IDE 2.x**.
2. Board manager URL (Preferences → Additional boards manager URLs):
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
3. Boards Manager → install **esp32 by Espressif Systems** (2.0.x or 3.x — this
   project supports both).
4. Select **Tools → Board → ESP32 Arduino → ESP32 Dev Module**.
5. Tools → Port → your COM port. Tools → Upload Speed → 921600 (drop to 115200
   if uploads fail).

### Opening this sketch

The folder is named `01_esp32_basic` but the sketch is `esp32_basic.ino`.
Arduino requires the folder name to match the sketch name, so open it one of
two ways:

- **Recommended:** run the compile helper and upload from the build folder:
  ```bash
  bash src/esp/tools/build_all.sh
  arduino-cli upload -p COMx --fqbn esp32:esp32:esp32 .build/esp32_basic
  ```
- Or copy `esp32_basic.ino` into a folder named `esp32_basic` and open that.

## 7. Upload instructions

1. Plug in the board, select the port.
2. Upload.
3. If the upload stalls at `Connecting...`, hold **BOOT (GPIO0)** while the
   upload starts and release after `Writing at 0x...`.
4. Open the Serial Monitor at **115200 baud**, line ending "Newline".

## 8. Expected Serial Monitor output

```
======================================================
  Smart Wearable Posture Corrector
  Firmware : 1.0.0
  Sketch   : 01_esp32_basic
  Built    : ...
======================================================
Chip      : ESP32-D0WD-V3
Cores     : 2
Revision  : 3
CPU clock : 240 MHz
Flash     : 4096 KB
Free heap : 3xxxxx bytes
SDK       : v4.4.7
...
Driving GPIO2 high/low 3 times...
GPIO output test complete - the LED must have blinked 3 times.

======================================================
  TEST 01 RESULT: ESP32 initialised successfully.
  Serial 115200 8N1 | GPIO output verified | task loop running
======================================================
[  1000] heartbeat=1 uptime=1s freeHeap=3xxxxx
[  2000] heartbeat=2 uptime=2s freeHeap=3xxxxx
```

## 9. Troubleshooting

| Symptom | Cause / fix |
|---|---|
| No output at all | wrong COM port, charge-only USB cable, or missing CP210x/CH340 driver |
| Garbage characters | wrong baud rate (must be 115200), or a board powered from a noisy 5 V rail |
| `Failed to connect to ESP32` | hold BOOT during connect; lower upload speed to 115200 |
| LED never blinks | board has no LED on GPIO2 — wire an external LED + 330 Ω and confirm polarity |
| Boot loop after flashing | the board browns out: power from USB and check the 5 V path |
| `Sketch is too big` | wrong board selected (Flash size 4 MB, partition scheme Default) |

## 10. Pass / fail validation criteria

**PASS** when all of the following are true:

- [ ] serial output appears at 115200 baud with a readable banner
- [ ] chip model, revision, flash size and heap are reported
- [ ] reset reason is reported (power-on reset on a fresh plug-in)
- [ ] the LED blinks 3 times at boot and continues at 2 Hz
- [ ] the heartbeat line increments once per second
- [ ] `s` / `p` / `b` commands respond while the LED keeps blinking

**FAIL** if the board does not enumerate, output is unreadable, or the GPIO does
not toggle.

*Status: compile-validated only. Physical result must be filled in on the bench —
see the validation checklist in `src/esp/README.md`.*
