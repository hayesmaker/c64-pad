# C64-Pad: Todo

Each `###` heading is intended to become a GitHub Milestone and each checkbox an Issue.
See `PLAN.md` → _Decisions_ for the reasoning behind these.

### M0: Foundations

- [x] Switch TanStack Start to SPA/static output; confirm `vite build` emits a self-contained `dist` usable offline
- [x] Add Vitest + a first test; add `typecheck` script (`tsc --noEmit`)
- [x] GitHub Actions CI: install, lint, typecheck, test, build
- [x] Capacitor Android shell: `@capacitor/core`, `cap add android`, build scripts, debug APK builds
- [x] Install and run on the tablet (RedMagic Astra 2 over Wi-Fi adb; see README)
- [x] Viewport/meta for tablet: disable browser pinch-zoom/overscroll on editor surfaces, `touch-action: none` on canvases
- [x] App shell + routes: `/`, `/projects`, `/projects/$projectId`, `/projects/$projectId/sprites/$setId`, `/projects/$projectId/charsets/$charsetId`, `/projects/$projectId/maps/$mapId`
- [x] Worksheet design system: Tailwind theme tokens (paper bg, grid greys, label font), field/box components, sheet header ("Sprite Worksheet" style); see `docs/DESIGN.md`

### M1: Core C64 model (pure TS, fully unit-tested)

- [x] C64 palette (16 colours, named; pick a standard e.g. Pepto/Colodore)
- [x] Bitplane helpers: get/set pixel for hires (1bpp) and multicolour (2bpp pairs)
- [x] Sprite model: 63 bytes, mode, sprite colour, overlay link, expand flags
- [x] Char model: 8 bytes; charset of 256 (64 in ECM) + per-char attribute colour
- [x] Sprite set model: sprites[], shared MC1/MC2, animations, overlay links
- [x] Charmap model: W×H of char indices + `charsetId` reference
- [x] Project model: name, program, notes, date; `spriteSets[]`, `charsets[]`, `maps[]` (each with id, name, notes); referential integrity helpers (charset in use by maps)
- [x] Mode-constraint rules (e.g. MC char requires colour ≥ 8; MC sprite pixel snapping) enforced in model, not UI
- [x] Undo/redo command stack (generic, per-document), with stroke coalescing

### M2: Persistence

- [x] IndexedDB repository (e.g. `idb`), autosave with debounce
- [x] My Projects page: list, create, rename, duplicate, delete, last-modified
- [x] Project page: list sprite sets / charsets / maps with thumbnails; add, rename, duplicate, delete assets (block/reassign when deleting a charset in use)
- [x] Project file export/import (`.c64pad` versioned JSON, with migration hook)

### M3: Sprite designer (MVP)

- [x] Editor pages fill exactly one screen (no page scroll); sheet body scrolls inside where needed
- [ ] Layout fits the target tablet viewport: **1200×752 CSS px** landscape (RedMagic Astra 2), as well as 1280×800
- [x] Canvas pixel grid renderer (24×21, double-wide cells in MC), 8-px column separators + 7-row bands like the worksheet
- [x] Bit-weight header (128…1 ×3) and row numbers; live DATA panel (3 bytes × 21 rows, dec/hex toggle)
- [x] Pointer input: draw/erase/fill, stylus + finger, gap-free strokes, palm rejection, second finger cancels stroke
- [x] Pinch-zoom / two-finger pan on the grid (1–8×), wheel zoom, zoom button; headers follow the pan
- [x] Colour panel: single colour / multicolour 00–11 legend like the worksheet; click-to-select active pen
- [x] Hires ↔ multicolour toggle with sensible conversion
- [x] Tools: flip H/V, shift/roll, clear, invert, copy/paste sprite
- [x] Sprite list within a set (sprite number, name), add/delete/reorder; switch between sets
- [x] Metadata fields: sprite name, notes (program and date designed live on the project page)
- [x] Actual-size + X/Y-expand preview
- [x] Animation: frame ranges, looping preview, speed control
- [x] Overlay: link hires sprite over MC sprite, combined preview, edit either layer
- [x] **Ship to tablet**: test full sprite flow on Android build (drawing, zoom button, animation on device; overlay in Chrome; pinch needs a human)

### M4: Exporters (sprites)

- [x] Raw `.bin`: 64 bytes/sprite (63 + zero pad or SpritePad attribute byte), selectable range
- [x] KickAssembler source: `.byte` lines with labels, row pictures, colour `.label`s (verified with KickAss 5)
- [x] SpritePad `.spd` V1 writer (spec from batchpad docs/spritepad.md)
- [x] User verifies a `.spd` export opens correctly in SpritePad
- [x] PNG export (sheet & single, chosen scale, columns, transparent or screen colour)
- [x] Save/download via browser on web; on Android, the system "Save as" picker (local `SaveAs` plugin, Storage Access Framework) to choose a folder and name, falling back to Filesystem/Share
- [x] Verify Android "Save as" on the tablet
- [x] KickAss example loader snippet in docs (`docs/kickass-sprites.md`, both assembled and checked)

