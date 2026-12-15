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
make test     # core unit tests, built with the host compiler
make deploy   # builds, then copies into ~/Amiberry/HardDrives/Shared/C64-Pad
make lha      # build/C64-Pad.lha: program, icons, ReadMe, Installer script
```

In Amiberry the Shared folder is the `Shared:` drive, so run
`Shared:C64-Pad/C64-Pad` from a Shell. Set `SHARED_DIR=...` to deploy
somewhere else.

## Layout

- `src/core/`: portable C with no AmigaOS calls (model, file formats,
  encoders). Also compiled for the host by `make test`.
- `src/os/`: the AmigaOS layer (screen, drawing, input, requesters).
- `src/main.c`: startup and the main loop.
- `tests/`: host unit tests for `src/core/`. `tests/fixtures/` is written by
  `tools/gen-fixtures.ts` using the app's own project code (`make fixtures`,
  run automatically by `make test`; needs `npm install` at the repo root), so
  the Amiga must read and write `.c64pad` files byte for byte as the app does.
- `tools/`: generators that mirror data from the TypeScript app (`make gen`).
  CI fails if the generated files are out of date. `make-icons.py` draws the
  Workbench icons for the archive.
- `dist/`: the ReadMe and Installer script that go in the archive.
