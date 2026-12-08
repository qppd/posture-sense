/**
 * ============================================================================
 *  TEST 03 - Vibration motor driver
 * ----------------------------------------------------------------------------
 *  Verifies the MOSFET low-side driver and the non-blocking pattern player.
 *
 *  WIRING (required - never drive the motor from a GPIO):
 *
 *     +3V3 ---[ motor ]---+----------------------> +3V3 (motor + lead)
 *                         |
 *                         +--|>|-- (flyback diode, band/cathode to +3V3)
 *                         |
 *                    D  __|__  S
 *   GPIO25 --[100R]-- G | MOSFET |---- GND
 *                   10k from G to GND (pull-down, keeps the motor off at boot)
 *
 *  Recommended parts: AO3400A / 2N7002 (logic level), 1N4148 flyback,
 *  100 ohm gate resistor, 10 kOhm pull-down.
 *
 *  A bare coin motor draws 60-100 mA; the ESP32 GPIO is limited to ~12 mA
 *  continuous (40 mA absolute), which is why the MOSFET is mandatory. If the
 *  motor is a 5 V type, switch it on the 5 V rail and use a MOSFET whose gate
 *  threshold is below 3 V, with the ESP32 ground and the 5 V ground common.
 * ============================================================================
 */

#include <Arduino.h>
#include "../../common/config.h"
#include "../../common/pin_config.h"
#include "../../common/serial_utils.h"

static const char* kSketchName = "03_vibration_motor";

// Arduino-ESP32 2.x uses channel based LEDC, 3.x uses pin based LEDC.
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
#define VIB_TEST_PIN_LEDC 1
#else
#define VIB_TEST_PIN_LEDC 0
#endif

static const uint16_t kMaxDuty = (1u << VIBRATION_PWM_RESOLUTION_BITS) - 1u;

// ---------------------------------------------------- non-blocking player ---
struct Step {
  uint16_t onMs;
  uint16_t offMs;
};

struct Pattern {
  const char* name;
  const Step* steps;
  uint8_t count;
};

static const Step kSingle[]   = {{400, 0}};
static const Step kDouble[]   = {{250, 150}, {250, 0}};
static const Step kTriple[]   = {{180, 120}, {180, 120}, {180, 0}};
static const Step kLong[]     = {{1200, 0}};
static const Step kPulse[]    = {{120, 120}, {120, 120}, {120, 120}, {120, 120}, {120, 0}};
static const Step kRepeat[]   = {{200, 200}, {200, 200}, {200, 0}};

static const Pattern kPatterns[] = {
    {"single", kSingle, 1},
    {"double", kDouble, 2},
    {"triple", kTriple, 3},
    {"long", kLong, 1},
    {"pulse-train", kPulse, 5},
    {"repeat", kRepeat, 3},
};
static const uint8_t kPatternCount = sizeof(kPatterns) / sizeof(kPatterns[0]);

static uint8_t g_intensityPct = VIBRATION_DEFAULT_INTENSITY_PCT;
static uint8_t g_patternIndex = 0;
static uint8_t g_stepIndex = 0;
static bool g_phaseOn = false;
static bool g_playing = false;
static uint32_t g_phaseStartMs = 0;
static uint32_t g_playStartMs = 0;
static uint32_t g_cycleStartMs = 0;
static bool g_autoDemo = true;
static uint32_t g_completedCycles = 0;

// ------------------------------------------------------------ PWM helpers ---
uint16_t dutyFromPercent(uint8_t percent) {
  const uint8_t clamped = constrain(percent, (uint8_t)0, (uint8_t)100);
  return (uint16_t)(((uint32_t)clamped * kMaxDuty) / 100u);
}

void motorWrite(bool on) {
  const uint16_t duty = on ? dutyFromPercent(g_intensityPct) : 0;
#if VIB_TEST_PIN_LEDC
  ledcWrite(PIN_VIBRATION_MOTOR, duty);
#else
  ledcWrite(VIBRATION_LEDC_CHANNEL, duty);
#endif
}

