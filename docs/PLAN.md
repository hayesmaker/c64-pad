# C64-Pad

### Goal:

To Create a cross platform multi view editor for creating Commodore 64 graphics. Primary editing surfaces should be a "Sprite designer", a "Character designer" and a "Charmap designer".
Android tablet support should be its primary focus, as I want to create C64 graphics on Android tablet. Ultimately, designs and sprites can be loaded directly in our own Assembly programs using
my open source web based emulator: "c64-ready".

### Plan notes

- This applicaiton will be web based, and bundled as an android app using Capacitor, bundled as a Linux / Windows app as an Electron (or similar) app.

- Projects and designs will be savable locally or published to a future deployed environment.

- I have added some photos of a paper based Sprites, Characters and Screens worksheets for creating these by hand on paper (find at ./art/designs/). Our app editors can loosely be modelled on these.

- The editor pages should limit the user with the boundaries of C64 colour, pixel and screen modes. So a knowledge of these will be necessary.

- Designs should have export options, but we can start with something simple then add options later. A simple output of Screen could be the same as Charpad (a windows only C64 character map and charset editor). These axport as binary files importable via asm. I'll need to provide examples if llm's struggle to get these themselves.

### Sitemap

- Homepage
- My Projects
- Charset editor
- Charmap editor
- Sprite designer

---

## Decisions (agreed 2026-11-06)

| Area         | Decision                                                                                                                                                     |
| ------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| MVP          | **Sprite designer** first; charset editor, then charmap editor                                                                                               |
| Visual style | **Worksheet-inspired**, approved mock-up; see `docs/DESIGN.md`. Paper sheet on a desk, double-rule titles, right-edge editor tabs, IBM Plex, C64-blue accent |
| Input        | **Stylus and finger** equally: pointer events, pinch-zoom / two-finger pan, palm rejection, large touch targets                                              |
| Orientation  | **Tablet landscape first** for MVP; portrait tablet and phone layouts after MVP                                                                              |
| Storage (v1) | **IndexedDB autosave** + explicit project file export/import (`.c64pad` JSON). Publishing to a server is a later phase                                       |
| Build mode   | TanStack Start in **SPA/static mode** so Capacitor/Electron can bundle static assets; server functions only later for publishing                             |
| Packaging    | **Capacitor Android early** (milestone 1), Electron later                                                                                                    |
| Assembler    | **KickAssembler** syntax for ASM exports & example loaders                                                                                                   |
| c64-ready    | **"Run in c64-ready" button**: launches c64-ready with a generated stub program that displays the sprite/screen                                              |
| Engineering  | Vitest (esp. encoders), GitHub Actions CI, undo/redo command architecture from day one, todo list → GitHub Issues/Milestones                                 |
| File formats | Implement from public specs (SpritePad `.spd`, CharPad `.ctm`); user verifies against real tools                                                             |

### Project model (project-first)

- A **project** is the unit of saving, listing and export. It holds **one or more** of each asset:
  - **Sprite sets**: an ordered list of sprites sharing MC1/MC2 (hardware shares these across all sprites). Animations and overlay links live inside a set.
  - **Charsets**: 256 chars (64 in ECM), mode, per-char colour attribute, bg/MC1/MC2 (+ECM bg1–3).
  - **Maps**: W×H char indices, each map references one charset in the same project.
- Project metadata mirrors the worksheets: name, program, date designed, notes. Each asset also has name + notes.
- Editors are scoped to an asset: `/projects/$projectId/sprites/$setId`, `/charsets/$charsetId`, `/maps/$mapId`. The project page lists all assets with thumbnails and "add new".
- Deleting a charset that a map uses must be blocked or prompt to reassign.

### Sprite designer scope

- Hires (24×21, 1bpp) and multicolour (12×21 double-wide pixels; bit pairs 00 bg / 01 MC1 / 10 sprite colour / 11 MC2)
- Shared MC1/MC2 per **sprite set** (as on hardware, $D025/$D026), per-sprite colour
- Animation frames with looping preview + adjustable speed
- Overlay sprites (hires over multicolour) with combined preview
- X/Y expand preview
- Exports: raw `.bin` (64 bytes/sprite), KickAss `.byte` source, SpritePad `.spd`, PNG

### Charset / charmap scope

- Modes: hires text, multicolour text (colour-RAM bit 3 selects MC per cell, so per-char colour must be 8–15 to be MC), ECM (64 chars, 4 bg colours)
- Map size: **arbitrary W×H** (Charpad-style) with a 40×25 viewport indicator; no tile/block layer in v1
- Colouring: **per char** (colour RAM is a lookup of char attributes)
- Placement: palette-pick only (no keyboard typing)
- New charset: **blank** (default) or **optional PETSCII starter** (uppercase/graphics or lowercase set from the C64 character ROM). The ROM is Commodore copyright (rights now held by Cloanto), as most C64 tools bundle it; c64-ready already ships ROMs. Keep it as a separate data file so it can be swapped or dropped if needed.
- Exports: raw charset `.bin`, map `.bin`, char attribute/colour `.bin`, KickAss source, CharPad `.ctm`, PNG

### c64-ready integration (resolved; modelled on `~/Homespace/thrust-c64/packages/level-editor`)

- **Primary: embedded player.** Depend on the `c64-ready` npm package and run a PRG in-page:
  `new C64Player({ wasmUrl, gameUrl: 'null', gameData: prg, gameType: 'prg', renderer: new CanvasRenderer(canvas), audio: { workletUrl } })` then `await player.start()`.
  Copy c64-ready's runtime assets (`c64.wasm`, audio worklet; resolved via `c64-ready/wasm`) into our static build (e.g. `/c64/`). Works offline in Capacitor.
