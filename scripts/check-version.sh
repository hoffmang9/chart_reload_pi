#!/usr/bin/env bash
# Check that a release tag names the version in CMakeLists.txt:
#
#   scripts/check-version.sh v0.1.1
#
# CI runs it first on a tag, so a wrong tag fails in seconds rather than
# after every package is built.
set -euo pipefail

if [[ $# -ne 1 ]]; then
  sed -n '2,4p' "$0" >&2
  exit 2
fi
tag=$1
cmakelists=$(cd "$(dirname "$0")/.." && pwd)/CMakeLists.txt

version=$(sed -n 's/^project(chart_reload_pi VERSION \([0-9.]*\) .*/\1/p' \
  "$cmakelists")
pre=$(sed -n 's/^set(PLUGIN_VERSION_PRE "\(.*\)")$/\1/p' "$cmakelists")
if [[ -z $version ]]; then
  echo "cannot find the version in $cmakelists" >&2
  exit 1
fi
expected=v$version${pre:+-$pre}
if [[ $tag != "$expected" ]]; then
  echo "tag $tag does not match the version in CMakeLists.txt ($expected)" >&2
  exit 1
fi
echo "tag $tag matches CMakeLists.txt"
