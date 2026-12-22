# Releasing C64-Pad

Every platform is released together, in two editions (Free and Pro), on one
itch.io page. Free uploads are marked as demo files there, so anyone can
download them; buying Pro gives every Pro upload.

## Checklist

Each step is explained further down.

1. Make the Android release key, once (see [Android release key](#android-release-key)):

   ```sh
   keytool -genkeypair -v -keystore android/release.keystore -alias c64pad \
     -keyalg RSA -keysize 4096 -validity 10000
   ```

   then write `android/keystore.properties`, and back both files up.

2. Create the itch.io page as a draft, to get its address
   (`https://<user>.itch.io/<game>`), and log butler in, once:

   ```sh
   butler login
   ```

3. Commit, tag and push the release:

   ```sh
   git tag v1.0.0-rc.1
   git push origin HEAD v1.0.0-rc.1
   ```

4. Build everything, with the page's address for Free's "Get Pro" button:

   ```sh
   VITE_PRO_URL=https://<user>.itch.io/<game> scripts/release.sh
   ```

5. Upload, trying it first:

   ```sh
   ITCH_TARGET=<user>/<game> scripts/itch-push.sh --dry-run
   ITCH_TARGET=<user>/<game> scripts/itch-push.sh
   ```

6. On the itch page: the upload settings and the price (see
   [Uploading to itch.io](#uploading-to-itchio)), then publish.

For the next release candidate, bump `"version"` in `package.json` (e.g.
`1.0.0-rc.2`), commit, and repeat from step 3.

## Version

One version for everything, in `package.json` (`"version": "1.0.0-rc.1"`):

- **Desktop and web**: shown at the foot of My Projects ("C64-Pad Free
  1.0.0-rc.1").
- **Android**: `versionName` is the version; `versionCode` is worked out from
  it so it only grows: `1.0.0-rc.1` = 1000001, `rc.2` = 1000002, `1.0.0` =
  1000099 (`android/app/build.gradle`).
- **Amiga**: `$VER: C64-Pad 1.0 (date) Pro 1.0.0-rc.1` (a `$VER` version must
  be `1.0`; the rest follows it), the splash and About. The Makefile writes
  `build/amiga/gen/version.h`.
- **3DS**: the Homebrew Launcher's description ("C64 sprite, charset and
  screen editor (Pro 1.0.0-rc.1)"), the projects page and About. The
  Makefile writes `3ds/build/3ds/gen/version.h`.

Bump the version, commit, tag (`git tag v1.0.0-rc.1`), then build.

## Free and Pro

Free has everything needed to draw, save and open projects, and exports
KickAss programs and raw `.bin` files; projects are the same files in both,
so no one is locked out of their work. Pro features stay in view in Free,
labelled PRO; using one explains that it comes with Pro
(`src/components/pro.tsx`; on the Amiga `pro_gate` and `PRO_LABEL`).

Free also holds at most 5 projects (`FREE_LIMIT`), and 5 each of sprite
sets, charsets and screens per project. Only adding stops there (new,
duplicate, import, a 6th project from a file or the cloud); a bigger
project made in Pro still opens and edits. On the Amiga the projects are
the `.c64pad` files in the projects drawer: files opened from elsewhere
don't count. On the 3DS they're the `.c64pad` files in
`3ds/C64-Pad/Projects` on the SD card.

| Pro feature                                              | App | Amiga              | 3DS                |
| -------------------------------------------------------- | --- | ------------------ | ------------------ |
| SpritePad, CharPad, Koala, PNG exports                   | ✓   | ✓ (no PNG)         | ✓ (no PNG)         |
| Aseprite, CharPad, Koala imports                         | ✓   | ✓ (CharPad, Koala) | ✓ (CharPad, Koala) |
| Tracing paper                                            | ✓   | ✓                  | ✓                  |
| Run on C64                                               | ✓   |                    | ✓ (in VICE 3DS)    |
| Bitmap charsets past 256 tiles (Add 256)                 | ✓   | ✓                  | ✓                  |
| Merging charsets                                         | ✓   |                    |                    |
| Cloud saving (Google Drive, Dropbox, DigitalOcean Space) | ✓   |                    |                    |
| More than 5 projects, sprite sets, charsets or screens   | ✓   | ✓                  | ✓                  |

`VITE_PRO_URL` (the itch.io page) gives the Free edition's dialog a "Get Pro"
button; set it once the page is public.

## Editions and switches

Chosen when building, so what is off is left out (`src/edition.ts`):

| Setting    | Web / Android                                                         | Amiga and 3DS                                |
| ---------- | --------------------------------------------------------------------- | -------------------------------------------- |
| Edition    | `VITE_EDITION=free` or `pro` (default `pro`)                          | `make EDITION=free` or `pro` (default `pro`) |
| Run on C64 | `VITE_RUN_ON_C64=0` leaves it out, with the emulator and its C64 ROMs | (no built-in emulator)                       |

Development builds (`npm run dev`, `npm run android:run`, `make deploy`) are
Pro with everything on.

To take Run on C64 out of an update: `VITE_RUN_ON_C64=0 scripts/release.sh`.

## Building

```sh
scripts/release.sh                  # android, amiga, 3ds, desktop (Free and Pro) and guide
scripts/release.sh desktop amiga    # or some of them
scripts/release.sh web              # the web zip, not built by default
```

Files go to `release/<version>/` (not committed):

- `C64-Pad-<Edition>-<version>-Android.apk`: Android, signed with the release key.
- `C64-Pad-<Edition>-<version>-Amiga.lha`: Amiga.
- `C64-Pad-<Edition>-<version>-3DS.zip`: New 3DS homebrew (`make -C 3ds zip`):
  `3ds/C64-Pad/C64-Pad.3dsx` with empty Projects, Pictures and Imports
  folders, unzipped at the SD card's root, and a ReadMe
  (`3ds/dist/ReadMe.txt`). The icon is `3ds/assets/icon.png`, 48 px from
  `electron/icon.png`. No `.cia`: it would need the console's installer and
  is left for later.
- `C64-Pad-<Edition>-<version>-win.zip`, `-mac-x64.zip`, `-mac-arm64.zip`,
  `-linux.tar.gz`: the desktop app (see Desktop below).
- `C64-Pad-<version>-User-Guide.pdf`: the user guide (`docs/userguide`) as
  one PDF, for both editions (`scripts/guide-pdf.mjs`, or `npm run guide:pdf`;
  it prints with Playwright's Chromium).
- `C64-Pad-<Edition>-<version>-web.zip`: an HTML5 build (`VITE_WEB_TARGET=itch`:
  relative asset paths, routes in the URL's hash). Not on itch.io: a paid
  page can't keep browser play to buyers, and a downloaded copy won't open
  from disk (browsers block its scripts on `file://`).

### Desktop

The desktop app is the web build in Electron (`electron/main.ts`), built by
`scripts/desktop-build.sh <free|pro> [linux] [win] [mac]` into
`build/desktop/out/`; `release.sh desktop` runs it for both editions.

- The app loads from `app://c64-pad/`, a fixed origin, because projects are
  in IndexedDB, which belongs to the origin. Free and Pro share one data
  folder (`C64-Pad` in the OS's app data folder), so moving to Pro keeps
  projects.
- Everything builds on Linux. Windows needs `wine` (for the .exe's icon and
  details). macOS can't be universal off a Mac, so there are two zips,
  Intel and Apple Silicon. They aren't signed by Apple (no paid Apple
  account) but are ad-hoc signed with `rcodesign`, which must be on the PATH:
  setup, how users open them, and how to test them are in
  [macos-build.md](macos-build.md).
- On Ubuntu 24.04 and later an unpacked Electron app can't start its sandbox;
  the app sees that and runs without it (see `linuxSandboxBlocked`).
- Cloud sign-in goes through the system browser and back to
  `127.0.0.1:53064`; Google Drive needs `VITE_GOOGLE_DESKTOP_CLIENT_ID` and
  `VITE_GOOGLE_DESKTOP_CLIENT_SECRET` set when building (see
  [cloud.md](cloud.md#the-desktop-app-google-drive-dropbox)).
- The icon is `electron/icon.png` (1024 px).

### Android release key

Release APKs are signed with a key that never goes in git. Lose it, and the
app can never be updated: keep copies in two safe places.

Create it once:

```sh
keytool -genkeypair -v -keystore android/release.keystore -alias c64pad \
  -keyalg RSA -keysize 4096 -validity 10000
```

Then `android/keystore.properties` (ignored by git):

```properties
storeFile=release.keystore
storePassword=...
keyAlias=c64pad
keyPassword=...
```

### Your own devices: don't lose projects

Projects live inside the app on the device. Android won't install an app
signed with one key over the same app signed with another; it has to be
uninstalled first, and **uninstalling deletes its projects**.

The tablet runs debug builds (`npm run android:run`, the debug key). Before
putting a release APK on any device that has a debug build: export every
project (My Projects > ⋮ > Export) and copy the files off the device.
`scripts/android-install.sh` refuses to uninstall, and `scripts/release.sh`
never installs.

Free and Pro share the app id and the release key, so Pro installs over Free
and keeps the projects.

## Uploading to itch.io

```sh
butler login                                    # once
ITCH_TARGET=<user>/<game> scripts/itch-push.sh --dry-run
ITCH_TARGET=<user>/<game> scripts/itch-push.sh
```

Channels, each `-free` and `-pro`: `android`, `amiga`, `3ds`, `windows`,
`mac-intel`, `mac-arm64` and `linux`; and `guide`, the user guide for both.
Each push has `--userversion <version>`. Then, on the itch page under Edit
game, Uploads:

- the Free uploads and the guide: tick "This file is a demo", so they
  download without paying;
- the Android uploads: platform Android; the Amiga and 3DS ones: no
  platform, named in the description (the 3DS one says New 3DS family,
  custom firmware and the Homebrew Launcher); the desktop ones: Windows, macOS (say which is Intel
  and which Apple Silicon in the name) and Linux;
- pricing: pay what you want with a minimum (to decide before publishing).

While the page is a draft, give testers download keys (Distribute > Download
keys) so they get Pro free.

Projects stay on each device (and in each desktop app): they move between
them as `.c64pad` files (export and import), or by cloud in Pro.