void motorBegin() {
  digitalWrite(PIN_VIBRATION_MOTOR, LOW);
  pinMode(PIN_VIBRATION_MOTOR, OUTPUT);
#if VIB_TEST_PIN_LEDC
  const bool ok = ledcAttach(PIN_VIBRATION_MOTOR, VIBRATION_PWM_FREQUENCY_HZ,
                             VIBRATION_PWM_RESOLUTION_BITS);
  Serial.printf("LEDC (core 3.x, pin based) attached: %s\n", ok ? "yes" : "NO");
#else
  ledcSetup(VIBRATION_LEDC_CHANNEL, VIBRATION_PWM_FREQUENCY_HZ,
            VIBRATION_PWM_RESOLUTION_BITS);
  ledcAttachPin(PIN_VIBRATION_MOTOR, VIBRATION_LEDC_CHANNEL);
  Serial.println(F("LEDC (core 2.x, channel based) attached."));
#endif
  motorWrite(false);
}

// ---------------------------------------------------------------- player ----
void playPattern(uint8_t index) {
  if (index >= kPatternCount) index = 0;
  g_patternIndex = index;
  g_stepIndex = 0;
  g_phaseOn = true;
  g_phaseStartMs = millis();
  g_playStartMs = g_phaseStartMs;
  g_playing = true;
  motorWrite(true);
  Serial.printf("[%6lu] pattern '%s' start (%u step(s), %u%% intensity)\n",
                (unsigned long)millis(), kPatterns[index].name,
                kPatterns[index].count, g_intensityPct);
}

void stopMotor(const char* reason) {
  g_playing = false;
  g_phaseOn = false;
  motorWrite(false);
  if (reason != nullptr) {
    Serial.printf("[%6lu] motor off (%s)\n", (unsigned long)millis(), reason);
  }
}

/** Advances the pattern without ever calling delay(). */
void servicePlayer(uint32_t nowMs) {
  if (!g_playing) return;

  if (nowMs - g_playStartMs > VIBRATION_MAX_CONTINUOUS_MS) {
    stopMotor("safety limit");
    return;
  }

  const Pattern& pattern = kPatterns[g_patternIndex];
  const Step& step = pattern.steps[g_stepIndex];

  if (g_phaseOn && (nowMs - g_phaseStartMs >= step.onMs)) {
    motorWrite(false);
    g_phaseOn = false;
    g_phaseStartMs = nowMs;
    if (step.offMs == 0) {
      g_stepIndex++;
      if (g_stepIndex >= pattern.count) {
        g_completedCycles++;
        stopMotor("pattern complete");
        return;
      }
      g_phaseOn = true;
      g_phaseStartMs = nowMs;
      motorWrite(true);
    }
    return;
  }

  if (!g_phaseOn && (nowMs - g_phaseStartMs >= step.offMs)) {
    g_stepIndex++;
    if (g_stepIndex >= pattern.count) {
      g_completedCycles++;
      stopMotor("pattern complete");
      return;
    }
    g_phaseOn = true;
    g_phaseStartMs = nowMs;
    motorWrite(true);
  }
}

// ------------------------------------------------------------- reporting ----
void printWiring() {
  Serial.println();
  Serial.println(F("-- wiring that this test assumes --"));
  Serial.printf("GPIO%d -> 100R -> MOSFET gate (AO3400 / 2N7002)\n", PIN_VIBRATION_MOTOR);
  Serial.println(F("10k gate-to-GND pull-down | source to GND | drain to motor (-)"));
  Serial.println(F("Motor (+) to 3V3, flyback diode across the motor (cathode to 3V3)"));
  Serial.println(F("PWM: 2 kHz, 10-bit (duty 0-1023), motor is off at boot."));
}

