#!/usr/bin/env bash
# Build and test the plugin on Debian, as root in a fresh debian:<version>
# container (CI runs it that way for each Debian version and architecture):
#
#   docker run --rm -v "$PWD:/src" -w /src debian:12 scripts/build-debian.sh
#
# Leaves the plugin in build-debian/libchart_reload_pi.so.
set -euo pipefail

export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
apt-get install -qq -y --no-install-recommends \
  binutils cmake g++ libwxgtk3.2-dev make > /dev/null

cmake -S . -B build-debian -DWARNINGS_AS_ERRORS=ON
cmake --build build-debian --parallel
ctest --test-dir build-debian --output-on-failure

nm -D --defined-only build-debian/libchart_reload_pi.so > build-debian/exports
grep -w create_pi build-debian/exports
grep -w destroy_pi build-debian/exports
