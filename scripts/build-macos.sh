#!/usr/bin/env bash
# Build, test and check the plugin for macOS (arm64 and x86_64) in
# build-macos/:
#
#   scripts/build-macos.sh [extra cmake options]
#
# Downloads OpenCPN's macOS dependency bundle (the wxWidgets OpenCPN.app is
# built with) into deps/macos the first time, and again when the pin below
# changes. Leaves the plugin in build-macos/libchart_reload_pi.dylib.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
# shellcheck source=scripts/lib.sh
source "$root/scripts/lib.sh"

# The bundle OpenCPN's own macOS build downloads. Cloudsmith keeps no
# versioned copy of the current one, so the checksum is the pin: if the
# bundle changes upstream, this stops until the new one is pinned on purpose.
deps_url=https://dl.cloudsmith.io/public/nohal/opencpn-dependencies/raw/files/macos_deps_universal-opencpn.tar.xz
deps_sha256=1a9422ee632effb0a47eb5fbaaf2effaf0c26b321a8155f824453fbafb058dc6
deps=$root/deps/macos

if [[ $(cat "$deps/pins" 2> /dev/null) != "$deps_sha256" ]]; then
  rm -rf "$deps"
  mkdir -p "$deps/download"
  fetch "$deps_url" "$deps_sha256" "$deps/download/deps.tar.xz"
  tar -C "$deps" -xJf "$deps/download/deps.tar.xz"
  rm -r "$deps/download"
  echo "$deps_sha256" > "$deps/pins"
fi

"$root/scripts/build.sh" "$root/build-macos" \
  -DWX_PREFIX="$deps" \
  -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 \
  "$@"
