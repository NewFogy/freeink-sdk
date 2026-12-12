#!/bin/sh
# clang-tidy over the PaperDIY sources and their host tests, with the flags the
# host tests build with. Needs clang-tidy (pip install clang-tidy).
set -eu
cd "$(dirname "$0")"
HW=../../..
ROOT=$HW/../..
TIDY=${CLANG_TIDY:-clang-tidy}
SYSROOT=""
if [ "$(uname -s)" = "Darwin" ]; then SYSROOT="-isysroot $(xcrun --show-sdk-path)"; fi
HEADERS='.*(PaperDiy|BoardPaperDIY|BoardPaperDIYPins|PressTimeline|PowerButtonTracker|LedSequencer).*'

run() {
  src=$1
  shift
  echo "clang-tidy: $src"
  # shellcheck disable=SC2086
  $TIDY --quiet --config-file="$ROOT/.clang-tidy" --header-filter="$HEADERS" "$src" -- $SYSROOT -DFREEINK_DEVICE_PAPERDIY=1 "$@"
}

PM1_STUBS="-I$HW/BatteryMonitor/test/host/stubs -I$HW/BoardConfig/include"
CONFIG_FLAGS="-std=c++20 -Istubs -I$HW/BatteryMonitor/test/host/stubs -I$HW/InputManager/test/host/metalio_stubs -I$HW/BoardConfig/include -I$HW/BoardPaperDIY/include -I$HW/BoardPaperS3/include -I$HW/../display/FreeInkDisplay/include -DFREEINK_CAP_TOUCH=0 -DARDUINO_USB_CDC_ON_BOOT=1"

run "$HW/BoardConfig/test/host/paperdiy_boot_test.cpp" -std=c++20 $PM1_STUBS
run "$HW/BoardPaperDIY/src/PaperDiyLgfxConfig.cpp" $CONFIG_FLAGS
run test_config.cpp $CONFIG_FLAGS
run "$HW/InputManager/test/host/test_paperdiy.cpp" -std=c++17 -DFREEINK_CAP_TOUCH=0 -DARDUINO_USB_CDC_ON_BOOT=1 \
  -I"$HW/InputManager/test/host/paperdiy_stubs" -I"$HW/InputManager/test/host/metalio_stubs" \
  -I"$HW/InputManager/include" -I"$HW/BoardConfig/include"
for helper in press_timeline power_button_tracker led_sequencer; do
  run "$HW/InputManager/test/host/test_$helper.cpp" -std=c++17 -I"$HW/BoardConfig/include" -I"$HW/InputManager/include"
done
