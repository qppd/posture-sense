#ifndef MAIN_CONFIG_H
#define MAIN_CONFIG_H

/**
 * ============================================================================
 *  Application configuration for the main posture-correction firmware
 * ----------------------------------------------------------------------------
 *  Pulls in the shared bench-tested values from ../common/ and adds only the
 *  settings that belong to the final wearable (not to the component tests).
 *
 *  Include order matters: config.h -> pin_config.h -> power_config.h, because
 *  power_config.h depends on pin_config.h.
 * ============================================================================
 */

#include "../common/config.h"
#include "../common/pin_config.h"
#include "../common/power_config.h"
#include "../common/serial_utils.h"

// ------------------------------------------------------- display selection --
// The device uses a 7-segment module purely as a battery indicator.
// Exactly one option must be selected:
//   0 = no display fitted (status is serial + haptic only)
//   1 = TM1637 4-digit module (2-wire, own driver chip)   <- recommended
//   2 = MAX7219 / MAX7221 SPI driver
//   3 = bare 7-segment display wired directly to GPIOs
//   4 = dedicated "battery voltage meter" module (no firmware control)
//
// IMPORTANT: a dedicated battery-voltage meter module is a *self-contained*
// voltmeter with its own measurement circuitry. It is wired across the battery
// and needs no GPIO at all. Only options 1-3 can be driven by this firmware.
#define DISPLAY_NONE            0
#define DISPLAY_TM1637          1
#define DISPLAY_MAX7219         2
#define DISPLAY_BARE_7SEG       3
#define DISPLAY_DEDICATED_METER 4

#ifndef SEGMENT_DISPLAY_TYPE
#define SEGMENT_DISPLAY_TYPE    DISPLAY_NONE
#endif

#define DISPLAY_UPDATE_INTERVAL_MS  1000

// ------------------------------------------------------ application policy --
// Haptic feedback strength used for slouch alerts (percent of PWM duty).
#define APP_ALERT_INTENSITY_PCT      90
// Number of haptic pulses per confirmed slouch event.
#define APP_ALERT_PATTERN_PULSES      2
// Battery: below this level haptic alerts are disabled to protect the cell and
// keep enough energy for a graceful shutdown message.
#define APP_HAPTICS_DISABLE_BELOW_PCT 5
// Continue running (with alerts disabled) below the critical threshold, but
// announce shutdown advice on serial and the display.
#define APP_SHUTDOWN_ADVISORY_V      BATTERY_SHUTDOWN_V

// ------------------------------------------------------- serial diagnostics --
#define APP_ENABLE_SERIAL_COMMANDS   1
// Rotating diagnostics line cadence when no posture report is being printed.
#define APP_DIAGNOSTIC_INTERVAL_MS   5000

// ------------------------------------------------------ posture behaviour ---
// Additional confirmation: a second, tighter threshold on the dominant axis.
// This prevents "mostly sideways lean" from being classified as a forward
// slouch when the deviation magnitude is made up of a small error on both axes.
#define POSTURE_MIN_DOMINANT_AXIS_DEG  5.0f

#endif  // MAIN_CONFIG_H
