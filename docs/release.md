# Releasing C64-Pad

Every platform is released together, in two editions (Free and Pro), on one
itch.io page. Free uploads are marked as demo files there, so anyone can
download them; buying Pro gives every Pro upload.

## Version

One version for everything, in `package.json` (`"version": "1.0.0-rc.1"`):

- **Web**: shown at the foot of My Projects ("C64-Pad Free 1.0.0-rc.1").
- **Android**: `versionName` is the version; `versionCode` is worked out from
  it so it only grows: `1.0.0-rc.1` = 1000001, `rc.2` = 1000002, `1.0.0` =
  1000099 (`android/app/build.gradle`).
- **Amiga**: `$VER: C64-Pad 1.0 (date) Pro 1.0.0-rc.1` (a `$VER` version must
  be `1.0`; the rest follows it), the splash and About. The Makefile writes
  `build/amiga/gen/version.h`.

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
don't count.

| Pro feature                                              | App | Amiga              |
| -------------------------------------------------------- | --- | ------------------ |
| SpritePad, CharPad, Koala, PNG exports                   | ✓   | ✓ (no PNG)         |
| Aseprite, CharPad, Koala imports                         | ✓   | ✓ (CharPad, Koala) |
| Tracing paper                                            | ✓   | ✓                  |
| Run on C64                                               | ✓   |                    |
| Bitmap charsets past 256 tiles (Add 256)                 | ✓   | ✓                  |
| Merging charsets                                         | ✓   |                    |
| Cloud saving (Google Drive, Dropbox, DigitalOcean Space) | ✓   |                    |
| More than 5 projects, sprite sets, charsets or screens   | ✓   | ✓                  |

`VITE_PRO_URL` (the itch.io page) gives the Free edition's dialog a "Get Pro"
button; set it once the page is public.

## Editions and switches

Chosen when building, so what is off is left out (`src/edition.ts`):

| Setting    | Web / Android                                                         | Amiga                                        |
| ---------- | --------------------------------------------------------------------- | -------------------------------------------- |
| Edition    | `VITE_EDITION=free` or `pro` (default `pro`)                          | `make EDITION=free` or `pro` (default `pro`) |
| Run on C64 | `VITE_RUN_ON_C64=0` leaves it out, with the emulator and its C64 ROMs | (no emulator)                                |

Development builds (`npm run dev`, `npm run android:run`, `make deploy`) are
Pro with everything on.

To take Run on C64 out of an update: `VITE_RUN_ON_C64=0 scripts/release.sh`.

## Building

```sh
scripts/release.sh              # web, android and amiga, Free and Pro
scripts/release.sh web amiga    # or some of them
```

Files go to `release/<version>/` (not committed):

- `C64-Pad-<Edition>-<version>-web.zip`: itch.io HTML5 upload. Built with
  `VITE_WEB_TARGET=itch`: relative asset paths and routes in the URL's hash,
  because itch serves it from a folder of its choosing.
- `C64-Pad-<Edition>-<version>.apk`: Android, signed with the release key.
- `C64-Pad-<Edition>-<version>.lha`: Amiga.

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

Channels: `web-free`, `web-pro`, `android-free`, `android-pro`, `amiga-free`,
`amiga-pro`, each with `--userversion <version>`. Then, on the itch page
under Edit game, Uploads:

- the Free uploads: tick "This file is a demo"; the web one "This file will
  be played in the browser";
- the Android uploads: platform Android; the Amiga ones: no platform, named
  in the description;
- pricing: pay what you want with a minimum (to decide before publishing).

While the page is a draft, give testers download keys (Distribute > Download
keys) so they get Pro free.

The web version keeps projects in the browser's storage for itch's site, not
the one other copies of the app use: projects move with `.c64pad` export and
import.
