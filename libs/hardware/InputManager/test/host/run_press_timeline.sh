#!/bin/sh
set -eu
cd "$(dirname "$0")"
BUILD_DIR=$(mktemp -d "${TMPDIR:-/tmp}/freeink-press-timeline.XXXXXX")
trap 'rm -rf "$BUILD_DIR"' EXIT
c++ -std=c++17 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I../../../BoardConfig/include test_press_timeline.cpp -o "$BUILD_DIR/test_press_timeline"
"$BUILD_DIR/test_press_timeline"
