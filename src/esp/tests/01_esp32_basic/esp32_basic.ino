/**
 * ============================================================================
 *  TEST 01 - ESP32 basic bring-up
 * ----------------------------------------------------------------------------
 *  Verifies the absolute minimum before any sensor is connected:
 *    * the board boots and the USB serial link works at 115200 baud
 *    * the chip reports sane information
 *    * a GPIO can drive an output (on-board LED on GPIO2 on most DevKit boards)
 *    * the non-blocking millis() task pattern used by the whole project works
 *
 *  Board   : ESP32 DevKit (ESP32-WROOM-32)
 *  Wiring  : none required. Optionally an external LED + 330 ohm resistor from
 *            PIN_STATUS_LED (GPIO2) to GND, or the on-board LED.
 * ============================================================================
 */

#include <Arduino.h>
#include "../../common/config.h"
#include "../../common/pin_config.h"
#include "../../common/serial_utils.h"

static const char* kSketchName = "01_esp32_basic";

static uint32_t g_lastBlinkMs = 0;
static bool g_ledState = false;
static uint32_t g_blinkCount = 0;
static uint32_t g_heartbeatCount = 0;
static uint32_t g_lastHeartbeatMs = 0;
static bool g_startupSequenceDone = false;

/** Three slow blinks at boot: visual proof that a GPIO really toggles. */
void runStartupBlinkSequence() {
  if (PIN_STATUS_LED == PIN_NONE) {
    Serial.println(F("Status LED: not fitted (PIN_STATUS_LED = PIN_NONE), skipping."));
    g_startupSequenceDone = true;
    return;
  }

  Serial.printf("Driving GPIO%d high/low 3 times...\n", PIN_STATUS_LED);
  for (uint8_t i = 0; i < 3; i++) {
    digitalWrite(PIN_STATUS_LED, HIGH);
    delay(250);
    digitalWrite(PIN_STATUS_LED, LOW);
    delay(250);
  }
  g_startupSequenceDone = true;
  Serial.println(F("GPIO output test complete - the LED must have blinked 3 times."));
}

void printBoardReport() {
  Serial.println();
  Serial.println(F("-- board report --"));
  Serial.printf("Reset reason   : %s\n", serialResetReason());
  Serial.printf("CPU frequency  : %lu MHz\n", (unsigned long)getCpuFrequencyMhz());
  Serial.printf("APB frequency  : %lu Hz\n", (unsigned long)getApbFrequency());
  Serial.printf("Flash size     : %lu bytes\n", (unsigned long)ESP.getFlashChipSize());
  Serial.printf("Sketch size    : %lu bytes\n", (unsigned long)ESP.getSketchSize());
  Serial.printf("Free sketch    : %lu bytes\n", (unsigned long)ESP.getFreeSketchSpace());
  Serial.printf("Heap total     : %lu bytes\n", (unsigned long)ESP.getHeapSize());
  Serial.printf("Heap free      : %lu bytes\n", (unsigned long)ESP.getFreeHeap());

  Serial.printf("Chip model     : %s rev %u, %u core(s)\n", ESP.getChipModel(),
                (unsigned)ESP.getChipRevision(), (unsigned)ESP.getChipCores());

  uint64_t mac = ESP.getEfuseMac();
  Serial.printf("MAC (STA)      : %02X:%02X:%02X:%02X:%02X:%02X\n",
                (unsigned)(mac >> 40) & 0xFF, (unsigned)(mac >> 32) & 0xFF,
                (unsigned)(mac >> 24) & 0xFF, (unsigned)(mac >> 16) & 0xFF,
                (unsigned)(mac >> 8) & 0xFF, (unsigned)(mac >> 0) & 0xFF);
}

void printPinMap() {
  Serial.println();
  Serial.println(F("-- pin map used by the project --"));
  Serial.printf("I2C SDA        : GPIO%d\n", PIN_I2C_SDA);
  Serial.printf("I2C SCL        : GPIO%d\n", PIN_I2C_SCL);
  Serial.printf("Vibration gate : GPIO%d (MOSFET gate, never the motor directly)\n", PIN_VIBRATION_MOTOR);
  Serial.printf("Battery ADC    : GPIO%d (ADC1, input only)\n", PIN_BATTERY_ADC);
  Serial.printf("Power button   : GPIO%d (to GND, internal pull-up)\n", PIN_POWER_BUTTON);
  Serial.printf("Status LED     : GPIO%d\n", PIN_STATUS_LED);
  Serial.println(F("Reserved: GPIO6..11 (flash), GPIO1/3 (UART), GPIO0/12/15 (strapping)."));
}

void printHelp() {
  Serial.println();
  Serial.println(F("Commands:"));
  Serial.println(F("  h  help             s  board report"));
  Serial.println(F("  b  blink 5 times    p  print pin map"));
}

void setup() {
  Serial.begin(SERIAL_BAUD_RATE);
  delay(SERIAL_SETTLE_DELAY_MS);

  serialPrintBanner(kSketchName);
  serialPrintChipInfo();
  printBoardReport();
  printPinMap();

  if (PIN_STATUS_LED != PIN_NONE) {
    pinMode(PIN_STATUS_LED, OUTPUT);
    digitalWrite(PIN_STATUS_LED, LOW);
  }

  runStartupBlinkSequence();

  Serial.println();
  Serial.println(F("======================================================"));
  Serial.println(F("  TEST 01 RESULT: ESP32 initialised successfully."));
  Serial.println(F("  Serial 115200 8N1 | GPIO output verified | task loop running"));
  Serial.println(F("======================================================"));
  printHelp();

  g_lastBlinkMs = millis();
  g_lastHeartbeatMs = millis();
}

void loop() {
  const uint32_t now = millis();

  // Non-blocking heartbeat every second.
  if (now - g_lastHeartbeatMs >= 1000) {
    g_lastHeartbeatMs = now;
    g_heartbeatCount++;
    Serial.printf("[%6lu] heartbeat=%lu uptime=%lus freeHeap=%lu\n",
                  (unsigned long)now, (unsigned long)g_heartbeatCount,
                  (unsigned long)(now / 1000), (unsigned long)ESP.getFreeHeap());
  }

  // Non-blocking LED blink at 2 Hz.
  if (now - g_lastBlinkMs >= STATUS_LED_INTERVAL_MS && PIN_STATUS_LED != PIN_NONE) {
    g_lastBlinkMs = now;
    g_ledState = !g_ledState;
    digitalWrite(PIN_STATUS_LED, g_ledState ? HIGH : LOW);
    g_blinkCount++;
  }

  // Serial commands.
  while (Serial.available() > 0) {
    const char c = (char)Serial.read();
    switch (c) {
      case 's': printBoardReport(); break;
      case 'b':
        if (PIN_STATUS_LED == PIN_NONE) {
          Serial.println(F("No status LED configured (PIN_STATUS_LED = PIN_NONE)."));
          break;
        }
        for (uint8_t i = 0; i < 5; i++) {
          digitalWrite(PIN_STATUS_LED, HIGH);
          delay(120);
          digitalWrite(PIN_STATUS_LED, LOW);
          delay(120);
        }
        Serial.println(F("Manual blink test done."));
        break;
      case 'p': printPinMap(); break;
      case 'h': printHelp(); break;
      case '\r': case '\n': break;
      default: Serial.printf("Unknown command '%c'.\n", c); break;
    }
  }
}
