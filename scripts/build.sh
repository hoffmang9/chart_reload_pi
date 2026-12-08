#!/usr/bin/env bash
# Build the plugin and its tests in BUILD_DIR, run the tests, and check the
# plugin (scripts/check-plugin.sh). The platform scripts (build-macos.sh,
# build-debian.sh, build-flatpak.sh, build-windows.sh) set up wxWidgets and
# call this; run it yourself with the CMake options your setup needs:
#
#   [BUILD_TYPE=Debug] scripts/build.sh BUILD_DIR [cmake options...]
#
# BUILD_TYPE (default Release) is the build type: set it rather than passing
# -DCMAKE_BUILD_TYPE. Warnings are errors.
set -euo pipefail

if [[ $# -lt 1 ]]; then
  sed -n '2,10p' "$0" >&2
  exit 2
fi
build=$1
shift
root=$(cd "$(dirname "$0")/.." && pwd)
config=${BUILD_TYPE:-Release}
for option in "$@"; do
  if [[ $option == -DCMAKE_BUILD_TYPE* ]]; then
    echo "set BUILD_TYPE=${option#*=} instead of passing $option" >&2
    exit 2
  fi
done

cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE="$config" \
  -DWARNINGS_AS_ERRORS=ON "$@"
cmake --build "$build" --config "$config" --parallel
ctest --test-dir "$build" -C "$config" --output-on-failure
# CMake writes the plugin's path here (see CMakeLists.txt).
"$root/scripts/check-plugin.sh" "$(cat "$build/plugin-$config.txt")"