- **Secondary: "Open in c64-ready" link.** `https://hayesmaker.github.io/c64-ready/?game=<prg url>` (base URL configurable). Needs the PRG at a CORS-enabled URL, so it's for web / the future publish backend only.
- **PRG generation without a server:** thrust assembles with KickAssembler server-side; we can't on Android. Instead, write KickAss **viewer stubs** (sprite viewer, charset/map viewer) assembled at dev time and committed as binaries + a JSON of data offsets/labels. At runtime, TS patches our bytes (sprite data, colours, pointers, charset, map, colour RAM) into the stub to produce a PRG. Stub source lives in the repo so it can be rebuilt with `KICKASS=… ./build-stubs.sh`.
- **Later options for app builds** (not v1):
  - _Remote compile server_: real KickAssembler in a container behind an API (as thrust-c64's `server/api.ts`), returning a CORS-served PRG. Enables custom/user templates and the `?game=` link from apps. Natural fit with the publish backend phase. Requires network.
  - _Ship asm templates + on-device assembly_: only worthwhile if users should edit asm on the tablet; needs a JS/wasm 6502 assembler (KickAss itself is Java and its syntax is hard to replicate).
  - The offline patch path remains the fallback either way.

### Open questions

- None currently.

### Amiga Port:

- An Amiga port should aim to be as feature full as possible to the native linux build. However some features should be left to last,
  and almost certainly discarded for the port. Such as: Png tracing (amiga will likely struggle to load png images), cloud saving (my amiga is not network enabled currently and doubtful what cloud apis support amiga). Build and run: C64-ready won't run on Amiga, so no build for emulator is required.
- Platform requirements: I have a real A1200 with 2MB chip and 128MB fast ram and an 030 processor clocked at 25Mhz. I also have a TheA1200 system with a Workbench (OS3.1 install) and a configurable amount of cpu/ram (25Mhz / 8MB Chip / 40MB Fast ram). Min spec should probably be something like a stock A1200 with some extra ram if possible, but if we go above it might be ok.
- Output: Would like a Whdload / Workbench installable application.
- Primary control method: Mouse
- Future plans. Tight integration with a kickass compatible assembler which I'd also like to write for Amiga would be amazing. So I could start
  writing and drawing C64 games in assembler on Amiga.

#### Amiga decisions (agreed 2026-12-12)

| Area          | Decision                                                                                                                                                                                                                                                                                                                                                                                                         |
| ------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Name          | **C64-Pad** (same as every other platform); archive `C64-Pad.lha`                                                                                                                                                                                                                                                                                                                                                |
| Language      | **C**, cross-compiled on Linux (bebbo `m68k-amigaos-gcc` + OS 3.x NDK); 68k asm only for hotspots that profiling shows                                                                                                                                                                                                                                                                                           |
| Toolchain     | **Docker image** wrapped by `make` in `amiga/`; same image in CI. Nothing installed system-wide                                                                                                                                                                                                                                                                                                                  |
| Code location | **`amiga/`** folder in this repo, own Makefile                                                                                                                                                                                                                                                                                                                                                                   |
| Min spec      | **AGA A1200, 68020, Kickstart/OS 3.1, 4 MB fast RAM**. Dev machines: real A1200 030/25 + 128 MB fast; TheA1200 (25 MHz, 8 MB chip, 40 MB fast)                                                                                                                                                                                                                                                                   |
| Screen        | **Own AGA screen**, chosen by the user with the ASL screen-mode requester (stored in prefs); layout adapts to 256 or 512+ lines and corrects for non-square pixels                                                                                                                                                                                                                                               |
| Look          | **Worksheet look**, custom-drawn (paper sheet, double-rule titles, right-edge tabs), GadTools menu bar, ASL file requesters. Light theme only                                                                                                                                                                                                                                                                    |
| Input         | Mouse first. **RMB erases over grids** (DPaint-like), opens menus everywhere else. Keyboard shortcuts (Amiga+S/Z, pens, cursor, zoom), mouse-wheel zoom (NewMouse), CD32/joystick pad via lowlevel.library                                                                                                                                                                                                       |
| Projects      | **Full two-way `.c64pad` v5 JSON**: same files as tablet/desktop, moved by card or `Shared:`. Must follow future format bumps                                                                                                                                                                                                                                                                                    |
| Saving        | **Projects drawer, autosave as a setting (off by default)**: each project is a `.c64pad` file in a projects drawer (default `C64-Pad/Projects`, set in prefs). Project > Save (Amiga+S); closing, opening or quitting asks to save. Settings > Autosave saves a moment after editing stops (too slow on a 030 with big projects to be the default, decided 2026-12-13). Open/Save As via ASL for files elsewhere |
| File fidelity | **Byte-identical** to the app's `exportProjectFile` (key order, 2-space indent, base64). **v5 only**: older files are refused with a "resave in the app first" message                                                                                                                                                                                                                                           |
| Projects page | **List first** (name, program, date, asset counts); thumbnails arrive with each worksheet's renderer in phases 2-4                                                                                                                                                                                                                                                                                               |
| Limits        | **Full parity on loading** (bitmap charsets to 1024 tiles, maps to 1024×1024). New map and Resize stop at **256×256** on the Amiga (decided 2026-12-13 after the A1200 test: 1024×1024 is slow and far beyond a C64). Bigger maps from the app open, edit and can shrink. Memory-checked: clear "not enough memory" message, undo history trimmed first when low                                                 |
| Exports       | raw `.bin`, KickAss source, SpritePad `.spd`, CharPad `.ctm`, Koala `.kla`; must be **byte-identical** to the TS app's output (shared fixtures)                                                                                                                                                                                                                                                                  |
| Imports       | CharPad `.ctm`, Koala `.kla`. Aseprite not ported                                                                                                                                                                                                                                                                                                                                                                |
| Tracing       | Late phase, **via datatypes** (ILBM on 3.1, plus PNG/GIF/JPEG where those datatypes are installed), remapped to grey UI pens                                                                                                                                                                                                                                                                                     |
| Dropped       | Cloud sync, Run on C64 / `.prg` build (c64-ready can't run on Amiga), PNG export, Aseprite import                                                                                                                                                                                                                                                                                                                |
| Install       | Workbench install: LHA + Installer script + icons, **plus an entry in the AmigaVision launcher**                                                                                                                                                                                                                                                                                                                 |
| Dev loop      | Build on Linux, `make deploy` copies into `~/Amiberry/HardDrives/Shared` (= `Shared:` / `DH2:` in Amiberry). Never write into `AmigaVision.hdf` from the host                                                                                                                                                                                                                                                    |
| Real hardware | Amiberry day to day; real A1200 checks at **milestones**, when the machine is set up (not every phase)                                                                                                                                                                                                                                                                                                           |

#### Amiga architecture

- **`amiga/src/core/`** (now `native/core/`, shared with the 3DS port): portable C with no OS calls. Ported from `src/c64`, `src/export`, `src/import/{charpad,koala}` and `src/storage/project-file.ts`: model, v5 JSON read/write, encoders, undo history. Also compiled with host `gcc` for unit tests against the TS app's fixtures.
- **`amiga/src/os/`**: Intuition/graphics/GadTools/ASL/datatypes layer: screen and palette (16 C64 colours + UI pens), worksheet drawing, input, prefs (`ENVARC:C64-Pad.prefs`).
- One draw path for grids (pen fills per zoomed cell, dirty-rect redraws) so speed is measurable on the 030/25 early.

#### Amiga phases (each usable on its own)

0. **Toolchain + loop**: `amiga/` skeleton, Docker build, `make deploy` to `Shared:`, host-side core tests, CI build job. Ends with a window that opens on the Amiga.
1. **Shell**: screen-mode requester + prefs, palette, worksheet frame and tabs, menus, project list, open/save `.c64pad` v5, memory checks.
2. **Sprite Worksheet**: hires/MC, shared MC1/MC2, overlays, animation preview, X/Y expand, undo. _Real-hardware milestone (speed on 030/25)._
   - Done (2026-12-12): sprite core and undo, tested against the app; the worksheet (grid, pens, palette, tools with tooltips, data bytes, preview, strip, menus, choosing and playing an existing animation). Tested in Amiberry.
   - Outstanding, deferred to start phase 3 (do before phase 7):
     - Animation editor: create, name, speed, loop/ping-pong, add/remove/reorder frames (core functions exist in `sprites.c`; no UI yet).
     - "Overlay with sprite…": pair with an existing sprite (only "Add hi-res overlay" and "Separate" have UI).
     - Rename a sprite set (only new/duplicate/delete in the Sprite menu).
     - Sprite set thumbnails in the project page's asset column.
     - Sprite page low-res (narrow) layout.
     - Real-hardware milestone: speed on the 030/25, incl. drawing, project load and autosave time on a big project (Rainbow-Islands-CE, 370KB).
3. **Character Worksheet**: hires, MC, ECM, MC bitmap (to 1024 tiles), PETSCII starters, char attributes.
   - 3a. Character core, tested against the app (no screen work): `core/charset.c` from `c64/charset.ts` (mode changes with the app's colour clean-up, per-char colour and MC flag, bitmap screen colours, attributes and names, copy/swap/rotate, bitmap resize 256–1024), add/duplicate/delete charsets with the maps-using-it checks, undo for charsets. An edit script run by the app and the C code, compared byte for byte.
   - 3b. The worksheet screen: first move the parts shared with the sprite page (pixel grid, tool rail, pens/palette, tooltips, data bytes, title row) out of `sprite_page.c`. Then an 8×8 grid (4×8 MC), the charset sheet (16 per row; 256 chars ≈ 256×128 px in PAL hires; bitmap tiles beyond 256 scroll), pens per mode (ECM backgrounds, bitmap screen colours), tools incl. rotate (hires only).
   - 3c. Attributes (set per char, name values), mode switching with the maps warning, PETSCII starters, new/duplicate/delete/rename charsets, charset thumbnails on the project page; then the deferred sprite items and the real-A1200 speed check for phases 2 and 3.
     - Done in 3c so far: a dialog module (a text prompt and a list chooser), Chars menu (swap, attribute, name attribute, show attributes), Charset menu (mode with the maps warning, add/trim bitmap tiles, PETSCII, clear all, new with a starter set, duplicate, rename, delete moving maps to another charset), an Attr button in the title row, Rename sprite set. The A1200 speed check for the char sheet passed (a 256-char background change is fine); redraws no longer repaint the whole window.
     - Then: thumbnails on the project page (Settings > Show thumbnails, off by default) and the animation editor.
       - Anim button: choose None, an animation or New animation.
       - Edit opens a panel in place of the grid: speed, loop or ping-pong, frames to select, move and remove. Clicking a sprite in the strip adds a frame.
       - Rename, Delete and Done sit in the title row. Edits are undoable.
     - Then "Overlay with sprite..." (Sprite menu, a list of the sprites that can go on top).
     - Then the low-res (narrow) layout, for screens too narrow for the left column:
       - Menus: shorter titles (File, Set, Prefs) when the full ones run off the screen.
       - Sprites: an extra rail tool (P) swaps the grid for the left column (name, mode, pens, palette, preview). Pen swatches sit beside the grid; clicking the chosen one opens its colours.
       - Chars: Edit and Chars views (title button, Tab, or click the chosen char again). Edit has pen swatches beside the grid, with the mode row and palette below it.
     - Then Sprite > Notes... (a one-line prompt; line breaks from the app become spaces only if the notes are changed). Phase 3 is done apart from the real-A1200 speed check for sprites.
   - Decided in 3b: the sheet runs along the bottom at full width, 32 chars a row (16 if that doesn't fit), with room for 256 entries. Bitmap tiles past 256 page with < and >. In ECM it shows all 256 screen codes (the 64 chars on each background), where the app shows only the 64 chars. No see-through stipple: chars always have a real background colour. Exports/imports stay in phase 5; chars-with-maps checks wait for phase 4.
   - 3b also brought: a Chars menu (Swap with..., Load PETSCII, Clear all), plus Edit > Copy/Paste for a char's pixels, colour and attribute.
4. **Screen Worksheet**: maps to 1024×1024, brushes, Navigator, add/drop rows and columns, selection size readout.
   - 4a. Map core, tested against the app (no screen work): `core/charmap.c` from `c64/charmap.ts` (cells, fill rectangle, flood fill, copy/paste regions, drop rows, resize with the 9 anchors, blank char, bitmap cell colours, ECM codes), new/duplicate/rename/delete maps. A map edit script run by the app and the C code, compared byte for byte. Undo keeps only the changed run of a map's cells, as it does for a charset's bytes.
     - Done (2026-12-12). Not copied from the app: a cell colour slot outside 1-3 is refused (the app writes it into the next cell).
   - 4b. The worksheet screen:
     - Map view with zoom and scrolling (scroll bars, cursor keys, Hand tool).
     - The char sheet along the bottom (shared with the char page) picks the brush; ECM background row.
     - Tools: paint, erase, fill, pick, select. Grid on/off. Blank char.
     - Map menu: new (name, size, charset), duplicate, rename, delete, switch charset (matching chars), next/previous map.
     - One undo step per stroke: begin on mouse down, commit on mouse up, so a big map isn't copied for every cell.
     - First cut done (2026-12-12), untested in Amiberry: cells are drawn from a cache of rendered codes (an off-screen bitmap of up to 96KB chip, blitted; pixel runs without it). Selecting shows the area and its size; what to do with it is 4c.
   - 4c. Selection and brushes:
     - Selection readout (size and position). Use as brush, clear area, drop rows.
     - Edit > Copy/Paste of a region. Brushes tile on a grid from where the stroke started (as the app).
     - Resize with an anchor (add and drop rows and columns). Navigator (a small whole-map view to move around).
     - Bitmap cell colours (the Colour tool). Rulers.
     - Speed check on the A1200: a big map (1024 wide) scrolls and paints.
     - Done (2026-12-13), tested in Amiberry:
       - Selection buttons in the brush row: Use as brush, Clear, Drop rows. Also in the Map menu, with B and Del.
       - Edit > Copy turns the selection into the brush. Edit > Paste stamps the brush at the selection, else under the pointer.
       - Block brushes tile from where the stroke started.
       - Map > Resize map... asks for a size, then where the content stays (9 anchors).
       - Colour tool (C, bitmap charsets only): its slot, palette and Char's own buttons replace the sheet. The right button gives a cell back the char's own colour.
       - Rulers (R): column numbers above the map, row numbers beside it. On by default except in the narrow layout.
       - Navigator (N): the whole map in place of the view, one pixel per cell in that char's commonest colour. Click or drag to place the view, and letting go returns to the map.
       - The status line shows the screen RAM address for cells on the first screen (40x25).
       - Not done: an outline under the pointer showing the brush's footprint (the app shows one).
     - A1200 check (2026-12-13): existing projects' maps are fine. A 1024×1024 map was slow but semi-usable, which led to the 256×256 cap and autosave off by default.
     - Also after the A1200 test: a zoom of 1/2 (8×4-pixel cells in PAL hires, so a whole 40×25 screen fits), and a startup splash. The splash shows the name in the C64 font, the 16 colours and a progress bar while the projects drawer is read. For now it waits for a click or key.
5. **Exports and imports**: bin, KickAss, `.spd`, `.ctm`, `.kla` (incl. lo/hi map tables); `.ctm` and `.kla` imports. Byte-identical tests.
   - 5a ✅ Export core (`core/export.c`): sprites (bin, KickAss, `.import` asm, `.spd`), charsets and maps (chars, colours, screen colours, attributes, lo/hi map tables, KickAss data or `.bin` imports), Koala and CharPad `.ctm` (v7, or v8 for wide tiles). The warnings match too. About 170 outputs from a second fixture project (`exports.c64pad`) are compared byte for byte with the app's.
   - 5b ✅ Import core (`core/import.c`): CharPad `.ctm` v5-v9 (prototype v8 included) and Koala `.kla`/`.koa`. Each read gives a plan with the app's facts, notes and errors. Building it adds the charset and map exactly as the app does. Tests cover 30 files, including the app's own `.ctm` and Koala exports read back, damaged and refused files, and the saved project after each import.
   - 5c Export and import UI, written and waiting for an Amiberry test.
     - Project > Export... (Amiga+E) acts on the worksheet's sprite set, charset or map. It has the app's formats and options (no PNG): sprite range and 64th byte, KickAss as raw bytes or `.bin` imports, the map's colour RAM, attributes and charset, and the Koala screen start (from the view, as the app does). Then an ASL save requester.
     - Amiga extras: KickAss with `.bin` imports can save the `.bin` files beside the `.asm`, named after it. Default file names are cut to 30 characters for FFS.
     - Project > Import CharPad project... / Import Koala picture...: an ASL requester, then what the file holds and what changes on the way in, and whether to add the map too. The new charset or map opens.
     - 5c tested in Amiberry. Saving KickAss with its .bin files hung the export window and crashed Amiberry on exit: a 4 KB stack overflowing under the ASL and DOS calls. Fixed with a 64 KB stack (libnix `__stack`).
     - The KickAss exports of charsets and maps, in the app and on the Amiga, are now complete KickAssembler programs: BasicUpstart, code that shows the charset or the map's top left screen, then the data. Checked with KickAss and VICE against the app's renderer, pixel for pixel, and on real exports by the user.
     - KickAss with `.bin` imports is now the default export for sprite sets, charsets and maps. The app saves one `.zip` holding the `.asm` and every `.bin` it imports (`platform/zip.ts`, stored, no dependency); the Amiga saves them in the chosen drawer. Sprites have a program too: the data at $2000 (VIC bank 0, 128 sprites at most), showing up to 8 of the range side by side with their colours, modes, expansion and overlays. Checked with KickAss and c64-ready, pixel for pixel, and byte for byte against the app through the fixtures.
6. **Extras**: tracing via datatypes, CD32 pad, wheel zoom polish.
   - 6a ✅ Tracing core (`core/tracing.c`), tested against the app (no screen work). 633 cases from the app's own code (`tracing.txt`), plus the sidecar round trip, the dither and the sampling tables:
     - Placement from `editor/tracing/placement.ts`: crop, size (1:1, width, height, fit, stretch, custom %), the 9 anchors, nudge, follow a map resize.
     - Char tracing from `char-tracing.ts`: the cells a char sits in, the pin first, shift to a cell, pins moved or dropped with a map's rows, pin a brush.
     - Sampling tables: which image pixel each screen pixel of a grid shows, worked out once per redraw. There's no FPU on the 030, so no floating point per pixel.
     - Settings saved in a sidecar file beside the project (`<project>.c64pad.traces`): per sprite and map, the image's path and its settings; per charset, the pins and how they show. The image stays where it is (not copied), as Amiga disks are small. The app keeps its tracings on the device too, never in projects.
   - 6b. Loading images with datatypes: ILBM on 3.1, PNG/GIF/JPEG where those datatypes are installed. Read as RGB (picture.datatype 43+) or bitmap plus colour map (3.1). Kept as 8-bit grey, shrunk on load past 640×512 to save memory.
   - 6c. Showing it: grey in the 5 free UI pens (11-15), opacity as an ordered dither, over the drawing or only on empty pixels. A Trace panel or menu per worksheet: load, remove, show/hide, size, anchor, nudge (cursor keys), crop, opacity, layer. Chars: step through the cells, pin.
   - 6b and 6c ✅ (`os/trace.c`, `ws_trace_area` in `ws.c`); loading tested in Amiberry:
     - A Trace menu on every worksheet in place of a panel: it works the same in the narrow layout. Load picture..., Remove, Show, Only under empty pixels, Opacity (25-100%), Size (actual, fit width/height, fit inside, stretch, custom %), Place (9 anchors, which reset the nudge as in the app), Nudge... (and Alt+cursor, Shift for 8), Crop..., Reset placement.
     - Chars: the picture is the screen's. Next/Previous cell (Alt+right/left), Pin char to this cell, and the status line says which cell it's traced from. On the map, Pin chars in the selection pins each char to its cell (the app's Pin tool).
     - Tracings live in one file, `ENVARC:C64-Pad.traces`, keyed by asset id: a sidecar beside each project would pass FFS's 30-character names.
     - Drawing reads each screen row, puts grey in where the dither allows, and writes it back (ReadPixelLine8/WritePixelLine8). On the grids only inside cells, so the lines stay.
     - Loading: the 3.1 way first (the picture's planes and colours, HAM/EHB too), picture.datatype 43's RGB only for true colour. Laying a picture out in V43 mode with no screen crashed 43.41 on AGA.
     - The navigator shows the trace too. Undo and redo of a resize or dropped rows move the trace, the pins and the view with the content (the map page notes those steps by `undo_step_seq`, as the app's map-shift.ts does). Tested in Amiberry.
     - Test pictures: `Shared:C64-Pad/Samples/Trace/` (a Round 8-1 screen, the whole map at 320x2048 to test shrinking, Zen-chan at 4x).
   - 6d ✅ Wheel zoom polish on every worksheet (wheel scrolls, Ctrl+wheel zooms at the pointer), then the CD32 pad (lowlevel.library): d-pad moves a cursor over the grid, red paints, blue erases, shoulders change pen.
     - Tested in Amiberry (the pad's d-pad and buttons). Wheel: the map scrolls (Shift: sideways), Ctrl+wheel zooms keeping the cell under the pointer; over the map's chars it scrolls them a row. The char page steps a char (a row over the sheet), the sprite page a sprite (a frame in an animation), stopping at the ends.
     - CD32 pad (`os/pad.c`): polled at 50 Hz with ReadJoyPort on port 2, it moves the real pointer (IECLASS_NEWPOINTERPOS) and presses the real buttons (IECLASS_RAWMOUSE) through input.device, so strokes, tips and readouts need nothing new. D-pad a cell at a time on a grid (repeats when held), a few pixels off it; while drawing it stays on the grid, and on the map scrolls at the view's edge. Red: left button, blue: right (erase), shoulders: pen (map: brush char), green/yellow: Undo/Redo. A plain joystick works too: fire paints, a second button erases.
7. **Packaging**: LHA, Installer script, icons, AmigaVision launcher entry. _Real-hardware milestone (A1200 + TheA1200)._
   - Tested in Amiberry: installing, the icons, and project icons that open their project. `make lha` builds `build/C64-Pad.lha`; `make deploy-lha` unpacks it into `Shared:C64-Pad-Install` to try the installer.
   - The archive unpacks to a `C64-Pad` drawer (with its icon) holding the program, `ReadMe` (MultiView), `Install`, an empty `Projects` drawer and `Icons/` (the drawer and project icons the installer and program copy). It runs from there without installing.
   - Icons: classic OS 2/3.1 `.info` files in the Workbench's first 4 pens, drawn for hires pixels by `tools/make-icons.py` (a sheet with a sprite for the program, a page with a heart for projects, drawers, ReadMe, Install). They show on any 3.x Workbench, NewIcons and GlowIcons setups too.
   - Projects get icons: saving gives a `.c64pad` file an icon if it has none, from `PROGDIR:Icons/Project` with the program as its default tool (Settings > Save icons, on by default). Save under a new name moves the icon. Project names are cut to 18 characters so `<name>.c64pad.info` fits FFS's 30.
   - Starting with a project: a project icon double-clicked (or shift-clicked with C64-Pad's) or a file named in the Shell opens it.
   - Installer script (`dist/Install`, Commodore Installer 43): asks for the drawer to install into, makes `C64-Pad` there with its icon, copies the program, ReadMe and icons; the Projects drawer is made once and never touched again, so updating keeps projects. Warns when lowlevel.library 40 is missing (no pad).
   - AmigaVision: dropped from the installer. Tested in Amiberry: it wrote `C64-Pad.run`/`.txt` beside the main menu's own entries in `AGS:`, but the launcher (now AVS, with `.avs` menus and `AVS.conf.base`) didn't list it. The user will ask AmigaVision's maintainers whether they'd bundle C64-Pad themselves.

#### Amiga open questions

- ~~Default undo depth per asset on a 4 MB machine~~: decided in phase 2. 100 steps per asset (as the app), within a memory budget of 1/8 of free memory clamped to 64KB–1MB, oldest steps dropped first. A step keeps only the changed part (about 200 bytes for a pen stroke).

### 3DS Port:

- Port C64-Pad to the Nintendo 3DS as homebrew, reusing the Amiga port's portable C core. Brainstormed 2026-12-19 on branch `feature/3ds-port`.
- Goal: draw C64 sprites, charsets and screens on a handheld, with the stylus on the bottom screen and the preview on the top. Projects are the same `.c64pad` files as on the tablet, desktop and Amiga, so work moves freely between them.
- Scope matches the Amiga port: the three worksheets, undo, the Amiga's exports and imports, and tracing. Cloud and Run on C64 are left to the end, as nice-to-haves.
- Done when a C64-Pad project can be started, drawn and exported on a New 3DS, opened in the app with nothing lost, and released on itch alongside the other platforms.

#### 3DS decisions (agreed 2026-12-19)

- **Hardware**: softmodded New 2DS XL and New 3DS XL. Min spec is the New 3DS family (804 MHz, about 124 MB for apps in extended memory mode, C-stick, ZL/ZR). The old 3DS isn't a target, and the app doesn't check for it: the README says New 3DS only.
- **Shared core from the start**: `amiga/src/core/` moves to `native/core/`, built by both `amiga/` and `3ds/`. The Amiga build and its tests must stay green after the move.
- **Cloud**: dropped for now. A nice-to-have later if a way is found (the 3DS's old TLS is the problem; perhaps a small proxy or a local wifi transfer).
- **Toolchain**: devkitARM + libctru + citro2d, in the `devkitpro/devkitarm` Docker image behind `make`, as on the Amiga. Output a `.3dsx` for the Homebrew Launcher (a `.cia` maybe later). `EDITION=free|pro`.
- **Free and Pro**: as `docs/release.md`, following the Amiga's column (no PNG export, no Aseprite, no Run on C64 or cloud until they exist). Free's 5-project limit counts the `.c64pad` files in the projects folder.
- **Dev loop**: `3dslink` over wifi to the real consoles; the Azahar emulator for quick checks. CI builds the `.3dsx`.
- **Exports and imports**: the Amiga's set from the shared core: raw `.bin`, KickAss (with `.bin` imports saved beside the `.asm`), SpritePad `.spd`, CharPad `.ctm`, Koala `.kla`; imports of `.ctm` and `.kla`. Byte-identical to the app's. PNG export and Aseprite import are dropped, as on the Amiga.
- **File fidelity**: as on the Amiga. Saves are byte-identical to the app's `exportProjectFile`, and only v5 opens: older files are refused with a "resave in the app first" message.
- **Limits**: full parity on loading (bitmap charsets to 1024 tiles, maps to 1024×1024). New map and Resize stop at **256×256**, as on the Amiga. Memory-checked, with a clear "not enough memory" message and undo history trimmed first when low.
- **Run on C64**: a nice-to-have left to the end, through VICE 3DS (the user has it installed). The `.prg` is built as the app does it: the prebuilt viewer stubs (`stubs/*.asm`, already assembled in `src/emulator/stubs/*.gen.ts`) with the asset's data patched in, so no assembler is needed on the 3DS.

#### 3DS architecture

- **`native/core/`**: portable C (model, v5 JSON, undo, exports, imports, tracing), host-tested against the app's fixtures. Its tests, fixtures and generators (`gen-chargen.mjs`, `gen-palette.mjs`, `gen-fixtures.ts`) move with it, to `native/tests/` and `native/tools/`. File paths (prefs, tracings) come from the `os/` layer, not the core.
- **`3ds/src/os/`**: the libctru/citro2d layer: both screens, drawing, touch, buttons, the swkbd keyboard, SD files. The Amiga's `os/` pages are the reference for what each page does.
- **Screens**: bottom (320×240 touch, stylus) holds the grid, tool rail and pens; top (400×240) shows the preview/animation, char sheet, map Navigator, data bytes and status.
- **Buttons**: d-pad/circle pad move a cursor or scroll, C-stick pans/zooms, A paints, B erases, X/Y undo/redo, L/R change pen, ZL/ZR zoom, Start opens the menu, Select swaps the views. On the map page, Select brings the char sheet to the bottom screen to tap the brush char, then swaps back.
- **Storage**: `.c64pad` v5 files in `sdmc:/3ds/C64-Pad/Projects/`, byte-identical to the app, moved by SD card or FTP (ftpd). Prefs in `sdmc:/3ds/C64-Pad/C64-Pad.prefs` and tracings in `sdmc:/3ds/C64-Pad/C64-Pad.traces` (one file keyed by asset id, as on the Amiga). Autosave as a setting, decided after a speed check.

#### 3DS phases (each usable on its own)

Real-hardware checks are on the New 2DS XL and New 3DS XL, sent with `3dslink`. "A big project" means Rainbow-Islands-CE (370KB).

0. **Share the core** (move it, fix the Amiga Makefile, tests green; can be done before the hardware is ready). Then the `3ds/` skeleton: Docker build, a two-screen hello, the 3dslink loop, a CI job.
   - Acceptance:
     - `amiga/src/core/` is gone; the core, its tests, fixtures and generators are under `native/`. `make -C amiga test` passes and `make -C amiga lha` builds. The Amiga build runs in Amiberry and opens a project.
     - `make fixtures` still regenerates the fixtures from the app's code, with no changes to them.
     - `make -C 3ds` (Docker, nothing installed system-wide) builds `C64-Pad.3dsx`. It shows text on both screens on both consoles and in Azahar, and quits to the Homebrew Launcher with Start.
     - `make -C 3ds deploy` sends it with `3dslink`.
     - CI runs the core tests and builds both the Amiga and 3DS targets.
   - Done (2026-12-19). Tested on the New 2DS XL: `make deploy` found it through the Homebrew Launcher's NetLoader without `3DS_IP`, and everything rendered. Still to check: the New 3DS XL, Azahar, the Amiga build in Amiberry after the core fixes, and CI once pushed.
     - The core, its tests, fixtures, generators and `check-files.ts` are in `native/` with its own Makefile; `amiga/` compiles `../native/core` and passes `test`, `gen`, `fixtures` and `check-files` to it. The Amiga binary was byte-identical to the pre-move build.
     - The core on ARM (devkitARM's GCC 16, `-Werror`) needed three fixes, all also built for the Amiga and tested on the host: an enum range check (ARM's enums are unsigned), and `strncpy` cuts replaced by `c64_copy_cut` in `text.c`.
     - `3ds/`: `make` builds `build/3ds/C64-Pad.3dsx` in the pinned `devkitpro/devkitarm` image; `make deploy` runs 3dslink from the same image (`3DS_IP=` if needed). The hello shows the version, the model and free memory on top, and the core's default palette and a touch readout below; Start quits.
     - CI: a `native` job (generated files, core tests), and `amiga` and `3ds` build jobs that upload their builds.
1. **Shell**: project list, open/save, prefs, palette, memory checks.
   - Acceptance:
     - The project list shows the `.c64pad` files in the projects folder (name, program, date, asset counts), making the folder if it's missing.
     - A project from the app opens, and saved with no changes it is byte-identical to the original. Pre-v5 files are refused with the "resave in the app first" message.
     - New, rename (swkbd), save, save as and delete work. Closing, opening or quitting with changes asks to save.
     - Prefs survive a restart. The 16 C64 colours match the app's palette.
     - A project too big for memory gives the "not enough memory" message, not a crash.
     - Free stops at 5 projects with the Pro message; Pro has no limit.
   - Done (2026-12-19), tested on the New 2DS XL: Rainbow-Islands-CE (370KB) and Legend of Wilf from the app list and open; editing every field, save and don't save, rename, save a copy, delete, new, and settings kept after a restart. Not checked, by choice: the pre-v5 message (only the user's own dev files are pre-v5). Left to the end: `check-files` on files saved on the console, and the Free limit.
     - `os/ui.c` (immediate-mode drawing and touch on both screens, the worksheet colours, light and dark), `os/dialog.c` (ask, message, list chooser, swkbd), `os/files.c` (stdio on `sdmc:`, safe saves via `.tmp` as on the Amiga, the folder scan with the core's summaries), `os/project.c` (as the Amiga's `pages.c`), `os/pages.c`.
     - Projects page: the list on the bottom screen (tap to choose, tap again or A to open, drag to scroll), the chosen project's details on top. New, Delete, Menu.
     - Project page: name, program, date designed (checked as YYYY-MM-DD), notes (multi-line keyboard) and palette (a list) as rows to tap; on top the name, dates, the palette's 16 colours and the asset lists. X saves, B closes.
     - Start menu: save, save a copy (asks a name, carries on with the copy), rename, delete, close, new, settings (autosave, dark theme), about, quit. Closing from the HOME menu saves without asking.
     - The files are named after the project, as on the Amiga (renaming renames the file at the next save), up to 64 bytes, numbered when taken.
     - Saving stamps `updatedAt` as the app does, so a save with no changes differs from the original in that field only. Check files saved on the console with `make -C native check-files FILES_DIR=...`.
2. **Sprite Worksheet**.
   - Acceptance:
     - Hires and MC sprites, shared MC1/MC2, overlays, X/Y expand and the animation preview on the top screen, all as the app.
     - Drawing with the stylus and with the buttons (cursor, A/B, L/R pens). Undo/redo to 100 steps.
     - Add, duplicate, rename and delete sprite sets and sprites; the animation editor.
     - Saved, the project opens in the app with the edits and nothing else changed.
     - Speed check: drawing stays smooth, and a big project opens and saves in an acceptable time. Decides whether autosave is on by default.
   - 2a. The worksheet: grid, tools and transforms, pens and palette, mode and expand, undo/redo, the set's sprites, preview, copy/paste, sprite and sprite set actions.
     - Done (2026-12-19), tested on the New 2DS XL: drawing and erasing by stylus and by cursor with A/B, fill, every rail tool, Hi/MC, recolouring pens, X2/Y2, stepping sprites, saving; smooth. Thumbnails and preview first looked fuzzy (drawn at half pixels), fixed. Bottom: the Amiga's rail (draw, erase, fill, flips, shifts, invert, clear), the 24x21 grid (9 px cells), Hi/MC, pen swatches (tap the chosen one for its colour; the background pen's colour is only for viewing, as the app), X2/Y2, and Undo, Redo, previous/next sprite, Menu. Top: the set and sprite, the preview on a C64 screen (with its overlay), 12 of the set's sprites; Select swaps in the data bytes.
     - Buttons: d-pad or circle pad move a cursor, A draws (holding A and moving draws a line), B erases, L/R pen, X/Y undo/redo, ZL/ZR sprite, Select data bytes, Start the menu (rename, add, duplicate, delete, move, copy/paste pixels; choose, new, duplicate, rename, delete sprite sets; hex; save).
     - Pictures (grid, preview, thumbnails) are 32x32 GPU textures drawn scaled (`os/tex.c`), not a rectangle per pixel.
     - Undo: 100 steps per asset within 4 MB, cleared when the project closes. Autosave waits for a stroke to end.
   - 2b. Overlays in the grid (the partner drawn faded; add, pair, separate), the animation preview (choose and play), and the animation editor.
     - Done (2026-12-19), tested on the New 2DS XL: overlays, playing, making and editing animations (frames, loop/ping-pong). The partner's strength became a setting after the test (Settings > Sprite overlay strength, 20-80%, default 35; `overlay=` in the prefs, which the Amiga keeps but doesn't use). The grid shows the overlay partner at 35%, under or over the sprite as it is drawn; the menu has Add hi-res overlay, Overlay with sprite... and Separate overlay, and the top screen says which sprite is paired.
     - Menu > Animation... chooses None, an animation or New animation; Play/Stop, Edit, Rename, Delete. The preview plays it in PAL time (a step every `speed` 50 Hz frames, the 3DS counting in sixths), ping-pong without repeating the ends, as the Amiga.
     - Edit animation: the panel replaces the grid. Speed -/+ (with steps a second), Loop/Ping-pong, the frames (tap to select, which also shows its sprite; drag to scroll; a bar under the one playing), < Remove >. Add puts the sprite shown (ZL/ZR or < > change it) at the end, as the top-screen strip can't be tapped. Buttons: A add, B done, Left/Right frame, L/R move it, Up/Down speed, X/Y undo/redo.
3. **Character Worksheet**.
   - Acceptance:
     - Hires, MC, ECM and MC bitmap charsets (bitmap to 1024 tiles, Pro past 256), per-char colour and attributes, PETSCII starters, mode switching with the maps warning.
     - The char sheet on the top screen, with Select swapping it to the bottom to tap a char.
     - Add, duplicate, rename and delete charsets; copy, swap and rotate chars. Undo/redo.
     - Saved, the project opens in the app with the edits and nothing else changed.
   - Done (2026-12-19), tested on the New 2DS XL (`3ds/src/os/char_page.c`): rail tools, swap, copy/paste, Hi/MC and recolouring, attributes; smooth with the sheets drawn every frame. New charset/sprite set was hard to find in the worksheet menus, so the project page's menu has them too; making one is still to test.
     - Bottom: the rail (as the sprite page, with Rotate for hires chars), the 8x8 grid, this char's Hi/MC (in a multicolour set) or B0-B3 (ECM: the background shown; tap again to recolour it), pens as swatches (tap the chosen one to recolour; MC char colours 0-7, the rest greyed out), Attr and Charset buttons; undo, redo, < $41 >, Menu.
     - Top: charset and char, mode and colours, the char tiled (in ECM, on its four backgrounds with their codes), the data bytes with bits, and the charset at its own size, 32 a row (bitmap charsets show the 256 holding the selected tile).
     - Select (or Charset) puts the charset on the bottom, 16 a row at twice the size: tap to select, tap it again (or A/B/Select) to edit; d-pad moves, L/R page, drag scrolls. Copy, Paste, Swap (then pick the other char) and Edit. In ECM the 256 codes show, and picking one also shows its background.
     - Menu: copy/paste/swap, attribute and its name, show attributes on the sheet, charset mode (with the screens warning), add 256 tiles (Pro) and trim, clear all, load PETSCII, choose/new (blank or PETSCII)/duplicate/rename/delete (moving its screens to another) charset, hex, save, settings.
     - The sheets are drawn into two 512x256 textures (`tex_sheet`), every frame.
4. **Screen Worksheet**.
   - Acceptance:
     - A big project's maps (to 1024×1024) open, scroll, zoom and edit. New map and Resize stop at 256×256.
     - Paint, erase, fill, pick and select; block brushes; copy/paste of a region; drop rows; resize with the 9 anchors; bitmap cell colours; the Navigator on the top screen.
     - The brush char is picked by tapping it after Select brings the char sheet to the bottom screen.
     - One undo step per stroke.
     - Saved, the project opens in the app with the edits and nothing else changed.
     - Speed check: a 256×256 map scrolls and paints smoothly; a 1024×1024 one from the app is usable.
   - Done (2026-12-19), tested on the New 2DS XL (`3ds/src/os/map_page.c`): big screens open, scroll (circle pad), zoom and paint smoothly, the navigator follows, brush picking, selections (block brush, clear, drop rows), saving. Resize was hard to find in the long menu, so the screen's actions moved into their own list (Menu > Screen: resize, rename, new, delete...); resize and new screen are still to test.
     - Bottom: the map at zoom 1-4 (1: 8 pixels a cell, a whole 40-column screen across), then a bar: Paint, Erase, Fill, Pick, Select, Hand, Colour (bitmap), zoom out/in, grid, undo, redo, the brush, Menu.
     - The stylus uses the tool; Hand drags the view. Buttons: d-pad cursor (the view follows), A the tool (held, it draws or selects as the cursor moves), B erase (or deselect), circle pad scrolls, L/R zoom, ZL/ZR brush, X/Y undo/redo, Select or the brush button the charset, Start the menu.
     - Select (or the brush) swaps the map for the charset, 16 a row at twice the size: tap the brush char; the blank char is framed grey; Brush = blank.
     - Top: map, size, charset and blank char; the brush (or the Colour tool's colour); the cursor's cell and the selection's size; the navigator, the whole map in each char's commonest colour (a pixel a cell, every n-th of a big map), scaled to fit, the view framed.
     - Menu: Screen (resize, rename, new, duplicate, switch charset, choose, delete); with a selection, use or copy it as the brush (a block that tiles as you drag), clear it, drop its rows, deselect; paste the brush; brush as blank; the Colour tool's slot and colour; grid; choose/new/duplicate/rename/resize (9 anchors)/switch charset/delete screen. New and Resize stop at 256×256 (bigger maps from the app can shrink).
     - Drawing: the cells in view are written into a 512x256 texture at their own size each frame, from each code rendered once a frame, and drawn scaled. The navigator's picture is rebuilt every 2-6 frames.
     - Tracing's pins and paper don't follow resizes and row drops yet (phase 6).
5. **Exports and imports** UI.
   - Acceptance:
     - Every export the Amiga has (bin, KickAss with `.bin` imports, `.spd`, `.ctm`, `.kla`, with the same options) saves to the SD card. Files exported on the console are byte-identical to the app's for the fixture project.
     - `.ctm` and `.kla` imports show what the file holds and what changes, then add the charset (and map) as the app does.
     - Free has bin and KickAss; the rest show PRO and explain it.
   - Exports tested (2026-12-20) on the New 2DS XL: KickAss with .bins from each worksheet (a sprite set, two charsets, a screen with colours, attributes and its charset), SpritePad .spd and CharPad .ctm, fetched by FTP (ftpd), byte-identical to the app's code run on the same project; the .asm files assemble, and the app's CharPad importer reads the .ctm. Imports are parked, to test later (`3ds/src/os/export_ui.c`).
     - Export... in each worksheet's menu, for its sprite set, charset or screen: a form on the bottom screen (format; file name; sprite range and the 64th byte; KickAss raw bytes or .bin imports, and saving the .bins too; the screen's colour RAM, attributes and charset; the Koala start column and row, from the view as the app does), the format's description on the top. X or Save writes it. The formats, options and texts are the Amiga's; the files come from `core/export.c`.
     - No file requester: exports go to `sdmc:/3ds/C64-Pad/Exports` (made when needed), named project-asset plus the format's ending, which the File row changes (FAT's forbidden characters become -). Replacing a file asks first.
     - Import CharPad project... / Import Koala picture... (the project page's menu; CharPad also in the char page's): a list of the matching files in `3ds/C64-Pad/Imports` and `Exports`, then what the file holds and what changes on the top screen, and Charset + screen, Charset only or Cancel. The new charset or screen opens.
     - Free: SpritePad, Koala and CharPad exports and both imports show (Pro) and explain it.
6. **Extras**: tracing from PNG/JPEG on the SD card (stb_image).
   - Acceptance:
     - Load a PNG or JPEG from the SD card on each worksheet. Show/hide, opacity, over or under the drawing, size, place, nudge, crop, and per-cell pins for chars, as the Amiga's Trace menu.
     - Tracings survive a restart and follow map resizes and dropped rows (undo included).
     - A big image (e.g. 320×2048) loads without running out of memory. Pro only.
   - Done (2026-12-20), tested on the New 2DS XL (`3ds/src/os/trace.c`).
     - Pictures come from `sdmc:/3ds/C64-Pad/Pictures` (PNG, JPEG, BMP, GIF; a list of the folder, as there's no file requester), loaded with stb_image (vendored in `3ds/third_party/`, built without `-Werror`). Kept in colour (the Amiga keeps grey for its palette), 4 bytes a pixel, shrunk a whole number of times past 2 megapixels or 4096 on a side; files past 16 megapixels are refused. Two pictures are kept loaded.
     - Drawn as a texture with alpha (the opacity), sampled a screen pixel at a time with the core's placement sums, as the Amiga; rebuilt only when the placement, view or "under" mask changes. Sprite: under means behind the sprite's pixels. Char: under means on the background's pixels. Screen: under means on cells holding the blank char. The navigator shows it too.
     - Menu > Tracing... on the sprite and screen pages: load (Pro), show/hide, over/under, opacity 25-100%, size (the Amiga's six, custom in percent), place (9 anchors), nudge, crop (four numbers on the keyboard), reset, remove. Nudge is a mode: drag the picture with the stylus or move it with the d-pad (R held: 8), A when done; the top screen says where it is.
     - Char page: Menu > Tracing... (show, under, opacity, next/previous cell, pin/unpin); the top screen says which cell it is traced from. The screen page's menu pins a selection's chars.
     - The tracings file is `sdmc:/3ds/C64-Pad/C64-Pad.traces`, the Amiga's format. Resizes and dropped rows move the picture and the pins, through undo and redo (the Amiga's shift log).
7. **Packaging**: icon and banner (smdh), README, itch upload with a `-3DS` suffix.
   - Acceptance:
     - The `.3dsx` shows its icon, name and author in the Homebrew Launcher.
     - The README covers installing, the projects folder, moving files by SD card or FTP, the buttons, and New 3DS only.
     - `scripts/release.sh` builds the Free and Pro 3DS zips and pushes them to itch with the other platforms (`docs/release.md` updated, with a 3DS column in the Free/Pro table).
     - The user guide has a 3DS section.
   - Done (2026-12-20). Tested: the Pro zip, unpacked to the SD card's root over FTP, starts from the Homebrew Launcher on the New 2DS XL.
     - Icon: `3ds/assets/icon.png`, 48 px from `electron/icon.png`. The Homebrew Launcher shows "C64-Pad", "C64 sprite, charset and screen editor (Pro 1.0.0-rc.1)" and the author (the version and edition are passed into the Docker build). No banner: only a `.cia` shows one, and none is built.
     - `make -C 3ds zip`: `build/C64-Pad-<Edition>-<version>-3DS.zip` with `3ds/C64-Pad/C64-Pad.3dsx`, empty Projects, Pictures and Imports folders, and `ReadMe-C64-Pad-3DS.txt` (`3ds/dist/ReadMe.txt`: requirements, installing, folders, FTP, controls, saving, exports, tracing, settings files, licence).
     - `scripts/release.sh` builds the 3DS zips by default (`3ds` target); `scripts/itch-push.sh` pushes them to the `3ds-free` and `3ds-pro` channels. `docs/release.md` has the 3DS in the version notes, the Free/Pro table, building and channels.
     - The user guide's chapter 12, [C64-Pad on the 3DS](userguide/12-3ds.md), linked from the contents, Installing and the Amiga chapter. The PDF wasn't rebuilt here (Playwright's Chromium isn't installed on this machine).
8. **Nice-to-haves, last**: Run on C64 in VICE 3DS (build the viewer `.prg` in the core, save it to the SD card, then start VICE with it if it can be launched with a file, else open it from VICE by hand). Cloud, if a way is found.
   - Acceptance (Run on C64): the `.prg` built on the console is byte-identical to the app's for the fixture project and shows the asset in VICE 3DS. Pro only.
   - Run on C64 done (2026-12-20), tested on the New 2DS XL with VICE 3DS installed as a .cia: it starts VICE, which runs the program. Cloud not done.
     - Core: `native/core/run.c` ports the app's three viewer builders (sprites with the showcase, text charsets and maps, bitmap charsets and maps). The prebuilt stubs come from `src/emulator/stubs/*.gen.ts` as `core/stubs_data.c` (`tools/gen-stubs.mjs`, in `make gen`). `tools/gen-fixtures.ts` runs the app's builders on both fixture projects (103 cases: each sprite set with several selections, every animation and two backgrounds; each charset; each map from several starts, with rows and first row; cases the app refuses must return -1), and `tests/test_export.c` compares bytes.
     - 3DS (`3ds/src/os/run_c64.c`): Run on C64 in each worksheet's menu (Pro). It builds the .prg for the sprite set (the selected sprite, or its pair's base, with the chosen animation and background), the charset, or the screen from the view's start (as the app), and saves a copy in Exports.
     - VICE 3DS reads no command line, but at startup it autostarts the first `autostart.*` in `sdmc:/3ds/vice3DS-C64/default`, so the .prg is written there as `autostart.prg`. Then, if the user agrees, C64-Pad saves the project, exits and starts VICE: `3ds/vice3DS-C64/vice3DS-C64.3dsx` (or `3ds/vice3DS-C64.3dsx`) through Luma's homebrew loader (`hb:ldr`, as the Homebrew Launcher does), else the installed .cia (title 000400000FF4BA00) through the chainloader. With neither, it says where the .prg is.
     - VICE would autostart the file each time it starts, so C64-Pad leaves a note (`C64-Pad/vice-autostart`) and deletes its autostart.prg the next time C64-Pad starts. Another `autostart.*` of the user's own in VICE's folder is pointed out, as VICE may pick it.

9. **HOME menu version** (2026-12-24): `make -C 3ds cia` builds a `.cia` of the same program, title 000400000FC64D00 for Free and Pro alike, and `make deploy-cia` sends it to the SD card's `cias/` by FTP, to install with FBI. From the HOME menu, Run on C64 needs VICE 3DS's `.cia`: `hb:ldr` can only start a `.3dsx` from another one.
   - Acceptance: installs with FBI, shows its icon and banner, opens the projects in `3ds/C64-Pad`, saves on the HOME menu's Close, ZL/ZR work, and Run on C64 starts the installed VICE.
   - Not tested on a console yet. Not in `scripts/release.sh` or the user guide until it is.

#### Before release

- Rotate sprites (2026-12-27), in the app: a tool rail button opens a window with an angle, 0-359, and before and after pictures (`c64/rotate-sprite.ts`). Sampled 4 × 4 to a hires pixel, in screen proportions, so multicolour turns as it looks; quarter turns of hires and half turns of both are exact. An overlay pair turns together. Not on the 3DS or Amiga.
- Copy to another set (2026-12-27), in the app: sprites and animations from one sprite set to another in the project, or a new one (`c64/copy-sprites.ts`). Overlay pairs stay together. Bit pairs are rearranged to keep a sprite's colours when the other set's multicolours differ; when they can't be, the bytes stay and the dialog says so. The copy is an undo step in the other set. Not on the 3DS or Amiga.
- Import over a project already on the device (2026-12-27), in the app: Replace, Keep both or Cancel, with both dates and what would change or be deleted. A project carries `history`, the updatedAt of the versions that left a device (added on export and Save to cloud, the last 50; optional, so still format 5), and the C core keeps it. Replacing is called safe only when this device's version is in the file's history: dates aren't proof, as the 3DS has its own clock. A file with another name gets a warning, as the 3DS's and Amiga's Save a copy keep the project's id. An "(imported)" or "(cloud)" copy can go back into its original, found by `createdAt`. To test: export, edit on the 2DS with a build that keeps the history, and import.
- Insert rows (2026-12-22), in the app, the 3DS and the Amiga: the reverse of Drop rows. As many blank rows as are selected come in at the selection; the selected rows and those above move up. Greyed out unless that many rows at the top hold only the blank char. Pins follow, through undo and redo. To test on the 2DS and in Amiberry.

- Place sprites (2026-12-22), in the app: a tool on the Screen Worksheet that puts the project's sprites on a map, by char x, y, e.g. for enemy spawn positions. Kept with the map (`sprites`: id, setId, spriteId, x, y; no key when none, so still format 5) and moved by Drop rows, Insert rows and Resize. The shared C core keeps and moves them too, so the Amiga and 3DS don't lose them, but neither shows them on its Screen Worksheet yet. Not done: behaviours or other data per placed sprite, exports.
- Run on C64 with placed sprites (2026-12-22), in the app and (built by the C core, same bytes) on the 3DS: `stubs/map-sprites.asm` at $1000, called by both map viewers when the map has any. A raster multiplexer uses the 8 hardware sprites again down the screen; what doesn't fit is left out. Room for 128 placed sprites round the start screen, and for 96 different pictures (from $2800, the map after them) on text maps or 15 ($0c40-$0fff) on bitmap maps. One pair of sprite multicolours: those of the set with most sprites placed. Tested pixel by pixel against the app's own drawing on the emulator (`map-sprites.run.test.ts`).

#### 3DS open questions

- Can C64-Pad start VICE 3DS with a `.prg` to autostart? Answered: VICE ignores arguments but autostarts `autostart.*` from its folder; C64-Pad writes that and starts VICE through hb:ldr or the chainloader (phase 8).
- Cloud later: how, if at all.
- Is autosave on by default? Decided by the phase 2 speed check.
