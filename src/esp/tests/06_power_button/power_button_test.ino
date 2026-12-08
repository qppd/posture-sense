/**
 * ============================================================================
 *  TEST 06 - Power button, debouncing and power-state logic
 * ----------------------------------------------------------------------------
 *  Hardware assumed: a momentary push button between GPIO27 and GND, with the
 *  ESP32 internal pull-up enabled (idle HIGH, pressed LOW). An optional 100 nF
 *  from the pin to GND adds hardware debounce; this sketch debounces in
 *  software as well because a worn tactile switch bounces for 1-10 ms.
 *
 *  IMPORTANT - WHAT THIS BUTTON DOES NOT DO:
 *    Nothing here disconnects the battery. The ESP32 keeps running and the
 *    LM2577 keeps boosting while "powered off". That is a *logical* state.
 *
 *  REAL POWER SWITCHING (hardware change, documented for step 8 of the build):
 *    Soft-latch high-side switch:
 *        BATT+ --[ P-MOSFET Q1 (AO3401, source=BATT+, drain=load) ]--> LM2577 IN
 *        Q1 gate --[100k]-- BATT+          (keeps Q1 off by default)
 *        Q1 gate ---- collector of NPN Q2 (emitter to GND)
 *        Q2 base ---[10k]--- POWER_HOLD GPIO (active high keeps the device on)
 *        Button: BATT+ --[button]--[10k]-- Q2 base   (pressing shorts the gate
 *                low through the button/diode path and starts the device)
 *      Firmware asserts POWER_HOLD as the first instruction in setup() and
 *      releases it on long press -> the device actually powers down.
 *    Alternatives: a load-switch IC with an enable pin, or ESP32 deep sleep
 *    (~10-20 uA) with the boost converter's EN pin driven low.
 *    In every case the TP4056 charging path must stay independent of the switch.
 * ============================================================================
 */

#include <Arduino.h>
#include "../../common/config.h"
#include "../../common/pin_config.h"
#include "../../common/serial_utils.h"

static const char* kSketchName = "06_power_button";

static uint32_t g_lastScanMs = 0;
static uint32_t g_lastEventMs = 0;
static bool g_logicalPower = true;
static uint8_t g_shortPresses = 0;
static uint8_t g_longPresses = 0;
static uint32_t g_bouncesRejected = 0;

// ---- debounce state --------------------------------------------------------
static bool g_rawPressed = false;
static bool g_stablePressed = false;
static bool g_lastRawPressed = false;
static uint32_t g_lastRawChangeMs = 0;
static uint32_t g_pressStartedMs = 0;
static bool g_longPressConsumed = false;

bool readRawPressed() {
#if POWER_BUTTON_ACTIVE_LOW
  return digitalRead(PIN_POWER_BUTTON) == LOW;
#else
  return digitalRead(PIN_POWER_BUTTON) == HIGH;
#endif
}

void printWiring() {
  Serial.println();
  Serial.println(F("-- wiring --"));
  Serial.printf("Button: GPIO%d <-> GND (momentary, normally open)\n", PIN_POWER_BUTTON);
  Serial.println(F("Internal pull-up is enabled by firmware; no external resistor needed."));
  Serial.println(F("Optional 100 nF across the button for hardware debounce."));
  Serial.println(F("The button does NOT disconnect the battery - see the header comment."));
}

void printHelp() {
  Serial.println();
  Serial.println(F("Commands:"));
  Serial.println(F("  h  help             s  state summary"));
  Serial.println(F("  p  power path notes"));
}

void printPowerPathNotes() {
  Serial.println();
  Serial.println(F("-- how to get real power switching --"));
  Serial.println(F("1. Add a P-MOSFET high-side switch in the BATT+ lead (AO3401/IRF4905)."));
  Serial.println(F("2. Gate held high by 100k (device off), pulled low by an NPN that a"));
  Serial.println(F("   POWER_HOLD GPIO turns on; the button also pulls the gate low."));
  Serial.println(F("3. setup(): drive POWER_HOLD high immediately, before anything else."));
  Serial.println(F("4. Long press: haptics off -> display off -> release POWER_HOLD."));
  Serial.println(F("5. Keep the TP4056 charging path outside the switch so charging"));
  Serial.println(F("   still works while the device is off."));
  Serial.println(F("Cheaper alternative: deep sleep + boost converter EN pin low."));
}