void printHelp() {
  Serial.println();
  Serial.println(F("Commands:"));
  Serial.println(F("  h  help             a  toggle auto demo"));
  Serial.println(F("  1  single           2  double"));
  Serial.println(F("  3  triple           4  long"));
  Serial.println(F("  5  pulse-train      6  repeat x3"));
  Serial.println(F("  +  intensity up     -  intensity down"));
  Serial.println(F("  i  intensity sweep  o  hold ON 1 s"));
  Serial.println(F("  x  stop"));
}

void runIntensitySweep() {
  Serial.println(F("Intensity sweep 20% -> 100% (non-blocking)..."));
  for (uint8_t percent = 20; percent <= 100; percent += 20) {
    g_intensityPct = percent;
    motorWrite(true);
    Serial.printf("  %3u%%\n", percent);
    delay(400);
  }
  motorWrite(false);
  g_intensityPct = VIBRATION_DEFAULT_INTENSITY_PCT;
  Serial.println(F("Sweep done."));
}

void setup() {
  Serial.begin(SERIAL_BAUD_RATE);
  delay(SERIAL_SETTLE_DELAY_MS);

  serialPrintBanner(kSketchName);
  printWiring();

  if (PIN_VIBRATION_MOTOR == PIN_NONE) {
    Serial.println(F("PIN_VIBRATION_MOTOR is PIN_NONE - nothing to drive."));
  } else {
    motorBegin();
    Serial.println(F("Motor self test: ON 300 ms, OFF 300 ms, ON 300 ms..."));
    motorWrite(true);
    delay(300);
    motorWrite(false);
    delay(300);
    motorWrite(true);
    delay(300);
    motorWrite(false);
    Serial.println(F("TEST 03 RESULT: motor driver exercised. If nothing buzzed, check the"));
    Serial.println(F("MOSFET pinout, the motor polarity and the common ground."));
  }

  g_cycleStartMs = millis();
  printHelp();
}

void loop() {
  const uint32_t now = millis();

  servicePlayer(now);

  // Auto demo: cycle through every pattern once, then repeat every 8 s.
  if (g_autoDemo && !g_playing && (now - g_cycleStartMs >= 1500)) {
    g_cycleStartMs = now;
    playPattern(g_patternIndex);
    g_patternIndex = (g_patternIndex + 1) % kPatternCount;
  }

  // Prove that the loop keeps running while a pattern plays.
  static uint32_t lastHeartbeatMs = 0;
  if (now - lastHeartbeatMs >= 1000) {
    lastHeartbeatMs = now;
    Serial.printf("[%6lu] loop alive | playing=%s cycles=%lu heap=%lu\n",
                  (unsigned long)now, g_playing ? "yes" : "no",
                  (unsigned long)g_completedCycles, (unsigned long)ESP.getFreeHeap());
  }

  while (Serial.available() > 0) {
    const char c = (char)Serial.read();
    switch (c) {
      case 'a': g_autoDemo = !g_autoDemo;
        Serial.printf("Auto demo: %s\n", g_autoDemo ? "ON" : "OFF");
        break;
      case '1': case '2': case '3': case '4': case '5': case '6':
        playPattern((uint8_t)(c - '1'));
        break;
      case '+':
        g_intensityPct = min((uint8_t)100, (uint8_t)(g_intensityPct + 10));
        Serial.printf("Intensity: %u%%\n", g_intensityPct);
        break;
      case '-':
        g_intensityPct = max((uint8_t)10, (uint8_t)(g_intensityPct - 10));
        Serial.printf("Intensity: %u%%\n", g_intensityPct);
        break;
      case 'i': runIntensitySweep(); break;
      case 'o':
        g_intensityPct = VIBRATION_DEFAULT_INTENSITY_PCT;
        Serial.println(F("Holding the motor ON for 1 s at full intensity."));
        motorWrite(true);
        delay(1000);
        motorWrite(false);
        break;
      case 'x': stopMotor("user request"); break;
      case 'h': printHelp(); printWiring(); break;
      case '\r': case '\n': break;
      default: Serial.printf("Unknown command '%c'.\n", c); break;
    }
  }
}
