#!/usr/bin/env bash
# Upload the files scripts/release.sh built to itch.io with butler, one
# channel per platform and edition, and the user guide on its own. Mark the
# Free channels and the guide as demo files on the itch page (Edit game >
# Uploads) so they download without paying.
#
# Usage: ITCH_TARGET=<user>/<game> scripts/itch-push.sh [--dry-run]
#
# Run `butler login` once first. Nothing is uploaded with --dry-run.
set -euo pipefail
cd "$(dirname "$0")/.."

: "${ITCH_TARGET:?Set ITCH_TARGET=<itch user>/<game page>}"
version=$(node -p "require('./package.json').version")
dir="release/$version"
dry=()
[[ ${1:-} == --dry-run ]] && dry=(--dry-run)

push() {
  local file=$1 channel=$2
  if [[ ! -f $dir/$file ]]; then
    echo "Missing $dir/$file: run scripts/release.sh first" >&2
    exit 1
  fi
  butler push "${dry[@]}" "$dir/$file" "$ITCH_TARGET:$channel" --userversion "$version"
}

for edition in Free Pro; do
  lower=$(echo "$edition" | tr '[:upper:]' '[:lower:]')
  push "C64-Pad-$edition-$version-Android.apk" "android-$lower"
  push "C64-Pad-$edition-$version-Amiga.lha" "amiga-$lower"
  push "C64-Pad-$edition-$version-3DS.zip" "3ds-$lower"
  push "C64-Pad-$edition-$version-win.zip" "windows-$lower"
  push "C64-Pad-$edition-$version-mac-x64.zip" "mac-intel-$lower"
  push "C64-Pad-$edition-$version-mac-arm64.zip" "mac-arm64-$lower"
  push "C64-Pad-$edition-$version-linux.tar.gz" "linux-$lower"
done

push "C64-Pad-$version-User-Guide.pdf" guide
