#!/usr/bin/env bash
# Build and run the tests of the plugin's logic and its side of the
# protocol, without wxWidgets or OpenCPN, under AddressSanitizer and
# UndefinedBehaviorSanitizer:
#
#   scripts/test-core.sh [BUILD_DIR]   # default build-core
#
# Needs CMake and GCC or Clang.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
build=${1:-$root/build-core}

cmake -S "$root" -B "$build" -DBUILD_PLUGIN=OFF -DWARNINGS_AS_ERRORS=ON \
  -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all"
cmake --build "$build" --parallel
ctest --test-dir "$build" --output-on-failure
