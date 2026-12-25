# C64-Pad for 3DS

The Nintendo 3DS port of C64-Pad, as homebrew for the New 3DS family (New 3DS,
New 3DS XL, New 2DS XL) with a softmodded console and the Homebrew Launcher.
The old 3DS isn't supported. Decisions and phases are in the "3DS Port"
section of [`docs/PLAN.md`](../docs/PLAN.md).

## Build

You need Docker (devkitARM, libctru and citro2d run in a pinned image) and,
for the core's tests, a host C compiler and Node.js.

```bash
cd 3ds
make          # builds build/3ds/C64-Pad.3dsx (EDITION=free or pro)
make deploy   # builds, then sends it to the console with 3dslink
make zip      # build/C64-Pad-<Edition>-<version>-3DS.zip, the release download
make cia      # build/C64-Pad-<Edition>-<version>-3DS.cia, for the HOME menu
make deploy-cia FTP=user:password@address:port   # sends it to the console
make test     # the shared core's unit tests (../native)
```

### Running it

- **On the console, over wifi**: open the Homebrew Launcher and press Y
  ("NetLoader"), then `make deploy`. If 3dslink can't find the console, give
  its address: `make deploy 3DS_IP=192.168.1.50`.
- **On the SD card**: copy `build/3ds/C64-Pad.3dsx` to `sdmc:/3ds/` and start
  it from the Homebrew Launcher.
- **On the HOME menu**: start ftpd on the console, `make deploy-cia` with the
  login and address it shows, then install `cias/C64-Pad.cia` with FBI. It
  uses the same `3ds/C64-Pad` folders as the .3dsx. Free and Pro have one
  title id, so installing one replaces the other. `cia/C64-Pad.rsf` has its
  id and permissions; the banner is drawn by `tools/make-banner.py`. The
  tools (makerom, bannertool) are downloaded, pinned by hash, and run on
  the host: Linux x86-64 with glibc 2.38 or newer. Not in the release yet.
- **In Azahar**: open `build/3ds/C64-Pad.3dsx` (File > Load File). Set the
  system to a New 3DS in its settings.

The release download (`make zip`, or `scripts/release.sh 3ds` for both
editions) holds `3ds/C64-Pad/C64-Pad.3dsx`, empty Projects, Pictures and
Imports folders, and `ReadMe-C64-Pad-3DS.txt` (from `dist/ReadMe.txt`): it's
unzipped at the SD card's root. The Homebrew Launcher shows the icon
(`assets/icon.png`, 48 px from `electron/icon.png`), the name, the edition
and version, and the author. Players' instructions are in the ReadMe and the
user guide's [3DS chapter](../docs/userguide/12-3ds.md).

### Using it

Projects are `.c64pad` files in `sdmc:/3ds/C64-Pad/Projects/` (made on first
run), the same files as the app's: copy them there by SD card reader or FTP.
Settings are in `sdmc:/3ds/C64-Pad/C64-Pad.prefs`.

- Projects page: tap a project to choose it, tap again (or A) to open. Up and
  Down choose, Y starts a new one.
- Project page: tap a row (or A) to change the name, program, date designed,
  notes or palette. X saves, B closes the project.
- Sprite Worksheet (Sprites on the project page, or Y): draw on the grid with
  the stylus; the rail on the left has the tools, the right column the mode,
  pens (tap the chosen pen to recolour it) and X/Y expand. With the buttons:
  d-pad or circle pad move a cursor, A draws, B erases, L/R change pen, X/Y
  undo and redo, ZL/ZR change sprite, Select shows the data bytes.
  Overlays and animations are in the menu; Edit animation swaps the grid
  for the frames (Add puts the sprite shown at the end).
- Character Worksheet: as the sprite page, ZL/ZR change char. Select
  puts the whole charset on the bottom screen to tap a char in (tap it
  again, or A, to edit it); Copy, Paste and Swap are there too.
- Screen Worksheet: the map on the bottom screen with a bar of tools,
  zoom, grid, undo/redo, the brush and the menu; the navigator on top.
  The stylus uses the tool (Hand drags the view); d-pad cursor, A the
  tool, B erase, circle pad scrolls, L/R zoom, ZL/ZR brush. Select (or the
  brush) puts the charset on the bottom screen to tap the brush char.
  Selections (use as a block brush, clear, drop rows, insert rows), resize and the
  other screen actions are in the menu.
- Export... in each worksheet's menu saves to 3ds/C64-Pad/Exports on the
  SD card. Imports (the project menu) read .ctm, .kla and .koa files from
  3ds/C64-Pad/Imports (or Exports).
- Run on C64 (Pro) in each worksheet's menu saves a viewer .prg to
  3ds/C64-Pad/Exports, leaves it for VICE 3DS to autostart
  (3ds/vice3DS-C64/default/autostart.prg), then closes C64-Pad and starts
  VICE (3ds/vice3DS-C64/vice3DS-C64.3dsx, or the installed .cia; always the
  .cia when C64-Pad was started from the HOME menu). C64-Pad deletes the
  autostart file the next time it starts.
- Tracing paper (Pro): Menu > Tracing... on the sprite and screen pages
  loads a PNG, JPEG, BMP or GIF from 3ds/C64-Pad/Pictures and shows it on
  the grid or the screen (and its navigator): show/hide, over or under the
  drawing, opacity, size, place, nudge (drag it, or the d-pad; R held moves
  8 at a time; A when done), crop, reset, remove. On the char page each
  char is traced from the cells holding it on traced screens of its
  charset: next/previous cell and pins are in its Tracing menu. Settings
  are kept in 3ds/C64-Pad/C64-Pad.traces, so they survive a restart.
- Start (or Menu) opens the menu: save, save a copy, rename, delete, close,
  new, settings (autosave, dark theme), quit.
- Closing from the HOME menu saves any changes without asking.

## Layout

- `../native/core/`: the portable C core, shared with the Amiga port. Compiled
  into the 3DS build; its tests are in `../native/`.
- `src/main.c`: startup and the main loop.
- `src/os/ui.c`: drawing and input on both screens (immediate-mode: a widget
  returns 1 on the frame it is tapped). `dialog.c`: messages, lists and the
  system keyboard. `files.c`: the SD card, settings and the projects folder.
  `project.c`: new, open, save, rename, delete, close. `pages.c`: the
  projects and project pages, settings and the menu. `trace.c`: tracing
  paper (pictures by `third_party/stb_image.h`, public domain). `run_c64.c`:
  Run on C64 in VICE 3DS.
