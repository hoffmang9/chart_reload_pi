# shellcheck shell=bash
# Helpers shared by the scripts in this folder. Source it:
#
#   source "$(dirname "$0")/lib.sh"

# The SHA-256 of a file, in hex.
sha256() {
  if command -v sha256sum > /dev/null; then
    sha256sum "$1" | cut -d' ' -f1
  else
    shasum -a 256 "$1" | cut -d' ' -f1
  fi
}

# fetch URL SHA256 FILE: download URL into FILE, failing unless the download
# has the SHA-256 SHA256. FILE is only written if it does.
fetch() {
  local url=$1 want=$2 file=$3 got
  curl -sSfL -o "$file.part" "$url"
  got=$(sha256 "$file.part")
  if [[ $got != "$want" ]]; then
    rm -f "$file.part"
    echo "$url has SHA-256 $got; expected $want" >&2
    return 1
  fi
  mv "$file.part" "$file"
}
