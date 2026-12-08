#!/usr/bin/env bash
# Check that a built plugin is one OpenCPN can load:
#
#   scripts/check-plugin.sh LIBRARY
#
# Every library must export create_pi and destroy_pi. A macOS one must also
# hold arm64 and x86_64 code, load wxWidgets from inside OpenCPN.app (not
# from the build machine), and be signed. Needs nm (Linux, from binutils),
# llvm-readobj (Windows, from LLVM; GitHub's Windows runners have it), or the
# Xcode command line tools (macOS).
set -euo pipefail

if [[ $# -ne 1 ]]; then
  sed -n '2,4p' "$0" >&2
  exit 2
fi
lib=$1

fail() {
  echo "$lib: $*" >&2
  exit 1
}

# need_tools HINT TOOL...: fail unless each TOOL is installed.
need_tools() {
  local hint=$1 tool
  shift
  for tool in "$@"; do
    command -v "$tool" > /dev/null || fail "cannot check: no $tool ($hint)"
  done
}

# need_exports EXPORTS SYMBOL...: fail unless each SYMBOL is in EXPORTS.
need_exports() {
  local exports=$1 symbol
  shift
  for symbol in "$@"; do
    grep -qw -- "$symbol" <<< "$exports" || fail "does not export $symbol"
  done
}

[[ -f $lib ]] || fail "no such file"
case $lib in
  *.so)
    need_tools "install binutils" nm
    exports=$(nm -D --defined-only "$lib")
    need_exports "$exports" create_pi destroy_pi
    ;;
  *.dll)
    need_tools "install LLVM, or Visual Studio's C++ Clang tools" llvm-readobj
    exports=$(llvm-readobj --coff-exports "$lib")
    need_exports "$exports" create_pi destroy_pi
    ;;
  *.dylib)
    need_tools "run xcode-select --install" lipo nm otool codesign
    archs=$(lipo -archs "$lib")
    for arch in arm64 x86_64; do
      grep -qw "$arch" <<< "$archs" || fail "has no $arch code (has $archs)"
    done
    exports=$(nm -gU "$lib")
    need_exports "$exports" _create_pi _destroy_pi
    libraries=$(otool -L "$lib")
    if grep -q /usr/local/ <<< "$libraries"; then
      fail "loads libraries from /usr/local:"$'\n'"$libraries"
    fi
    # CMakeLists.txt points the plugin at OpenCPN.app's wxWidgets; this fails
    # if that ever stops matching the dependency bundle's install names.
    for wx in baseu osx_cocoau_core; do
      grep -qF "@executable_path/../Frameworks/libwx_$wx-3.2.dylib" \
        <<< "$libraries" || fail "does not load libwx_$wx from OpenCPN.app"
    done
    codesign --verify --strict "$lib" || fail "is not validly signed"
    ;;
  *)
    fail "not a .so, .dll or .dylib"
    ;;
esac
echo "$lib: loads as an OpenCPN plugin"
