#ifndef ESP_COMMON_PIN_CONFIG_H
#define ESP_COMMON_PIN_CONFIG_H

/**
 * ============================================================================
 *  GPIO assignment table - ESP32 DevKit (ESP32-WROOM-32)
 * ----------------------------------------------------------------------------
 *  ESP32 pin rules applied here (do not "optimise" these away):
 *
 *   * GPIO 34..39 are INPUT ONLY. They can never drive a motor, LED or display.
 *     The battery divider therefore lands on GPIO34 (ADC1 channel 6).
 *   * ADC1 (GPIO32..39) is used for analog work because ADC2 is claimed by the
 *     WiFi driver. The battery divider must stay on an ADC1 pin.
 *   * Strapping pins GPIO0, GPIO2, GPIO5, GPIO12, GPIO15 are avoided for
 *     anything that must be a defined level at reset. GPIO2 is only used for
 *     the status LED, which is harmless (it is not required to be high at boot).
 *   * GPIO6..11 are wired to the on-module SPI flash - never used.
 *   * GPIO1/GPIO3 are UART0 (USB serial) - never used.
 *   * A 3.7 V Li-ion cell (up to 4.2 V) is NEVER connected to a GPIO. It only
 *     reaches the ADC through the divider in power_config.h.
 *   * The vibration motor is NEVER driven from a GPIO directly; PIN_VIBRATION_MOTOR
 *     is the gate signal of an N-channel MOSFET low-side switch.
 *
 *  PIN_NONE (-1) marks an optional signal that is not fitted.
 * ============================================================================
 */

#define PIN_NONE (-1)

// ------------------------------------------------------------------ I2C bus --
// MPU6050: SDA/SCL with 4.7 kOhm pull-ups to 3.3 V (most breakout boards have
// them fitted; two boards in parallel would make 2.35 kOhm, which is still ok).
#define PIN_I2C_SDA            21
#define PIN_I2C_SCL            22
#define I2C_CLOCK_HZ           400000UL
#define MPU6050_I2C_ADDRESS    0x68   // AD0 tied to GND; 0x69 when AD0 = 3V3

// Optional MPU6050 INT line. Only used if the module exposes it and the
// firmware is changed to edge-driven sampling; the shipped code polls.
#define PIN_IMU_INTERRUPT      PIN_NONE

// ------------------------------------------------- vibration motor driver ---
// Gate of the low-side N-channel MOSFET (e.g. AO3400 / 2N7002 for <300 mA).
// Hardware required: 100 ohm series gate resistor, 10 kOhm gate pull-down,
// flyback diode across the motor (cathode to +3V3), motor on the 3V3 rail.
#define PIN_VIBRATION_MOTOR    25
#define VIBRATION_LEDC_CHANNEL 0      // only used by Arduino-ESP32 core 2.x

// ------------------------------------------------------- battery sensing ----
// 100k/100k divider from BATT+ to GND, tap into GPIO34, 100 nF from tap to GND.
// 4.2 V -> 2.10 V at the pin, safely inside the 11 dB attenuation range.
#define PIN_BATTERY_ADC        34     // ADC1_CH6, input only

// ------------------------------------------------------------ power button --
// Push button from GPIO27 to GND, internal pull-up enabled, optional 100 nF
// across the button for hardware debounce.
#define PIN_POWER_BUTTON       27
#define POWER_BUTTON_ACTIVE_LOW 1

// --------------------------------------------------------------- status LED --
// GPIO2 is the on-board LED on most ESP32 DevKit clones. Set to PIN_NONE when
// the board has no user LED, or change it to an external LED pin.
#define PIN_STATUS_LED         2

// ============================================================================
//  7-segment display - MUTUALLY EXCLUSIVE OPTIONS
//  Option A is a self-contained voltage meter and uses no GPIO. Options B-D are
//  driven by the firmware and only one is compiled at a time (see
//  SEGMENT_DISPLAY_TYPE in main/config.h). The pins below may overlap between
//  options because they are never active together.
// ============================================================================

