#!/usr/bin/env bash
# Package a built plugin for OpenCPN's plugin manager and catalog.
#
#   scripts/package.sh BUILD_DIR TARGET TARGET_VERSION ARCH LIBRARY [OUT_DIR]
#
# For example:
#
#   scripts/package.sh build debian-x86_64 12 x86_64 build/libchart_reload_pi.so
#
# TARGET, TARGET_VERSION and ARCH are the catalog's <target>,
# <target-version> and <target-arch> (see README.md). Writes to OUT_DIR
# (default dist/):
#
#   chart_reload_pi-<version>_<target>-<target version>-<arch>.tar.gz
#       metadata.xml and the library, laid out as OpenCPN's installer expects
#   chart_reload_pi-<version>_<target>-<target version>-<arch>.xml
#       the same metadata with the tarball's checksum, for the catalog
#
# The tarball URL points at the GitHub release for RELEASE_TAG (default
# v<version>), where the release workflow uploads both files.
set -euo pipefail

if [[ $# -lt 5 || $# -gt 6 ]]; then
  sed -n '2,8p' "$0" >&2
  exit 2
fi
build=$1 target=$2 target_version=$3 arch=$4 library=$5 out=${6:-dist}
root=$(cd "$(dirname "$0")/.." && pwd)
repo_url=https://github.com/hoffmang9/chart_reload_pi

version=$(tr -d '[:space:]' < "$build/plugin-version.txt")
tag=${RELEASE_TAG:-v$version}
[[ -f $library ]] || { echo "no library at $library" >&2; exit 1; }

case $target in
  darwin*) libdir=OpenCPN.app/Contents/PlugIns ;;
  msvc*) libdir=plugins ;;
  debian-* | flatpak-*) libdir=lib/opencpn ;;
  *) echo "unknown target $target" >&2; exit 1 ;;
esac

name=chart_reload_pi-${version}_${target}-${target_version}-${arch//;/-}
top=chart_reload_pi-${version}-${target}-${target_version}
url=$repo_url/releases/download/$tag/$name.tar.gz

metadata() {  # $1: the <tarball-checksum> line, or nothing
  sed -e "s|@VERSION@|$version|" \
      -e "s|@TARGET@|$target|" \
      -e "s|@TARGET_VERSION@|$target_version|" \
      -e "s|@TARGET_ARCH@|$arch|" \
      -e "s|@TARBALL_URL@|$url|" \
      -e "s|@CHECKSUM_LINE@|$1|" \
      "$root/packaging/metadata.xml.in"
}

# No AppleDouble (._*) files from macOS tar.
export COPYFILE_DISABLE=1
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
mkdir -p "$stage/$top/$libdir" "$out"
cp "$library" "$stage/$top/$libdir/"
metadata "" > "$stage/$top/metadata.xml"
# Plain tar options that GNU tar, bsdtar and Git for Windows' tar all take.
tar -C "$stage" -czf "$out/$name.tar.gz" "$top"

if command -v sha256sum > /dev/null; then
  checksum=$(sha256sum "$out/$name.tar.gz" | cut -d' ' -f1)
else
  checksum=$(shasum -a 256 "$out/$name.tar.gz" | cut -d' ' -f1)
fi
metadata "  <tarball-checksum> $checksum </tarball-checksum>" > "$out/$name.xml"
echo "$out/$name.tar.gz"
echo "$out/$name.xml"
