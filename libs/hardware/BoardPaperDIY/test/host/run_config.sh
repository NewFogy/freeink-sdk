#!/bin/sh
set -eu
cd "$(dirname "$0")"
HW=../../..
BUILD_DIR=$(mktemp -d "${TMPDIR:-/tmp}/freeink-paperdiy-config.XXXXXX")
trap 'rm -rf "$BUILD_DIR"' EXIT
# The default layout, then the factory one.
for flip in "" "-DPAPERDIY_FLIPPED=0"; do
  # shellcheck disable=SC2086
  c++ -std=c++20 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer \
    -DFREEINK_DEVICE_PAPERDIY=1 -DFREEINK_CAP_TOUCH=0 -DARDUINO_USB_CDC_ON_BOOT=1 $flip \
    -Istubs -I"$HW/BatteryMonitor/test/host/stubs" -I"$HW/InputManager/test/host/metalio_stubs" \
    -I"$HW/BoardConfig/include" -I"$HW/BoardPaperDIY/include" -I"$HW/BoardPaperS3/include" \
    -I"$HW/../display/FreeInkDisplay/include" \
    test_config.cpp "$HW/BoardPaperDIY/src/PaperDiyLgfxConfig.cpp" -o "$BUILD_DIR/test_config"
  "$BUILD_DIR/test_config"
done
