#!/usr/bin/env bash
# Build every release file for the version in package.json, Free and Pro:
#
#   release/<version>/C64-Pad-<Edition>-<version>-web.zip       itch.io HTML5
#   release/<version>/C64-Pad-<Edition>-<version>.apk           Android
#   release/<version>/C64-Pad-<Edition>-<version>.lha           Amiga
#
# Usage: scripts/release.sh [web] [android] [amiga]   (default: all three)
#
#   VITE_RUN_ON_C64=0   leave Run on C64 (and the emulator's C64 ROMs) out
#
# Android needs android/keystore.properties (see docs/release.md). This
# script never installs anything on a device: release APKs are signed with
# the release key, and a phone with a debug build would have to uninstall
# it (deleting its projects) to take one.
#
# Uploading is separate: scripts/itch-push.sh.
set -euo pipefail
cd "$(dirname "$0")/.."

version=$(node -p "require('./package.json').version")
out="release/$version"
targets=("$@")
[[ ${#targets[@]} -eq 0 ]] && targets=(web android amiga)
mkdir -p "$out"

edition_name() { [[ $1 == free ]] && echo Free || echo Pro; }

build_web() {
  local edition=$1 name zip
  name=$(edition_name "$edition")
  zip="$PWD/$out/C64-Pad-$name-$version-web.zip"
  echo "== Web $name"
  VITE_EDITION=$edition VITE_WEB_TARGET=itch npm run --silent build
  node scripts/itch-web-fix.mjs .output/public
  rm -f "$zip"
  (cd .output/public && zip -qr "$zip" .)
  echo "   $zip"
}

build_android() {
  local edition=$1 name apk
  name=$(edition_name "$edition")
  apk="$out/C64-Pad-$name-$version.apk"
  if [[ ! -f android/keystore.properties ]]; then
    echo "android/keystore.properties is missing: see docs/release.md" >&2
    exit 1
  fi
  echo "== Android $name"
  VITE_EDITION=$edition npm run --silent build
  npx cap sync android >/dev/null
  (cd android && ./gradlew --quiet assembleRelease)
  cp android/app/build/outputs/apk/release/app-release.apk "$apk"
  echo "   $apk"
}

build_amiga() {
  local edition=$1 name
  name=$(edition_name "$edition")
  echo "== Amiga $name"
  make -C amiga --no-print-directory EDITION="$edition" lha >/dev/null
  cp "amiga/build/C64-Pad-$name-$version.lha" "$out/"
  echo "   $out/C64-Pad-$name-$version.lha"
}

for target in "${targets[@]}"; do
  case $target in
    web | android | amiga)
      for edition in free pro; do "build_$target" "$edition"; done
      ;;
    *)
      echo "Unknown target: $target (web, android or amiga)" >&2
      exit 1
      ;;
  esac
done

# Development builds are Pro again afterwards (Amiga's version.h follows
# the last EDITION it was built with).
if [[ " ${targets[*]} " == *" amiga "* ]]; then
  make -C amiga --no-print-directory EDITION=pro >/dev/null
fi

echo "Release files for $version are in $out/"