### M5: c64-ready integration

- [x] Add `c64-ready` npm dependency; copy its runtime assets (`c64.wasm`, audio worklet) into `public/c64/` before dev/build (`scripts/copy-c64-assets.mjs`)
- [x] `EmulatorOverlay` component wrapping `C64Player` + `CanvasRenderer` (deferred start + chained teardown, StrictMode-safe)
- [x] KickAss sprite-viewer stub (`stubs/sprite-viewer.asm`): 8 slots, overlays, MC colours, expand flags, loop/ping-pong animation; `npm run stubs` embeds it as TS
- [x] TS PRG builder (`src/emulator/sprite-viewer.ts`) + showcase layout; unit-tested; animation verified headless in c64-ready's core
- [x] "Run" button → embedded overlay; "Save .prg" in the overlay
- [x] Verify Run (incl. animation) on the tablet
- [ ] (Web only) "Open in c64-ready" link via `?game=<url>`, configurable base URL
- [x] KickAss charset/map-viewer stub (`stubs/charmap-viewer.asm`): charset, map window, colour RAM, bg/MC/ECM colours

### M6: Charset editor

- [x] 8×8 char grid editor reusing sprite canvas/input (hires / MC / ECM)
- [x] Charset palette view (16×16 grid), select/copy/paste/swap chars
- [x] New charset dialog: blank (default) or optional PETSCII starter (upper/graphics or lower case); ROM charset kept as a separate data file
- [x] Per-char colour attribute; global bg/MC1/MC2 (+ECM bg colours)
- [x] DATA panel (8 bytes) + bit headers like the Character Worksheet
- [x] Tools: flip, rotate, shift, invert, clear
- [x] Layout per the approved mock-up (Character Worksheet artboard)
- [x] Double-tap a pixel to clear it, with the draw tool; same undo step as the first tap (shared grid input, so the sprite designer gets it too)
- [x] Zen mode on every worksheet (sprites, chars, screen): full-screen grid with pinch zoom/pan, minimal tools (draw/erase/fill, undo/redo), pens, recolour a pen from the project's colours, prev/next asset, exit back to the worksheet

### M7: Charmap editor

- [x] New map: choose W×H and which project charset it uses; resize; change charset
- [x] Map canvas rendering chars with per-char colours; 40×25 viewport overlay; position/address readout (1024 + x + 40·y style)
- [x] Palette-pick placement, rectangle select/copy/paste, fill
- [x] Zoom/pan for large maps (virtualised rendering)
- [x] Live charset edits reflected in map
- [x] Blank Char per map (tool rail button + dialog), $00 by default; block brushes from a selection (CharPad-style stamping)

### M8: Exporters (chars/maps)

- [x] Raw `.bin`: charset, map, attributes/colours
- [x] KickAssembler source
- [x] CharPad `.ctm` V7 writer (spec: batchpad docs/charpad.md)
- [x] User verifies a `.ctm` export opens correctly in CharPad
- [x] PNG of map
- [x] KickAss example loaders, verified in c64-ready (`docs/kickass-chars.md`)
- [x] Run & export dialog for charsets and maps; Run on C64 with a charset/map viewer stub (maps scroll with joystick port 2 / on-screen arrows)

### M9: Desktop + later

