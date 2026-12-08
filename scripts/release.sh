#!/usr/bin/env bash
# Publish a CI run's packages as a GitHub pre-release. CI's release job runs
# it on a v* tag, after the packages job has checked them:
#
#   scripts/release.sh TAG RUN_ID REPOSITORY
#
# Checks the packages again (scripts/check-packages.sh) after downloading
# them, so what is published is what was checked. Needs gh, with GH_TOKEN
# allowed to read the run's artifacts and write releases, and xmllint.
set -euo pipefail

if [[ $# -ne 3 ]]; then
  sed -n '2,5p' "$0" >&2
  exit 2
fi
tag=$1 run=$2 repo=$3
root=$(cd "$(dirname "$0")/.." && pwd)

# The packages job has only just made chart_reload_pi-packages, and an
# artifact can take a moment to become downloadable. Each attempt starts
# from an empty dist/, so a failed one leaves nothing behind.
for attempt in 1 2 3 4 5 6 7 8 9 10; do
  rm -rf dist
  if gh run download "$run" --repo "$repo" \
      --name chart_reload_pi-packages --dir dist; then
    break
  fi
  if [[ $attempt -eq 10 ]]; then
    echo "cannot download chart_reload_pi-packages from run $run" >&2
    exit 1
  fi
  echo "attempt $attempt failed; retrying"
  sleep 6
done

"$root/scripts/check-packages.sh" dist
gh release create "$tag" dist/* --repo "$repo" \
  --prerelease --title "$tag" --generate-notes