void printStateSummary() {
  Serial.println();
  Serial.println(F("-- state --"));
  Serial.printf("Logical power   : %s\n", g_logicalPower ? "ON" : "OFF");
  Serial.printf("Raw pin         : %s\n", g_rawPressed ? "PRESSED" : "released");
  Serial.printf("Debounced state : %s\n", g_stablePressed ? "PRESSED" : "released");
  Serial.printf("Hold time       : %lu ms\n",
                g_stablePressed ? (unsigned long)(millis() - g_pressStartedMs) : 0UL);
  Serial.printf("Short presses   : %u\n", g_shortPresses);
  Serial.printf("Long presses    : %u\n", g_longPresses);
  Serial.printf("Bounces rejected: %lu\n", (unsigned long)g_bouncesRejected);
  Serial.printf("Thresholds      : debounce %d ms, short >= %d ms, long >= %d ms\n",
                BUTTON_DEBOUNCE_MS, BUTTON_SHORT_PRESS_MIN_MS, BUTTON_LONG_PRESS_MS);
}

void setup() {
  Serial.begin(SERIAL_BAUD_RATE);
  delay(SERIAL_SETTLE_DELAY_MS);

  serialPrintBanner(kSketchName);
  printWiring();

#if POWER_BUTTON_ACTIVE_LOW
  pinMode(PIN_POWER_BUTTON, INPUT_PULLUP);
#else
  pinMode(PIN_POWER_BUTTON, INPUT_PULLDOWN);
#endif

  g_rawPressed = readRawPressed();
  g_lastRawPressed = g_rawPressed;
  g_stablePressed = g_rawPressed;
  g_lastRawChangeMs = millis();

  Serial.println();
  Serial.println(F("TEST 06 RESULT: button pin configured, watch the press/release log."));
  Serial.println(F("Press: short press = status, long press (2 s) = toggle logical power."));
  printHelp();
}

void loop() {
  const uint32_t now = millis();

  if (now - g_lastScanMs >= BUTTON_SCAN_INTERVAL_MS) {
    g_lastScanMs = now;

    g_rawPressed = readRawPressed();

    if (g_rawPressed != g_lastRawPressed) {
      g_lastRawPressed = g_rawPressed;
      g_lastRawChangeMs = now;
    }

    if (g_rawPressed != g_stablePressed && (now - g_lastRawChangeMs) >= BUTTON_DEBOUNCE_MS) {
      g_stablePressed = g_rawPressed;
      g_lastRawChangeMs = now;

      if (g_rawPressed) {
        g_pressStartedMs = now;
        g_longPressConsumed = false;
        Serial.printf("[%6lu] PRESS   (raw edge accepted after debounce)\n",
                      (unsigned long)now);
      } else {
        const uint32_t held = now - g_pressStartedMs;
        Serial.printf("[%6lu] RELEASE (held %lu ms)\n", (unsigned long)now,
                      (unsigned long)held);

        if (!g_longPressConsumed) {
          if (held >= BUTTON_SHORT_PRESS_MIN_MS) {
            g_shortPresses++;
            g_lastEventMs = now;
            Serial.printf("          -> SHORT_PRESS #%u: posture status\n", g_shortPresses);
            Serial.printf("          -> posture: %s\n",
                          g_logicalPower ? "GOOD (simulated)" : "device is OFF");
          } else {
            g_bouncesRejected++;
            Serial.printf("          -> ignored (shorter than %d ms)\n",
                          BUTTON_SHORT_PRESS_MIN_MS);
          }
        }
      }
    }

    // Long press fires while the button is still held.
    if (g_stablePressed && !g_longPressConsumed &&
        (now - g_pressStartedMs) >= BUTTON_LONG_PRESS_MS) {
      g_longPressConsumed = true;
      g_longPresses++;
      g_lastEventMs = now;
      g_logicalPower = !g_logicalPower;

      Serial.printf("[%6lu] LONG_PRESS #%u (held %lu ms) -> logical power %s\n",
                    (unsigned long)now, g_longPresses,
                    (unsigned long)(now - g_pressStartedMs),
                    g_logicalPower ? "ON" : "OFF");
      if (!g_logicalPower) {
        Serial.println(F("          sensing, haptics and display would stop here."));
        Serial.println(F("          the cell is STILL connected (see 'p')."));
      } else {
        Serial.println(F("          sensing resumed, baseline would be reloaded."));
      }
    }
  }

  // 5 s liveness line proves the loop is never blocked by the button logic.
  static uint32_t lastAliveMs = 0;
  if (now - lastAliveMs >= 5000) {
    lastAliveMs = now;
    Serial.printf("-- alive: power=%s short=%u long=%u uptime=%lus --\n",
                  g_logicalPower ? "ON" : "OFF", g_shortPresses, g_longPresses,
                  (unsigned long)(now / 1000));
  }

  while (Serial.available() > 0) {
    const char c = (char)Serial.read();
    switch (c) {
      case 'h': printHelp(); break;
      case 's': printStateSummary(); break;
      case 'p': printPowerPathNotes(); break;
      case '\r': case '\n': break;
      default: Serial.printf("Unknown command '%c'.\n", c); break;
    }
  }
}
