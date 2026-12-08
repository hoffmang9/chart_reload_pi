#!/usr/bin/env bash
# Build the plugin and its tests in BUILD_DIR, run the tests, and check the
# plugin (scripts/check-plugin.sh). The platform scripts (build-macos.sh,
# build-debian.sh, build-flatpak.sh, build-windows.sh) set up wxWidgets and
# call this; run it yourself with the CMake options your setup needs:
#
#   scripts/build.sh BUILD_DIR [cmake options...]
#
# Warnings are errors.
set -euo pipefail

if [[ $# -lt 1 ]]; then
  sed -n '2,8p' "$0" >&2
  exit 2
fi
build=$1
shift
root=$(cd "$(dirname "$0")/.." && pwd)

cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Release \
  -DWARNINGS_AS_ERRORS=ON "$@"
cmake --build "$build" --config Release --parallel
ctest --test-dir "$build" -C Release --output-on-failure
# CMake writes the plugin's path here (see CMakeLists.txt).
"$root/scripts/check-plugin.sh" "$(cat "$build/plugin-Release.txt")"
