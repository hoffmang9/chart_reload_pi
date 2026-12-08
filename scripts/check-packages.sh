#!/usr/bin/env bash
# Check packages made by scripts/package.sh, before a release or after
# downloading one:
#
#   scripts/check-packages.sh DIST_DIR
#
# Every .xml must have its .tar.gz and the other way round; both the .xml and
# the metadata.xml inside the tarball must pass the plugin catalog's schema;
# the .xml's checksum must be the tarball's, and its tarball-url must name
# it. Needs xmllint.
set -euo pipefail

if [[ $# -ne 1 ]]; then
  sed -n '2,5p' "$0" >&2
  exit 2
fi
dist=$1
root=$(cd "$(dirname "$0")/.." && pwd)
# shellcheck source=scripts/lib.sh
source "$root/scripts/lib.sh"

# The catalog's schema, from OpenCPN/plugins.
plugins_commit=75485892fb1e1041fb2b1daef10cd8c57f19680e
schema_sha256=8763e499d5a685743d126ea9bc808cd25f076f5c23a46bc08d545a545710c883

fail() {
  echo "$*" >&2
  exit 1
}

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
schema=$work/ocpn-plugin.xsd
fetch "https://raw.githubusercontent.com/OpenCPN/plugins/$plugins_commit/ocpn-plugin.xsd" \
  "$schema_sha256" "$schema"

shopt -s nullglob
xmls=("$dist"/*.xml)
tarballs=("$dist"/*.tar.gz)
# (The ${a[@]+...} form: bash 3.2, on macOS, calls an empty array unbound.)
for tarball in ${tarballs[@]+"${tarballs[@]}"}; do
  [[ -f ${tarball%.tar.gz}.xml ]] || fail "$tarball has no .xml"
done
[[ ${#xmls[@]} -gt 0 ]] || fail "no packages in $dist"

for xml in "${xmls[@]}"; do
  tarball=${xml%.xml}.tar.gz
  [[ -f $tarball ]] || fail "$xml has no .tar.gz"
  xmllint --noout --schema "$schema" "$xml"
  member=$(tar -tzf "$tarball" | grep -x '[^/]*/metadata\.xml') ||
    fail "$tarball has no metadata.xml"
  [[ $member != *$'\n'* ]] ||
    fail "$tarball has more than one metadata.xml:"$'\n'"$member"
  tar -xzOf "$tarball" "$member" | xmllint --noout --schema "$schema" -
  checksum=$(xmllint --xpath 'normalize-space(//tarball-checksum)' "$xml")
  [[ $checksum == "$(sha256 "$tarball")" ]] ||
    fail "$xml: tarball-checksum is not the SHA-256 of $tarball"
  url=$(xmllint --xpath 'normalize-space(//tarball-url)' "$xml")
  [[ ${url##*/} == "${tarball##*/}" ]] ||
    fail "$xml: tarball-url $url does not name ${tarball##*/}"
done
echo "${#xmls[@]} packages are good"
