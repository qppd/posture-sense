/**
 * ============================================================================
 *  TEST 05 - 7-segment battery display
 * ----------------------------------------------------------------------------
 *  FIRST STEP: identify the module you actually have. There are four very
 *  different things sold as a "7-segment battery display":
 *
 *   A) DEDICATED BATTERY VOLTAGE METER (2 wires, red/black, range typically
 *      2.5-30 V). It contains its own measurement circuit and needs NO firmware
 *      at all. Connecting it to the ESP32 is a mistake: it is wired directly
 *      across the battery (through its own divider) and shows the cell voltage
 *      continuously. If this is what you have, select SEG_TYPE_DEDICATED_METER
 *      and the sketch prints a verification procedure instead of driving pins.
 *
 *   B) TM1637 4-digit module (4 pins: VCC, GND, CLK, DIO). Has a driver chip,
 *      is dimmable, needs 2 GPIOs, uses the 4-bit "display" protocol. This is
 *      the recommended choice for the wearable.
 *
 *   C) MAX7219 / MAX7221 driver module (5 pins: VCC, GND, DIN, CS, CLK).
 *      SPI, up to 8 digits, uses 3 GPIOs.
 *
 *   D) BARE 7-segment display (no driver chip). One pin per segment plus one
 *      common pin per digit: at least 8 + 4 = 12 connections plus 8 resistors
 *      and 4 digit driver transistors. Only worth it if it is already built in.
 *
 *  A module with only two wires and a fixed "battery" symbol is type A and does
 *  NOT need (and cannot use) this firmware.
 *
 *  Change SEG_DISPLAY_TYPE below (or pass -DSEG_DISPLAY_TYPE=...) to match.
 * ============================================================================
 */

#include <Arduino.h>
#include <SPI.h>
#include "../../common/config.h"
#include "../../common/pin_config.h"
#include "../../common/power_config.h"
#include "../../common/serial_utils.h"

static const char* kSketchName = "05_seven_segment";

// ---------------------------------------------------------------------------
//  Module type selection
// ---------------------------------------------------------------------------
#define SEG_TYPE_DEDICATED_METER 4
#define SEG_TYPE_TM1637          1
#define SEG_TYPE_MAX7219         2
#define SEG_TYPE_BARE            3

#ifndef SEG_DISPLAY_TYPE
#define SEG_DISPLAY_TYPE SEG_TYPE_TM1637
#endif

