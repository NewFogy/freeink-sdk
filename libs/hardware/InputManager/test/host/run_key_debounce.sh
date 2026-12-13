#!/bin/sh
set -eu
cd "$(dirname "$0")"
BUILD_DIR=$(mktemp -d "${TMPDIR:-/tmp}/freeink-key-debounce.XXXXXX")
trap 'rm -rf "$BUILD_DIR"' EXIT
c++ -std=c++17 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I../../../BoardConfig/include test_key_debounce.cpp -o "$BUILD_DIR/test_key_debounce"
"$BUILD_DIR/test_key_debounce"
