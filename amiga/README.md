# C64-Pad for Amiga

The AmigaOS 3.1+ port of C64-Pad, for AGA machines (A1200 and up, 4 MB fast
RAM recommended). Decisions and phases are in the "Amiga Port" section of
[`docs/PLAN.md`](../docs/PLAN.md).

## Build

You need Docker (the m68k cross-compiler runs in a pinned image), a host C
compiler for the unit tests, and Node.js to regenerate mirrored files.

```bash
cd amiga
make          # builds build/amiga/C64-Pad
make test     # the shared core's unit tests (../native), host compiler
make deploy   # builds, then copies into ~/Amiberry/HardDrives/Shared/C64-Pad
make lha      # build/C64-Pad.lha: program, icons, ReadMe, Installer script
```

In Amiberry the Shared folder is the `Shared:` drive, so run
`Shared:C64-Pad/C64-Pad` from a Shell. Set `SHARED_DIR=...` to deploy
somewhere else.

## Layout

- `../native/core/`: the portable C core, shared with the 3DS port (model,
  file formats, encoders, undo, tracing). Compiled into the Amiga build; its
  tests, fixtures and generators are in `../native/` (see its README).
  `make test`, `make gen` and `make fixtures` here run them there.
- `src/os/`: the AmigaOS layer (screen, drawing, input, requesters).
- `src/main.c`: startup and the main loop.
- `tools/make-icons.py`: draws the Workbench icons for the archive.
- `dist/`: the ReadMe and Installer script that go in the archive.
