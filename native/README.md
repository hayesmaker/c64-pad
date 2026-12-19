# C64-Pad native core

Portable C99 shared by the native ports: the Amiga ([`../amiga`](../amiga))
and the 3DS ([`../3ds`](../3ds)). It holds the project model, `.c64pad` v5
JSON, undo, exports, imports and tracing, ported from the TypeScript app, with
no OS calls: file paths, screens and input belong to each port's `os/` layer.

## Use from a port

Compile `core/*.c` with `-I../native`, then `#include "core/model.h"` and so
on. The core needs only the C standard library (and `-lm`).

## Test

You need a host C compiler and Node.js (`npm install` at the repo root).

```bash
cd native
make test         # builds the tests with ASan/UBSan and runs them
make gen          # regenerates core/palette_data.c and core/chargen_data.c
make fixtures     # rewrites tests/fixtures (run automatically by make test)
make check-files FILES_DIR=...   # checks saved .c64pad files with the app's code
```

## Layout

- `core/`: the core itself.
- `tests/`: host unit tests. `tests/fixtures/` is written by
  `tools/gen-fixtures.ts` using the app's own code, so the core must read and
  write `.c64pad` files, exports and imports byte for byte as the app does.
- `tools/`: generators that mirror data from the TypeScript app (`make gen`;
  CI fails if the generated files are out of date), the fixture writer, and
  `check-files.ts`.
