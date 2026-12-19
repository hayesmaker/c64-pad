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
make test     # the shared core's unit tests (../native)
```

### Running it

- **On the console, over wifi**: open the Homebrew Launcher and press Y
  ("NetLoader"), then `make deploy`. If 3dslink can't find the console, give
  its address: `make deploy 3DS_IP=192.168.1.50`.
- **On the SD card**: copy `build/3ds/C64-Pad.3dsx` to `sdmc:/3ds/` and start
  it from the Homebrew Launcher.
- **In Azahar**: open `build/3ds/C64-Pad.3dsx` (File > Load File). Set the
  system to a New 3DS in its settings.

Start quits back to the Homebrew Launcher.

## Layout

- `../native/core/`: the portable C core, shared with the Amiga port. Compiled
  into the 3DS build; its tests are in `../native/`.
- `src/main.c`: startup and the main loop.
- `src/os/`: the libctru/citro2d layer (screens, drawing, touch, buttons,
  keyboard, SD files), from phase 1.