// ---- Option B: TM1637 4-digit module (2-wire, has its own driver chip) ------
#define PIN_TM1637_CLK         18
#define PIN_TM1637_DIO         19

// ---- Option C: MAX7219 / MAX7221 driver (SPI, 3-wire, up to 8 digits) ------
#define PIN_MAX7219_DIN        23
#define PIN_MAX7219_CLK        18
#define PIN_MAX7219_CS          5

// ---- Option D: bare 7-segment display driven directly by the ESP32 --------
// Segments a..g (+ decimal point) through 220 ohm resistors; the common pin of
// each digit is switched by a transistor (2N3904 common cathode / 2N3906 common
// anode). A bare display CANNOT be wired straight to 12 GPIOs and left on: the
// digits must be multiplexed, which this firmware does at ~250 Hz.
#define PIN_SEG_A              13
#define PIN_SEG_B              14
#define PIN_SEG_C              16
#define PIN_SEG_D              17
#define PIN_SEG_E              18
#define PIN_SEG_F              19
#define PIN_SEG_G              23
#define PIN_SEG_DP             32   // set to PIN_NONE for a display without a dot
#define PIN_DIGIT_1             4
#define PIN_DIGIT_2             5
#define PIN_DIGIT_3            26
#define PIN_DIGIT_4            33
#define SEGMENT_DIGIT_COUNT     4   // 3 if your module only has 3 digits

// ============================================================================
//  Compile-time sanity checks for the pins that are ALWAYS present.
//  (Display pins are validated by the selected display option only.)
// ============================================================================

#if (PIN_I2C_SDA == PIN_I2C_SCL)
#error "pin_config.h: I2C SDA and SCL must be different pins"
#endif

#if (PIN_VIBRATION_MOTOR == PIN_I2C_SDA) || (PIN_VIBRATION_MOTOR == PIN_I2C_SCL)
#error "pin_config.h: vibration motor collides with the I2C bus"
#endif

#if (PIN_BATTERY_ADC == PIN_I2C_SDA) || (PIN_BATTERY_ADC == PIN_I2C_SCL) || \
    (PIN_BATTERY_ADC == PIN_VIBRATION_MOTOR)
#error "pin_config.h: battery ADC collides with another assigned pin"
#endif

#if (PIN_BATTERY_ADC < 32) || (PIN_BATTERY_ADC > 39)
#error "pin_config.h: battery ADC must stay on ADC1 (GPIO32..GPIO39)"
#endif

#if (PIN_POWER_BUTTON == PIN_BATTERY_ADC) || (PIN_POWER_BUTTON == PIN_VIBRATION_MOTOR) || \
    (PIN_POWER_BUTTON == PIN_I2C_SDA) || (PIN_POWER_BUTTON == PIN_I2C_SCL)
#error "pin_config.h: power button collides with another assigned pin"
#endif

#if (PIN_POWER_BUTTON >= 34) && (PIN_POWER_BUTTON <= 39)
#error "pin_config.h: GPIO34..39 are input only and cannot enable a pull-up"
#endif

#if (PIN_STATUS_LED != PIN_NONE) && ((PIN_STATUS_LED >= 34) && (PIN_STATUS_LED <= 39))
#error "pin_config.h: status LED needs an output-capable pin (not GPIO34..39)"
#endif

// GPIO6..11 carry the SPI flash: refuse to touch them.
#if ((PIN_VIBRATION_MOTOR >= 6) && (PIN_VIBRATION_MOTOR <= 11)) || \
    ((PIN_STATUS_LED >= 6) && (PIN_STATUS_LED <= 11)) ||        \
    ((PIN_POWER_BUTTON >= 6) && (PIN_POWER_BUTTON <= 11))
#error "pin_config.h: GPIO6..11 are reserved for the on-module SPI flash"
#endif

#endif  // ESP_COMMON_PIN_CONFIG_H
