#!/usr/bin/env bash
# Build, test and check the plugin for Windows, in Git Bash with Visual
# Studio, for one of the catalog's two Windows targets:
#
#   scripts/build-windows.sh msvc-wx32   # 32-bit OpenCPN 5.14 and earlier
#   scripts/build-windows.sh msvc-64     # 64-bit OpenCPN 5.15 and later
#
# Downloads the pinned wxWidgets headers and libraries and OpenCPN's import
# library opencpn.lib (from OpenCPN/opencpn-libs, which goes with
# api/ocpn_plugin.h) into deps/TARGET, checking each against its SHA-256.
# Leaves the plugin in build-TARGET/Release/chart_reload_pi.dll.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
# shellcheck source=scripts/lib.sh
source "$root/scripts/lib.sh"

target=${1:-}
opencpn_libs_commit=8544820e9ea678877437f800ff9b5607752af276
case $target in
  msvc-wx32)
    cmake_arch=Win32 wx=3.2.9 wx_libs=vc14x opencpn_lib=msvc-wx32
    headers_sha256=581c89747b1253ec7b6392e36f3d3306686f3ccfa04a7e5064a99460fd09c14d
    dev_sha256=4304d964d56fa316b74591c1e689ad855bf5adba44a099aa224af3b124966f29
    lib_sha256=63846c8a6db044b8374c0ac379386cbfb52f00e5c16730581ce44abdd8879672
    ;;
  msvc-64)
    cmake_arch=x64 wx=3.3.4 wx_libs=vc14x_x64 opencpn_lib=msvc-wx33-x64
    headers_sha256=8fd1cf657c3e8999a2e305604383bccb43bd8b766c86c379b411d2174b1402ef
    dev_sha256=11cf9e49ec867063ab9011239d76be2c4c736124e61171c5ce4c983aaa0b549e
    lib_sha256=930f26a96a7216a5d820a9f022ee9d8035ea317f570d68dc49d0c680143b7617
    ;;
  *)
    sed -n '2,6p' "$0" >&2
    exit 2
    ;;
esac

deps=$root/deps/$target
pins="$wx $headers_sha256 $dev_sha256 $opencpn_libs_commit $lib_sha256"
if [[ $(cat "$deps/pins" 2> /dev/null) != "$pins" ]]; then
  rm -rf "$deps"
  mkdir -p "$deps/download"
  wx_url=https://github.com/wxWidgets/wxWidgets/releases/download/v$wx
  fetch "$wx_url/wxWidgets-$wx-headers.7z" "$headers_sha256" \
    "$deps/download/headers.7z"
  fetch "$wx_url/wxMSW-${wx}_${wx_libs}_Dev.7z" "$dev_sha256" \
    "$deps/download/dev.7z"
  fetch "https://raw.githubusercontent.com/OpenCPN/opencpn-libs/$opencpn_libs_commit/api-18/$opencpn_lib/opencpn.lib" \
    "$lib_sha256" "$deps/opencpn.lib"
  7z x -y -o"$deps/wx" "$deps/download/headers.7z" > /dev/null
  7z x -y -o"$deps/wx" "$deps/download/dev.7z" > /dev/null
  rm -r "$deps/download"
  echo "$pins" > "$deps/pins"
fi

# CMake wants Windows paths in its -D options.
wx_dir=$(cygpath -m "$deps/wx")
"$root/scripts/build.sh" "$root/build-$target" -A "$cmake_arch" \
  -DwxWidgets_ROOT_DIR="$wx_dir" \
  -DwxWidgets_LIB_DIR="$wx_dir/lib/${wx_libs}_dll" \
  -DOPENCPN_LIB="$(cygpath -m "$deps/opencpn.lib")"
