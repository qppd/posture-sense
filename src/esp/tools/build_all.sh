#!/usr/bin/env bash
# =============================================================================
#  Compile-check every sketch in src/esp (software validation only).
#
#  Why this exists:
#  Arduino requires the sketch folder name to equal the .ino file name. The
#  project layout uses numbered folders ("02_mpu6050/mpu6050_test.ino"), so
#  neither the Arduino IDE nor arduino-cli will open them directly. This script
#  creates a thin wrapper sketch per target in .build/<name>/ whose folder name
#  matches the sketch name and which simply includes the real .ino. Quoted
#  includes resolve relative to the including file, so the real sketch keeps its
#  own relative includes (../../common/config.h) and is compiled unchanged.
#
#  Every target shares one --build-path, so the ESP32 core is compiled once
#  instead of once per sketch. Per-target configuration is injected into the
#  wrapper sketch as a #define, which avoids passing --build-property. On
#  arduino-cli 1.6.0 a custom compiler.cpp.extra_flags makes the builder skip
#  the shared core archive, producing undefined references to main() and the
#  Arduino runtime.
#
#  Usage:
#      bash src/esp/tools/build_all.sh               # default FQBN
#      FQBN=esp32:esp32:esp32da bash .../build_all.sh
#      CLEAN=1 bash .../build_all.sh                 # wipe .build first
#
#  Exit code: 0 only if every target compiled.
# =============================================================================
set -uo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ESP_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
PROJECT_ROOT="$(cd "$ESP_DIR/../.." && pwd)"
BUILD_ROOT="$PROJECT_ROOT/.build"

FQBN="${FQBN:-esp32:esp32:esp32}"
ARDUINO_CLI="${ARDUINO_CLI:-arduino-cli}"

if ! command -v "$ARDUINO_CLI" >/dev/null 2>&1; then
  echo "error: '$ARDUINO_CLI' not found in PATH" >&2
  echo "       install arduino-cli and the esp32 core, or set ARDUINO_CLI=..." >&2
  exit 2
fi

if [ "${CLEAN:-0}" = "1" ]; then
  echo "CLEAN=1 -> removing $BUILD_ROOT"
  rm -rf "$BUILD_ROOT"
fi

PASS_COUNT=0
FAIL_COUNT=0

run_build() {
  local name="$1"
  local ino_rel="$2"        # path relative to the project root
  local define="${3:-}"     # optional NAME=VALUE injected before the include

  mkdir -p "$BUILD_ROOT/$name"
  {
    if [ -n "$define" ]; then
      # The caller passes NAME=VALUE; a #define needs a space, not an '='.
      printf '#define %s %s\n' "${define%%=*}" "${define#*=}"
    fi
    printf '#include "../../%s"\n' "$ino_rel"
  } > "$BUILD_ROOT/$name/$name.ino"

  local build_path="$BUILD_ROOT/_core_default"
  local log="$BUILD_ROOT/$name.log"
  local -a args=(compile --fqbn "$FQBN" --warnings default --build-path "$build_path")
  args+=("$BUILD_ROOT/$name")

  if "$ARDUINO_CLI" "${args[@]}" > "$log" 2>&1; then
    local size
    size="$(grep -o 'Sketch uses [0-9]* bytes' "$log" | head -1)"
    printf 'PASS  %-30s %s\n' "$name" "${size:-compiled}"
    PASS_COUNT=$((PASS_COUNT + 1))
  else
    printf 'FAIL  %-30s (log: .build/%s.log)\n' "$name" "$name"
    FAIL_COUNT=$((FAIL_COUNT + 1))
    grep -E "error:|Error|undefined reference" "$log" | head -8 | sed 's/^/      /'
  fi
}

echo "FQBN      : $FQBN"
echo "Core      : $("$ARDUINO_CLI" core list 2>/dev/null | grep '^esp32:esp32' | awk '{print $2}')"
echo

run_build "esp32_basic"                "src/esp/tests/01_esp32_basic/esp32_basic.ino"
run_build "mpu6050_test"               "src/esp/tests/02_mpu6050/mpu6050_test.ino"
run_build "vibration_test"             "src/esp/tests/03_vibration_motor/vibration_test.ino"
run_build "battery_voltage_test"       "src/esp/tests/04_battery_voltage/battery_voltage_test.ino"
run_build "power_button_test"          "src/esp/tests/06_power_button/power_button_test.ino"
run_build "integrated_hardware_test"   "src/esp/tests/07_integrated_hardware/integrated_hardware_test.ino"
run_build "posture_corrector"          "src/esp/main/posture_corrector.ino"

# Test 05 must compile in every supported module configuration.
run_build "seven_segment_test_tm1637"  "src/esp/tests/05_seven_segment/seven_segment_test.ino" "SEG_DISPLAY_TYPE=1"
run_build "seven_segment_test_max7219" "src/esp/tests/05_seven_segment/seven_segment_test.ino" "SEG_DISPLAY_TYPE=2"
run_build "seven_segment_test_bare"    "src/esp/tests/05_seven_segment/seven_segment_test.ino" "SEG_DISPLAY_TYPE=3"
run_build "seven_segment_test_meter"   "src/esp/tests/05_seven_segment/seven_segment_test.ino" "SEG_DISPLAY_TYPE=4"

echo
echo "-------------------------------------------------------------"
printf "compiled: %d   failed: %d\n" "$PASS_COUNT" "$FAIL_COUNT"
echo "This validates COMPILATION only. Physical hardware must still be tested."
[ "$FAIL_COUNT" -eq 0 ]
