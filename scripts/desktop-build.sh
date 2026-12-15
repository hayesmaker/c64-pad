#!/usr/bin/env bash
# Build the desktop app (Electron) for one edition:
#
#   scripts/desktop-build.sh <free|pro> [linux] [win] [mac]   (default: all three)
#
# Files go to build/desktop/out/:
#   C64-Pad-<Edition>-<version>-linux.tar.gz   Linux x64
#   C64-Pad-<Edition>-<version>-win.zip        Windows x64
#   C64-Pad-<Edition>-<version>-mac-x64.zip    macOS, Intel, unsigned
#   C64-Pad-<Edition>-<version>-mac-arm64.zip  macOS, Apple Silicon, unsigned
#
# Windows builds made on Linux need wine (to set the .exe's icon and
# details). scripts/release.sh calls this for both editions.
set -euo pipefail
cd "$(dirname "$0")/.."

edition=${1:?usage: scripts/desktop-build.sh <free|pro> [linux] [win] [mac]}
shift
[[ $edition == free || $edition == pro ]] || {
  echo "Edition must be free or pro" >&2
  exit 1
}
platforms=("$@")
[[ ${#platforms[@]} -eq 0 ]] && platforms=(linux win mac)
flags=()
for p in "${platforms[@]}"; do
  case $p in
    linux | win | mac) flags+=("--$p") ;;
    *)
      echo "Unknown platform: $p (linux, win or mac)" >&2
      exit 1
      ;;
  esac
done

version=$(node -p "require('./package.json').version")
name=$([[ $edition == free ]] && echo Free || echo Pro)
app=build/desktop/app

VITE_EDITION=$edition npm run --silent build
rm -rf build/desktop
npx tsc -p electron/tsconfig.json
cp -r .output/public "$app/web"
cp electron/icon.png "$app/"
cat >"$app/package.json" <<EOF
{
  "name": "c64-pad",
  "productName": "C64-Pad",
  "version": "$version",
  "description": "C64 sprite, character and screen editor ($name)",
  "author": "hayesmaker64",
  "license": "GPL-3.0-or-later",
  "type": "module",
  "main": "main.js"
}
EOF

electron=$(node -p "require('electron/package.json').version")
npx electron-builder --config electron/builder.json \
  -c.artifactName="C64-Pad-$name-\${version}-\${os}.\${ext}" \
  -c.mac.artifactName="C64-Pad-$name-\${version}-mac-\${arch}.\${ext}" \
  -c.electronVersion="$electron" --publish never "${flags[@]}"