// ---------------------------------------------------------------- shared ----
static const uint8_t kFont[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
static const uint8_t kFontDash = 0x40;
static const uint8_t kFontBlank = 0x00;
static const uint8_t kDot = 0x80;

enum DisplayMode : uint8_t { MODE_VOLTAGE = 0, MODE_COUNT, MODE_ALL_SEGMENTS, MODE_OFF };

static DisplayMode g_mode = MODE_VOLTAGE;
static uint32_t g_lastUpdateMs = 0;
static uint32_t g_modeStartMs = 0;
static uint8_t g_counter = 0;
static float g_volts = 0.0f;
static uint8_t g_brightness = 5;

// Frame buffer in font space: 4 digits, bit0=a .. bit6=g, bit7=dot.
static uint8_t g_frame[4] = {kFontBlank, kFontBlank, kFontBlank, kFontBlank};

// ---------------------------------------------------------------------------
//  Explicit prototypes. A sketch that is #included (this file is pulled in by
//  the wrapper generated in src/esp/tools/build_all.sh) does not get Arduino's
//  automatic prototype generation, so every function used before its own
//  definition must be declared here.
// ---------------------------------------------------------------------------
void displayBegin();
void displaySetBrightness(uint8_t level);
void displayFlush();
void displayService(uint32_t nowMs);
void printModuleWiring();
#if SEG_DISPLAY_TYPE == SEG_TYPE_MAX7219
void maxWrite(uint8_t reg, uint8_t data);
#endif

#if SEG_DISPLAY_TYPE == SEG_TYPE_TM1637

// ------------------------------------------------------------- TM1637 -------
static void tmDelay() { delayMicroseconds(5); }

static void tmStart() {
  digitalWrite(PIN_TM1637_DIO, LOW); tmDelay();
  digitalWrite(PIN_TM1637_CLK, LOW); tmDelay();
}

static void tmStop() {
  digitalWrite(PIN_TM1637_CLK, LOW); tmDelay();
  digitalWrite(PIN_TM1637_DIO, LOW); tmDelay();
  digitalWrite(PIN_TM1637_CLK, HIGH); tmDelay();
  digitalWrite(PIN_TM1637_DIO, HIGH); tmDelay();
}

static bool tmWriteByte(uint8_t value) {
  for (uint8_t i = 0; i < 8; i++) {
    digitalWrite(PIN_TM1637_CLK, LOW);
    digitalWrite(PIN_TM1637_DIO, (value & 0x01) ? HIGH : LOW);
    tmDelay();
    digitalWrite(PIN_TM1637_CLK, HIGH);
    tmDelay();
    value >>= 1;
  }
  digitalWrite(PIN_TM1637_CLK, LOW);
  pinMode(PIN_TM1637_DIO, INPUT_PULLUP);
  tmDelay();
  digitalWrite(PIN_TM1637_CLK, HIGH);
  tmDelay();
  const bool ack = (digitalRead(PIN_TM1637_DIO) == LOW);
  pinMode(PIN_TM1637_DIO, OUTPUT);
  digitalWrite(PIN_TM1637_DIO, LOW);
  return ack;
}

static void tmCommand(uint8_t command) {
  tmStart(); tmWriteByte(command); tmStop();
}

void displayBegin() {
  pinMode(PIN_TM1637_CLK, OUTPUT);
  pinMode(PIN_TM1637_DIO, OUTPUT);
  digitalWrite(PIN_TM1637_CLK, HIGH);
  digitalWrite(PIN_TM1637_DIO, HIGH);
  tmCommand(0x40);  // auto-increment write mode
  displaySetBrightness(g_brightness);
}

void displaySetBrightness(uint8_t level) {
  g_brightness = constrain(level, (uint8_t)0, (uint8_t)7);
  tmCommand(0x88 | g_brightness);  // display on + brightness
}

void displayFlush() {
  tmStart();
  tmWriteByte(0xC0);
  for (uint8_t i = 0; i < 4; i++) tmWriteByte(g_frame[i]);
  tmStop();
}

void displayService(uint32_t nowMs) { (void)nowMs; }

void printModuleWiring() {
  Serial.println(F("Module: TM1637 4-digit (type B)"));
  Serial.printf("VCC -> 3V3 | GND -> GND | CLK -> GPIO%d | DIO -> GPIO%d\n",
                PIN_TM1637_CLK, PIN_TM1637_DIO);
  Serial.println(F("Most modules work at 3.3 V; check for a 5 V-only marking."));
}

#elif SEG_DISPLAY_TYPE == SEG_TYPE_MAX7219

// ------------------------------------------------------------- MAX7219 ------
void displayBegin() {
  pinMode(PIN_MAX7219_CS, OUTPUT);
  digitalWrite(PIN_MAX7219_CS, HIGH);
  SPI.begin(PIN_MAX7219_CLK, -1, PIN_MAX7219_DIN, PIN_MAX7219_CS);
  SPI.setFrequency(1000000);

  maxWrite(0x0F, 0x00);  // no decode: we send segment masks
  maxWrite(0x0B, 0x03);  // scan limit: 4 digits
  maxWrite(0x09, 0x00);  // no BCD decode
  displaySetBrightness(g_brightness);
  maxWrite(0x0C, 0x01);  // shutdown -> normal operation
}

void maxWrite(uint8_t reg, uint8_t data) {
  digitalWrite(PIN_MAX7219_CS, LOW);
  SPI.transfer(reg);
  SPI.transfer(data);
  digitalWrite(PIN_MAX7219_CS, HIGH);
}

void displaySetBrightness(uint8_t level) {
  g_brightness = constrain(level, (uint8_t)0, (uint8_t)15);
  maxWrite(0x0A, g_brightness);
}

void displayFlush() {
  for (uint8_t i = 0; i < 4; i++) maxWrite(0x01 + i, g_frame[i]);
}

void displayService(uint32_t nowMs) { (void)nowMs; }

void printModuleWiring() {
  Serial.println(F("Module: MAX7219/MAX7221 (type C)"));
  Serial.println(F("VCC -> 5V (module has its own regulator; 3V3 may also work) | GND -> GND"));
  Serial.printf("DIN -> GPIO%d | CLK -> GPIO%d | CS -> GPIO%d\n",
                PIN_MAX7219_DIN, PIN_MAX7219_CLK, PIN_MAX7219_CS);
}

#elif SEG_DISPLAY_TYPE == SEG_TYPE_BARE

// ------------------------------------------------------------- bare 7-seg ---
// Common-cathode wiring assumed:
//   segments a..g,dp -> 220 ohm -> GPIO (HIGH = segment on)
//   digit common pins -> 1k -> NPN base (2N3904), emitter to GND; HIGH = digit on
// For a common-anode display invert both the segment logic and the digit logic.
static const uint8_t kSegPins[8] = {PIN_SEG_A, PIN_SEG_B, PIN_SEG_C, PIN_SEG_D,
                                    PIN_SEG_E, PIN_SEG_F, PIN_SEG_G, PIN_SEG_DP};
static const uint8_t kDigitPins[SEGMENT_DIGIT_COUNT] = {PIN_DIGIT_1, PIN_DIGIT_2,
                                                        PIN_DIGIT_3, PIN_DIGIT_4};
static uint8_t g_activeDigit = 0;

void displayBegin() {
  for (uint8_t i = 0; i < 8; i++) {
    if (kSegPins[i] == PIN_NONE) continue;
    pinMode(kSegPins[i], OUTPUT);
    digitalWrite(kSegPins[i], LOW);
  }
  for (uint8_t i = 0; i < SEGMENT_DIGIT_COUNT; i++) {
    pinMode(kDigitPins[i], OUTPUT);
    digitalWrite(kDigitPins[i], LOW);
  }
  Serial.println(F("Bare display: multiplexing at ~330 Hz, 400 us per digit."));
}

void displaySetBrightness(uint8_t level) {
  g_brightness = constrain(level, (uint8_t)1, (uint8_t)7);
}

/** Drives one digit; must be called repeatedly from the main loop. */
void displayService(uint32_t nowMs) {
  static uint32_t lastSwitchMs = 0;
  if (nowMs - lastSwitchMs < 3) return;  // ~330 Hz refresh
  lastSwitchMs = nowMs;

  // Blank first to avoid ghosting on the previously active digit.
  for (uint8_t d = 0; d < SEGMENT_DIGIT_COUNT; d++) digitalWrite(kDigitPins[d], LOW);

  const uint8_t mask = g_frame[g_activeDigit];
  for (uint8_t s = 0; s < 8; s++) {
    if (kSegPins[s] == PIN_NONE) continue;
    digitalWrite(kSegPins[s], (mask >> s) & 0x01);
  }
  digitalWrite(kDigitPins[g_activeDigit], HIGH);
  delayMicroseconds(400);  // defined refresh window, not a program delay

  digitalWrite(kDigitPins[g_activeDigit], LOW);
  g_activeDigit = (g_activeDigit + 1) % SEGMENT_DIGIT_COUNT;
}

void displayFlush() {}

void printModuleWiring() {
  Serial.println(F("Module: bare 7-segment (type D) - requires a driver stage."));
  Serial.printf("Segments a=%d b=%d c=%d d=%d e=%d f=%d g=%d dp=%d (220 ohm each)\n",
                PIN_SEG_A, PIN_SEG_B, PIN_SEG_C, PIN_SEG_D, PIN_SEG_E, PIN_SEG_F,
                PIN_SEG_G, PIN_SEG_DP);
  Serial.printf("Digit commons via NPN: D1=%d D2=%d D3=%d D4=%d\n",
                PIN_DIGIT_1, PIN_DIGIT_2, PIN_DIGIT_3, PIN_DIGIT_4);
  Serial.println(F("Without the transistors the ESP32 would have to source all"));
  Serial.println(F("segments at once (up to ~8 * 8 mA = 64 mA) - not acceptable."));
}

#else  // SEG_TYPE_DEDICATED_METER

// ------------------------------------------------- self-contained voltmeter --
static uint32_t g_lastPrintMs = 0;
static uint32_t g_lastSampleMs = 0;

void displayBegin() {
  Serial.println();
  Serial.println(F("This sketch was compiled for a DEDICATED BATTERY VOLTAGE METER."));
  Serial.println(F("That module measures the battery itself. It needs NO firmware."));
  Serial.println(F("Do not connect its wires to GPIO pins."));
}

void displaySetBrightness(uint8_t level) { (void)level; }
void displayFlush() {}
void displayService(uint32_t nowMs) { (void)nowMs; }

void printModuleWiring() {
  Serial.println();
  Serial.println(F("-- wiring for a dedicated voltage meter --"));
  Serial.println(F("Meter '+' (usually red) -> battery positive (after the TP4056 B+)."));
  Serial.println(F("Meter '-' (usually black) -> battery negative (B-), common ground."));
  Serial.println(F("Check the meter's rated range (commonly 2.5-30 V). Never connect a"));
  Serial.println(F("meter rated below 4.2 V to a fully charged cell."));
  Serial.println(F("Optional: put it after the power switch so it does not drain the"));
  Serial.println(F("cell while the device is off (typ. 5-20 mA for these modules)."));
}

#endif

// ============================================================================
//  Frame helpers (shared by every programmable type)
// ============================================================================
void frameFromString(const char* text) {
  // 4 characters, '.' attaches a decimal point to the previous digit.
  uint8_t index = 0;
  for (const char* p = text; *p != '\0' && index < 4; p++) {
    if (*p == '.') {
      if (index > 0) g_frame[index - 1] |= kDot;
      continue;
    }
    if (*p >= '0' && *p <= '9') {
      g_frame[index++] = kFont[*p - '0'];
    } else if (*p == '-') {
      g_frame[index++] = kFontDash;
    } else {
      g_frame[index++] = kFontBlank;
    }
  }
  while (index < 4) g_frame[index++] = kFontBlank;
  displayFlush();
}

void frameAllSegments() {
  for (uint8_t i = 0; i < 4; i++) g_frame[i] = 0xFF;
  displayFlush();
}

void frameOff() {
  for (uint8_t i = 0; i < 4; i++) g_frame[i] = kFontBlank;
  displayFlush();
}

void frameVoltage(float volts, bool low) {
  if (low) {
    frameFromString(" Lo ");
    return;
  }
  char text[8];
  snprintf(text, sizeof(text), "%.2f", volts);  // e.g. "3.92"
  frameFromString(text);
}

// ============================================================================
//  Reporting / commands
// ============================================================================
void printHelp() {
  Serial.println();
  Serial.println(F("Commands:"));
  Serial.println(F("  h  help           v  show battery voltage"));
  Serial.println(F("  t  segment test   c  count 0-9"));
  Serial.println(F("  o  display off    +  brighter  -  dimmer"));
  Serial.println(F("  d  module identification guide"));
}

void printIdentificationGuide() {
  Serial.println();
  Serial.println(F("-- identify your module --"));
  Serial.println(F("2 wires (red/black), own display of '3.9' at all times -> type A"));
  Serial.println(F("   dedicated meter: no firmware, wire across the cell, see 'd' notes."));
  Serial.println(F("4 pins VCC/GND/CLK/DIO                                    -> type B TM1637"));
  Serial.println(F("5 pins VCC/GND/DIN/CS/CLK                                 -> type C MAX7219"));
  Serial.println(F("10-13 pins, no chip, one common per digit                 -> type D bare"));
  Serial.println(F("Current build:"));
#if SEG_DISPLAY_TYPE == SEG_TYPE_TM1637
  Serial.println(F("  SEG_TYPE_TM1637 (B)"));
#elif SEG_DISPLAY_TYPE == SEG_TYPE_MAX7219
  Serial.println(F("  SEG_TYPE_MAX7219 (C)"));
#elif SEG_DISPLAY_TYPE == SEG_TYPE_BARE
  Serial.println(F("  SEG_TYPE_BARE (D)"));
#else
  Serial.println(F("  SEG_TYPE_DEDICATED_METER (A)"));
#endif
}

void setup() {
  Serial.begin(SERIAL_BAUD_RATE);
  delay(SERIAL_SETTLE_DELAY_MS);

  serialPrintBanner(kSketchName);
  displayBegin();
  printModuleWiring();
  printIdentificationGuide();

  analogReadResolution(12);
  pinMode(PIN_BATTERY_ADC, INPUT);

#if SEG_DISPLAY_TYPE != SEG_TYPE_DEDICATED_METER
  Serial.println();
  Serial.println(F("Self test: all segments 1 s, then 0-9 count, then voltage."));
  frameAllSegments();
  delay(1000);
  for (uint8_t i = 0; i < 10; i++) {
    char text[4];
    snprintf(text, sizeof(text), " %u  ", (unsigned)i);
    frameFromString(text);
    delay(250);
  }
  Serial.println(F("TEST 05 RESULT: display driven. Every segment must be lit in the"));
  Serial.println(F("all-segments step - a dark segment means a wiring or driver fault."));
#endif

  g_lastUpdateMs = millis();
  g_modeStartMs = millis();
  g_mode = MODE_VOLTAGE;
  printHelp();
}

void loop() {
  const uint32_t now = millis();

  // Multiplexed displays need continuous servicing (no-op for the others).
  displayService(now);

#if SEG_DISPLAY_TYPE == SEG_TYPE_DEDICATED_METER
  if (now - g_lastSampleMs >= 1000) {
    g_lastSampleMs = now;
    const float volts = powerReadBatteryVolts();
    Serial.printf("[%6lu] firmware reads %.3f V - the meter should show a matching value.%s\n",
                  (unsigned long)now, volts,
                  (fabsf(volts) < BATTERY_PLAUSIBLE_MIN_V) ? " (check the divider)" : "");
  }
#else
  if (now - g_lastUpdateMs >= 200) {
    g_lastUpdateMs = now;

    switch (g_mode) {
      case MODE_VOLTAGE: {
        g_volts = powerReadBatteryVolts();
        const bool low = g_volts <= BATTERY_LOW_WARNING_V;
        frameVoltage(g_volts, low);
        if (now - g_modeStartMs >= 1000) {
          g_modeStartMs = now;
          Serial.printf("[%6lu] %.3f V (%u%%) %s\n", (unsigned long)now, g_volts,
                        (unsigned)powerVoltsToPercent(g_volts),
                        low ? "LOW" : "OK");
        }
        break;
      }
      case MODE_COUNT: {
        char text[4];
        snprintf(text, sizeof(text), " %u  ", (unsigned)g_counter);
        frameFromString(text);
        if (now - g_modeStartMs >= 300) {
          g_modeStartMs = now;
          g_counter = (g_counter + 1) % 10;
          if (g_counter == 0) g_mode = MODE_VOLTAGE;
        }
        break;
      }
      case MODE_ALL_SEGMENTS:
        frameAllSegments();
        break;
      case MODE_OFF:
      default:
        frameOff();
        break;
    }
  }
#endif

  while (Serial.available() > 0) {
    const char c = (char)Serial.read();
    switch (c) {
      case 'h': printHelp(); break;
      case 'd': printIdentificationGuide(); printModuleWiring(); break;
      case 'v': g_mode = MODE_VOLTAGE; Serial.println(F("Mode: voltage")); break;
      case 't':
        g_mode = MODE_ALL_SEGMENTS;
        frameAllSegments();
        Serial.println(F("Mode: all segments on - verify every segment lights."));
        break;
      case 'c': g_mode = MODE_COUNT; g_counter = 0; Serial.println(F("Mode: counting 0-9")); break;
      case 'o': g_mode = MODE_OFF; frameOff(); Serial.println(F("Display off.")); break;
      case '+':
        displaySetBrightness(g_brightness + 1);
        Serial.printf("Brightness: %u\n", g_brightness);
        break;
      case '-':
        displaySetBrightness(g_brightness - 1);
        Serial.printf("Brightness: %u\n", g_brightness);
        break;
      case '\r': case '\n': break;
      default: Serial.printf("Unknown command '%c'.\n", c); break;
    }
  }
}
