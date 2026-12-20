#!/usr/bin/env bash
# Build every release file for the version in package.json, Free and Pro:
#
#   release/<version>/C64-Pad-<Edition>-<version>-web.zip       itch.io HTML5
#   release/<version>/C64-Pad-<Edition>-<version>-Android.apk   Android
#   release/<version>/C64-Pad-<Edition>-<version>-Amiga.lha     Amiga
#   release/<version>/C64-Pad-<Edition>-<version>-3DS.zip       New 3DS (homebrew)
#   release/<version>/C64-Pad-<Edition>-<version>-win.zip       Windows
#   release/<version>/C64-Pad-<Edition>-<version>-mac-*.zip     macOS (x64, arm64)
#   release/<version>/C64-Pad-<Edition>-<version>-linux.tar.gz  Linux
#   release/<version>/C64-Pad-<version>-User-Guide.pdf          both editions
#
# Usage: scripts/release.sh [android] [amiga] [3ds] [desktop] [guide] [web]
#   (default: android, amiga, 3ds, desktop and guide; the web zip isn't on itch.io: a
#   paid page can't keep browser play to buyers)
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
[[ ${#targets[@]} -eq 0 ]] && targets=(android amiga 3ds desktop guide)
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
  apk="$out/C64-Pad-$name-$version-Android.apk"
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
  cp "amiga/build/C64-Pad-$name-$version.lha" "$out/C64-Pad-$name-$version-Amiga.lha"
  echo "   $out/C64-Pad-$name-$version-Amiga.lha"
}

build_3ds() {
  local edition=$1 name
  name=$(edition_name "$edition")
  echo "== 3DS $name"
  make -C 3ds --no-print-directory EDITION="$edition" zip >/dev/null
  cp "3ds/build/C64-Pad-$name-$version-3DS.zip" "$out/"
  echo "   $out/C64-Pad-$name-$version-3DS.zip"
}

build_desktop() {
  local edition=$1 name
  name=$(edition_name "$edition")
  echo "== Desktop $name"
  local log=build/desktop-$edition.log
  scripts/desktop-build.sh "$edition" >"$log" 2>&1 || {
    tail -20 "$log" >&2
    echo "Desktop $name failed: see $log" >&2
    exit 1
  }
  for f in build/desktop/out/C64-Pad-"$name"-"$version"-*.{zip,tar.gz}; do
    cp "$f" "$out/"
    echo "   $out/$(basename "$f")"
  done
}

build_guide() {
  echo "== User guide"
  node scripts/guide-pdf.mjs >/dev/null
  cp "build/guide/C64-Pad-$version-User-Guide.pdf" "$out/"
  echo "   $out/C64-Pad-$version-User-Guide.pdf"
}

for target in "${targets[@]}"; do
  case $target in
    guide)
      build_guide
      ;;
    web | android | amiga | 3ds | desktop)
      for edition in free pro; do "build_$target" "$edition"; done
      ;;
    *)
      echo "Unknown target: $target (android, amiga, 3ds, desktop, guide or web)" >&2
      exit 1
      ;;
  esac
done

# Development builds are Pro again afterwards (the Amiga's and 3DS's
# version.h follow the last EDITION they were built with).
if [[ " ${targets[*]} " == *" amiga "* ]]; then
  make -C amiga --no-print-directory EDITION=pro >/dev/null
fi
if [[ " ${targets[*]} " == *" 3ds "* ]]; then
  make -C 3ds --no-print-directory EDITION=pro >/dev/null
fi

echo "Release files for $version are in $out/"
