#!/bin/sh
set -eu
cd "$(dirname "$0")"
BUILD_DIR=$(mktemp -d "${TMPDIR:-/tmp}/freeink-power-button-tracker.XXXXXX")
trap 'rm -rf "$BUILD_DIR"' EXIT
c++ -std=c++17 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I../../../BoardConfig/include test_power_button_tracker.cpp -o "$BUILD_DIR/test_power_button_tracker"
"$BUILD_DIR/test_power_button_tracker"