- [ ] Desktop: Dec | Hex switch on the DATA columns and type-to-edit data cells (touch keeps tap-to-switch; see DESIGN.md "Platform differences")
- [x] Electron desktop app for Windows, macOS and Linux (`electron/`, `scripts/desktop-build.sh`)
- [ ] Desktop: cloud sign-in. Google Drive and Dropbox tested with the real Desktop OAuth client and redirect URI; still to test: a Space (run `scripts/cloud-cors.mjs` for `app://c64-pad` first)
- [ ] Desktop: test both macOS builds on a real Mac, now ad-hoc signed (`electron/after-pack.cjs`); Windows works. The unsigned Apple Silicon build was called damaged
- [ ] Homepage polish (worksheet-styled entry tiles: Sprites / Characters / Screens)
- [ ] Small phones in landscape (about 740×360): on the Sprite Worksheet the sprite strip overlaps the bottom of the grid and the palette is cut off. Large phones (about 915×412) fit. Fix, then check the Character and Screen Worksheets at both sizes, and try a real phone
- [ ] Portrait layouts: tablet portrait, then phone
- [ ] Printable blank worksheets (sprite, character, screen): print stylesheet and/or PDF export rendered from the editor components
- [x] Dark mode (follows the device setting; an in-app switch is later)
- [ ] Optional: CharPad tiles/blocks layer
- [x] CharPad `.ctm` import (versions 5-9, no tiles): a charset and a screen map using it, in the file's display mode, registers and colours (per char or global); materials → char attributes; multicolour bitmap → bitmap charset; hires bitmap → hires charset on the paper colour (C64-Pad has no hires bitmap mode); refuses tile projects and maps using chars past 255 (past 1023 in multicolour bitmap files, which bring up to 1024 tiles)
- [ ] CharPad import: projects with tiles (expand tiles into the map)
- [ ] SpritePad `.spd` import
- [x] Char attributes (CharPad's materials): a 0-15 value per char (0 = none) with editable names per charset (project format 3); set on the Character Worksheet under the charset, with a show/hide overlay there and on the Screen worksheet (map, char picker, Zen); exported as `-attributes.bin` (per char and per map cell), KickAss `_attributes` tables and `_attr_<name>` labels, and the high nibble of the `.ctm` char attribute byte; imported from Aseprite tile user data (text → next free number, named after it; “1”-“15” used as is). Copy / paste / swap / merge keep them
- [x] Merge charsets: Project Worksheet → charset ⋮ → “Merge chars into new charset…”. Makes a new charset: a copy of the chosen base (its chars keep their slots, so its maps work with it) plus all used or tapped chars from the other, in empty slots no map uses, re-fitted to the base's registers, identical chars reused. Existing charsets and maps are untouched (switch maps and delete old charsets by hand); one undo
- [x] Switching a map's charset (Screen Worksheet, or “Move maps to” when deleting a charset) renumbers its cells to the chars that look the same in the new one (same code if it matches); codes with no match are kept and listed
- [ ] New worksheet: **Multi-Sprites**, a compositor for entities bigger than one sprite (e.g. a 2×2 boss). Arrange sprites from a set on a shared canvas with positions/offsets; supports overlays and animations (frames advance together); its own edge tab; Run shows it in the viewer; export positions with the sprite data
- [ ] Publish to deployed backend (auth, server functions, sharing)
- [ ] Remote KickAssembler build service (containerised, CORS PRG URLs); "Build on server" option for custom asm templates; enables "Open in c64-ready" from app builds
- [ ] Spike: JS/wasm 6502 assembler for on-device template assembly (only if editing asm on the tablet is wanted)
- [x] Getting around big maps on the Screen worksheet: a Navigator (thumbnail of the whole map with the visible part boxed; tap / drag to jump; worksheet and Zen mode), Shift + wheel pans sideways, Alt + wheel pans up / down
- [x] Hand tool on the map tool rail and in map Zen mode: one finger / the mouse drags the map
- [ ] Maybe: arrow keys / PgUp / PgDn step one screen (40 × 25)
- [ ] Maybe, needs more testing: **stylus calibration**. On the tablet (RedMagic Astra 2) the stylus reports about 7–8 px right and 1–2 px down of the tip, the same at both corners of the char picker (measured 2026-11-09). That puts most taps on the next 13 px char; the big Screen cells hide it. The stylus arrives as `pointerType: 'touch'` with no tilt, and its contact size was 0 (to check: do fingers report a size, so the correction can skip them?). Idea: a “Calibrate stylus” screen (tap a few target centres; the average offset is kept per device, outside project data), applied by every drawing surface (`gestures.ts`, `charset-sheet.tsx`, the navigator) to stylus-like contacts only
- [x] Side tabs follow what you're editing: CHARS from a screen opens its charset, SCREEN from a charset opens a screen using it, otherwise the last one opened
- [x] Char magnifier on the Screen worksheet's char picker (pen / touch): slide to a char and lift; the highlight is sticky against wobble and lift skid
- [x] The Screen worksheet reopens each map at its last zoom and scroll (kept per device)
- [x] PNG tracing paper (Sprite and Screen worksheets): load a reference image per sprite or map; crop, 1:1 / fit / stretch / custom size, 9-point anchor, nudge, opacity, over all or under empty cells, show/hide. Kept on the device (not in project files)
- [x] Char tracing: the Character Worksheet shows the screen tracing under the selected char (where it's placed, or pinned with the Screen Worksheet's Pin tool); step through places, pin / unpin, opacity, over / under
- [x] Multicolour bitmap mode (project format 4): a fourth charset mode where each char is a 4×8 tile with its own three colours (01 / 10 in screen RAM, 11 in colour RAM); the Screen Worksheet's Colour tool overrides them cell by cell. Exports screen RAM per char / cell and Koala `.kla` (the screen in view); Run uses a bitmap viewer stub that scrolls a cell at a time
- [x] Koala `.kla` / `.koa` import: a bitmap charset (one char per different cell, colours most of its cells use) and a 40×25 map, cells that differ keeping cell colours; exports back to the same picture; more than 256 different cells make a big bitmap charset (up to 1000 tiles)
- [x] Bitmap charsets of up to 1024 tiles (project format 5: map cells 16-bit, `$words` in `.c64pad`): pages of 256 in the sheet and picker, Add 256 / Trim empty; maps export tile numbers as lo/hi byte tables, CharPad `.ctm` version 8 multicolour bitmap; Run's bitmap stub reads a high-byte array with tiles up to 8 KB and the map from $6000
- [ ] Bitmap follow-ups: blocks from a selection carrying their cell colours; cell colours in the Navigator thumbnail; Aseprite import into a bitmap charset

### M10: Project palettes + Aseprite import

Plan: [`docs/aseprite-import.md`](aseprite-import.md)

- [x] Part 1: per-project colour palette (Colodore default; Pepto, VICE, CCS64, Frodo, C64HQ, Community Colors): palette tables, project field with v2 migration, rendering via `usePalette`, selector on the Project Worksheet
- [x] Part 2: Aseprite import on the Project Worksheet: parser, validator (tileset + tilemap gate, palette match, C64 colour fit), converter to charset + map, import dialog (fixtures in `src/import/aseprite/__fixtures__/`)
- [x] Part 3: Aseprite sprites: image layers flattened per frame and cut into 24×21 cells (one sprite per frame, or a sheet; 2:1 pixel ratio = 12×21 multicolour), empty cells dropped and repeats shared; shared MC1 / MC2 fitted so the most sprites are exact as hires, multicolour or multicolour + hi-res overlay (`c64/sprite-fit.ts`); tags → animations (direction → loop / ping-pong, durations → speed); an opaque background's corner colour is read as see-through. “Import as” picks when a file has both a tilemap and images

### M11: Refactor and hardening

Next up. From a code review on 2026-11-08 (rated 8/10: solid model layer and tests; these are the gaps).

- [x] Lint React hooks: add `eslint-plugin-react-hooks` (`rules-of-hooks`, `exhaustive-deps`) and fix what it finds; canvas effects currently rely on hand-kept dependency lists (the palette work had to add them by hand in four places)
- [x] Split the big designers: `map-designer.tsx` (~1200 lines), `charset-designer.tsx` (~930), `sprite-designer.tsx` (~740) and the Project Worksheet route (~710) into tool rail, side panels, dialogs and canvas hooks; no behaviour change
- [x] One shared colour picker: the 16-swatch dropdown is repeated (sprite preview background, Aseprite import registers, pens panel grid); make one component that draws in the project palette
- [x] UI tests for the main flows (Playwright, `e2e/`): create project, draw and undo (sprite and map), Aseprite import, `.c64pad` export/import round trip, palette switch; run in CI
- [x] Project-level undo on the Project Worksheet (rename, palette, add / duplicate / delete assets, imports), reusing `c64/history.ts`
- [x] ~~Turn on `noUncheckedIndexedAccess`~~ Skipped (2026-11-08): it flagged 287 places (166 in app code, 121 in tests), nearly all reads already in range by construction (pixel loops over 8×8 chars and sprite bytes, 0–15 colour lookups, history reads after a check). Fixing them would mean ~290 `!` markers or `?? 0` fallbacks that hide bugs instead of catching them. Project files are validated on load, so out-of-range colours can't arrive from outside. Revisit only if index bugs actually turn up

### M12: Amiga port

Plan and phases: `PLAN.md` → _Amiga Port_ (`amiga/`). Phases 1-7 are written and tested in Amiberry.

- [x] Phases 1-7: projects, sprite, char and screen worksheets, exports and imports, tracing, wheel and CD32 pad / joystick, LHA with icons and Installer
- [ ] Test the imports in Amiberry: Project > Import CharPad project... and Import Koala picture... (phase 5c; the exports are tested)
- [ ] Screen worksheet: an outline under the pointer showing the brush's footprint, as the app shows
- [ ] Real-A1200 speed check for the sprite worksheet (phases 2-3; the char sheet and maps passed)
- [ ] Real-hardware milestone: install `C64-Pad.lha` on the A1200 (030/25) and TheA1200, and check it there
- [ ] Maybe: ask AmigaVision's maintainers whether they'd bundle C64-Pad (a `.run` in `AGS:` doesn't show in its AVS launcher)
