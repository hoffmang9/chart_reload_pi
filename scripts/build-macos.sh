#!/usr/bin/env bash
# Build the plugin for macOS (arm64 and x86_64) in build/.
#
#   scripts/build-macos.sh [extra cmake options]
#
# Downloads OpenCPN's macOS dependency bundle (the wxWidgets OpenCPN.app is
# built with) into build/deps the first time.
set -euo pipefail

deps_url=https://dl.cloudsmith.io/public/nohal/opencpn-dependencies/raw/files/macos_deps_universal-opencpn.tar.xz
root=$(cd "$(dirname "$0")/.." && pwd)
deps=$root/build/deps

if [[ ! -f $deps/include/wx-3.2/wx/wx.h ]]; then
  mkdir -p "$deps"
  curl -sSfL "$deps_url" | tar -C "$deps" -xJf -
fi

cmake -S "$root" -B "$root/build" \
  -DWX_PREFIX="$deps" \
  -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 \
  "$@"
cmake --build "$root/build" --parallel
