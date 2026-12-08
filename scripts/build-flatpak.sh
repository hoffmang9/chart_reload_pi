#!/usr/bin/env bash
# Build and test the plugin for the OpenCPN Flatpak on Flathub, against
# the OpenCPN that runs on freedesktop runtime RUNTIME:
#
#   scripts/build-flatpak.sh 25.08
#
# Installs (per user) the freedesktop SDK and the newest Flathub OpenCPN
# built on that runtime, then builds inside the sandbox with the SDK, so the
# plugin compiles against the wxWidgets OpenCPN's Flatpak ships in /app.
# Needs flatpak; leaves the plugin in build-flatpak/libchart_reload_pi.so.
set -euo pipefail

runtime=${1:?usage: $0 RUNTIME (for example 25.08)}
app=org.opencpn.OpenCPN
remote=flathub

flatpak remote-add --user --if-not-exists "$remote" \
  https://dl.flathub.org/repo/flathub.flatpakrepo
flatpak install --user -y --noninteractive "$remote" \
  "org.freedesktop.Sdk//$runtime" "$app"

app_runtime() {  # the runtime branch of the installed OpenCPN
  flatpak info --user --show-runtime "$app" | awk -F/ '{print $NF}'
}

# Flathub's current OpenCPN may be on another runtime: go back through its
# history to the newest build on ours.
if [[ $(app_runtime) != "$runtime" ]]; then
  commit=""
  for candidate in $(flatpak remote-info --user --log "$remote" "$app" |
                     awk '/^ *Commit:/ {print $2}'); do
    shown=$(flatpak remote-info --user --show-runtime --commit="$candidate" \
              "$remote" "$app")
    if [[ ${shown##*/} == "$runtime" ]]; then
      commit=$candidate
      break
    fi
  done
  if [[ -z $commit ]]; then
    echo "no Flathub OpenCPN build on runtime $runtime" >&2
    exit 1
  fi
  flatpak update --user -y --noninteractive --commit="$commit" "$app"
fi
echo "OpenCPN $(flatpak info --user "$app" | awk '/Version:/ {print $2}')" \
     "on runtime $(app_runtime)"
[[ $(app_runtime) == "$runtime" ]]

flatpak run --user --devel --command=bash --filesystem="$PWD" "$app" -c '
  set -euo pipefail
  cmake -S . -B build-flatpak -DWARNINGS_AS_ERRORS=ON
  cmake --build build-flatpak --parallel
  ctest --test-dir build-flatpak --output-on-failure
  nm -D --defined-only build-flatpak/libchart_reload_pi.so > build-flatpak/exports
  grep -w create_pi build-flatpak/exports
  grep -w destroy_pi build-flatpak/exports
'
