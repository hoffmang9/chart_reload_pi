#!/usr/bin/env bash
# Build, test and check the plugin on Debian, as root in a fresh
# debian:<version> container (CI runs it that way for each Debian version and
# architecture):
#
#   docker run --rm -v "$PWD:/src" -w /src debian:12 scripts/build-debian.sh
#
# Leaves the plugin in build-debian/libchart_reload_pi.so.
set -euo pipefail

export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
apt-get install -qq -y --no-install-recommends \
  binutils cmake g++ libwxgtk3.2-dev make > /dev/null

root=$(cd "$(dirname "$0")/.." && pwd)
"$root/scripts/build.sh" "$root/build-debian"
