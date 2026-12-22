# Run and export

[User guide](README.md) › Run and export

Every editor has a **Run & export** button in its header. It offers two
things:

- **Run on C64**: see your work on a real (emulated) C64, straight away.
- **Export files**: save the data for your own programs, other C64 tools or
  sharing.

## Run on C64

Run on C64 is part of [Pro](00-installing.md#free-and-pro).

C64-Pad has a C64 emulator built in (**c64-ready**). Choose **Run on C64** and
tap **Run**: C64-Pad builds a small C64 program around your graphics and runs
it in a window over the worksheet. It works offline.

What you see depends on where you started:

| From                    | The C64 shows                                                                                                                                                                                      |
| ----------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| **Sprite Worksheet**    | The selected sprite large in the middle (with its overlay, if it has one), and the set's other sprites along the bottom. If an animation is selected, it plays, at its speed and in its play mode. |
| **Character Worksheet** | All 256 chars (or screen codes in ECM, or tiles in bitmap mode) as a 16 × 16 grid, in the charset's mode and colours. A bitmap charset of more than 256 tiles is 32 tiles wide, and scrolls.       |
| **Screen Worksheet**    | The map on the C64 screen. A bigger map starts on the part you're looking at on the worksheet, and scrolls with the **arrow keys** or the **on-screen joystick** (joystick port 2).                |

In the emulator window:

- **Save .prg** saves the program, to load in VICE or on real hardware.
- **Restart** runs it again from the start.
- **Close** (or **Esc**) goes back to the worksheet.

Sprites [placed on the map](06-screens.md#placing-sprites) are shown too, as
real C64 sprites, and scroll with it. That brings the C64's own limits:

- **8 side by side.** The program uses the 8 hardware sprites again further
  down the screen, but no more than 8 fit on the same rows. The rest are left
  out. A sprite with an overlay counts as two.
- **Overlaps.** Where two sprites overlap, the one in front isn't always the
  one in front on the worksheet.
- **Two shared multicolours.** All sprites on the screen share them. If you
  placed sprites from several sets, they all get the multicolours of the set
  with the most sprites placed.
- **Memory.** There's room for 128 placed sprites around the part you're
  looking at, and for 96 different ones on a text map or 15 on a bitmap map.
  C64-Pad tells you if some had to be left out. On a very big map, their
  pictures also leave a little less room for the map itself.

The emulator uses its own colour palette, so colours may look a little
different from your project's [palette](02-projects.md#colour-palette).

## Export files

Choose **Export files**, pick a format from the tabs, check the preview and
the file name and size, then tap **Save**, and choose where to save it.

KickAssembler and `.bin` files come with Free; the other formats
(SpritePad, CharPad, Koala and PNG) are [Pro](00-installing.md#free-and-pro).

Files are named after the project and the asset, e.g.
`My Game-Ships.bin`.

### Sprites

| Format        | What you get                                                                               |
| ------------- | ------------------------------------------------------------------------------------------ |
| **.bin**      | Raw bytes, 64 per sprite, ready for KickAssembler's `.import binary`.                      |
| **KickAss**   | KickAssembler source: labelled `.byte` rows with a picture of each row, and colour labels. |
| **SpritePad** | A SpritePad `.spd` file (version 1, which every SpritePad can read) with the whole set.    |
| **PNG**       | An image of the sprites, for sharing.                                                      |

Options:

- **Sprites**: **All**, **Current** (the selected sprite) or a **Range**
  (first to last).
- **64th byte**: each sprite is 63 bytes, padded to 64 so it sits on a
  64-byte boundary. Fill the 64th byte with **Zero pad** or with
  **SpritePad attributes** (the sprite's colour, multicolour, overlay and expand flags).
- **PNG**: the **scale**, how many **columns**, and the **background**
  (transparent or the screen colour).

SpritePad can only store an overlay on the very next sprite, and animations
as a run of neighbouring sprites (e.g. 4 to 7). Anything it can't store is
left out of the `.spd`, and the dialog tells you what.

### Charsets

| Format         | What you get                                                                                                              |
| -------------- | ------------------------------------------------------------------------------------------------------------------------- |
| **Chars .bin** | The charset as the VIC-II reads it, 8 bytes per char (2048 bytes; 512 in ECM). Load it on a $800 boundary.                |
| **Colours**    | 256 bytes: the colour RAM value for each screen code, a lookup table for filling $D800. Multicolour chars have bit 3 set. |
| **Screen**     | Bitmap charsets only: a byte of screen RAM per tile (01's colour in the high nibble, 10's in the low).                    |
| **Attributes** | 256 bytes: each screen code's [attribute](05-characters.md#char-attributes) (0 to 15), for game code.                     |

A bitmap charset of more than 256 tiles gives 8 bytes per tile in
**Chars .bin**, and a byte per tile in **Colours**, **Screen** and
**Attributes**.
| **KickAss** | KickAssembler source (see below). |
| **PNG** | An image of the whole charset, 16 chars per row, at the scale you choose. |

### Screen maps

| Format         | What you get                                                                                                                                      |
| -------------- | ------------------------------------------------------------------------------------------------------------------------------------------------- |
| **Map .bin**   | One byte per cell, row by row (width × height bytes). With more than 256 tiles: **Map lo** and **Map hi** (see below).                            |
| **Colours**    | Colour RAM for every cell, from each char's colour. Copy a screen's worth to $D800.                                                               |
| **Screen**     | Bitmap maps only: screen RAM for every cell, including cells with their own colours.                                                              |
| **Koala**      | Bitmap maps only: a Koala Painter picture (`.kla`, 10003 bytes). On a big map, it's the screen in view.                                           |
| **Attributes** | Each cell's attribute, row by row like the map.                                                                                                   |
| **KickAss**    | KickAssembler source with the map's size and rows. Tick to include **Colour RAM per cell**, **Attributes per cell** and the **charset**.          |
| **CharPad**    | A CharPad project (`.ctm` version 7) with the charset, each char's colour and material (attribute), and this map. Opens in CharPad 2.8 and later. |
| **PNG**        | An image of the whole map.                                                                                                                        |

A map whose bitmap charset has **more than 256 tiles** needs more than a
byte per cell, so its tile numbers come as two tables of a byte per cell:
**Map lo** (`-map-lo.bin`, the low bytes) and **Map hi** (`-map-hi.bin`,
0 to 3). The tile is `lo + hi × 256`. KickAss source has them as
`<map>_lo` and `<map>_hi`, and **CharPad** saves a `.ctm` version 8 in
CharPad's multicolour bitmap mode, keeping every tile and its colours.
Maps with 256 tiles or fewer stay one byte per cell.

### KickAssembler code

The **KickAss** tab has two styles:

- **Raw bytes**: everything in one source file as `.byte` rows, with labels
  and register values (`_d021` and so on).
- **.bin imports**: a short source file that `.import`s the `.bin` files
  (save each one from its own tab), with labels and example code.

On each `.bin` tab, **Show KickAss code to import the .bin** shows the lines
to load that file, with a **Copy** button.

For worked examples of loading exports in your own program, see
[Using sprite exports in KickAssembler](../kickass-sprites.md) and
[Using charset and map exports in KickAssembler](../kickass-chars.md).

---

Previous: [Tracing paper](07-tracing-paper.md) · Next:
[Moving projects between devices](09-moving-projects.md)
