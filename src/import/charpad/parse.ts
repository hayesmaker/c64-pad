/**
 * CharPad project files (.ctm), versions 5 to 9 (CharPad 2.0 to CharPad
 * Pro 3.x). Only what a charset and a char map need is read: the chars, their
 * colours and materials, the colour registers and the map. Files that use the
 * tile system are refused.
 *
 * Layouts, after "CTM" and the version byte:
 * - V5: D021, D022, D023, char colour, colouring method, flags (bit 0 tiles,
 *   bit 2 multicolour), chars - 1 (word), tiles - 1 (word), tile width,
 *   tile height, map width, map height (words); then the chars, an attribute
 *   per char (material << 4 | colour) and the map, a word per cell.
 * - V6: D021, D022, D023, char colour, colouring method, flags (bit 0
 *   multicolour, bit 1 tiles), then blocks.
 * - V7: D021-D024, char colour, colouring method, display mode, flags (bit 0
 *   tiles), then blocks.
 * - V8: display mode, colouring method, flags, D021-D024, 3 colours (4 in
 *   CharPad 2.8's prototype files), then blocks.
 * - V9: as V8 with the flexigrid size (2 words) and a byte after the flags.
 *
 * Blocks start $DA, $B0 + block number. V6-V7: chars (count - 1 word, then 8
 * bytes each), attributes, [tiles…], map (width, height words, then a word
 * per cell). V8-V9: chars, materials, colours (per-char colouring only: 1, 2
 * or 3 bytes per char by display mode), [tiles…], map.
 */

import { ImportFileError } from '../charset-import'

export class CharpadError extends ImportFileError {}

/** CharPad display modes. */
export type CtmDisplayMode =
  'hires' | 'multicolor' | 'ecm' | 'bitmap-hires' | 'bitmap-multicolor'

const DISPLAY_MODES: ReadonlyArray<CtmDisplayMode> = [
  'hires',
  'multicolor',
  'ecm',
  'bitmap-hires',
  'bitmap-multicolor',
]

export type CtmColouring = 'global' | 'tile' | 'char'
const COLOURINGS: ReadonlyArray<CtmColouring> = ['global', 'tile', 'char']

export interface CtmDoc {
  version: number
  displayMode: CtmDisplayMode
  colouring: CtmColouring
  /** $D021-$D024 (V5 and V6 have no $D024: 0). */
  registers: readonly [number, number, number, number]
  charCount: number
  /** 8 bytes per char. */
  chars: Uint8Array
  /** Material 0-15 per char. */
  materials: Uint8Array
  /**
   * Colours per char (from the header when colouring is global), 0-15:
   * - `ram`: colour RAM, the char colour in text modes and 11 in
   *   multicolour bitmap;
   * - `screenHigh`, `screenLow`: the screen RAM nibbles in bitmap modes:
   *   hires 1 and 0 (ink and paper), multicolour 01 and 10.
   */
  colours: { ram: Uint8Array; screenHigh: Uint8Array; screenLow: Uint8Array }
  map: { width: number; height: number; cells: Uint16Array }
}

class Reader {
  at = 0
  block = 0
  constructor(readonly bytes: Uint8Array) {}

  need(n: number) {
    if (this.at + n > this.bytes.length) {
      throw new CharpadError('The file ends too soon: is it complete?')
    }
  }
  byte(): number {
    this.need(1)
    return this.bytes[this.at++]
  }
  word(): number {
    return this.byte() | (this.byte() << 8)
  }
  take(n: number): Uint8Array {
    this.need(n)
    const out = this.bytes.slice(this.at, this.at + n)
    this.at += n
    return out
  }
  /** Checks the next block marker ($DA, $Bn). */
  marker() {
    const at = this.at
    const a = this.byte()
    const b = this.byte()
    if (a !== 0xda || b !== (0xb0 | (this.block & 0x0f))) {
      throw new CharpadError(
        `Block ${this.block} isn't where it should be (offset ${at}): the file may be damaged.`,
      )
    }
    this.block++
  }
  isMarker(at: number) {
    return this.bytes[at] === 0xda && (this.bytes[at + 1] & 0xf0) === 0xb0
  }
}

const TILES_REFUSED =
  "This project uses CharPad's tile system. Only projects without tiles (a charset and a char map) can be imported."

/** Reads a .ctm file, or throws a CharpadError saying why it can't. */
export function parseCtm(bytes: Uint8Array): CtmDoc {
  const r = new Reader(bytes)
  if (
    bytes.length < 4 ||
    bytes[0] !== 0x43 || // C
    bytes[1] !== 0x54 || // T
    bytes[2] !== 0x4d // M
  ) {
    throw new CharpadError('Not a CharPad project (.ctm) file.')
  }
  r.at = 3
  const version = r.byte()
  if (version < 5) {
    throw new CharpadError(
      `This is a CharPad version ${version} file, from before CharPad 2. Open it in a newer CharPad and save it again to import it.`,
    )
  }
  if (version > 9) {
    throw new CharpadError(
      `This is a CharPad version ${version} file; C64-Pad reads versions 5 to 9.`,
    )
  }
  return version === 5
    ? parseV5(r)
    : version <= 7
      ? parseV67(r, version)
      : parseV89(r, version)
}

function displayMode(value: number): CtmDisplayMode {
  if (value >= DISPLAY_MODES.length) {
    throw new CharpadError(`Unknown display mode ${value}.`)
  }
  return DISPLAY_MODES[value]
}

function colouring(value: number): CtmColouring {
  if (value >= COLOURINGS.length) {
    throw new CharpadError(`Unknown colouring method ${value}.`)
  }
  return COLOURINGS[value]
}

function readMap(r: Reader, width: number, height: number) {
  const cells = new Uint16Array(width * height)
  r.need(cells.length * 2)
  for (let i = 0; i < cells.length; i++) cells[i] = r.word()
  return { width, height, cells }
}

/** Colours for every char from one set (global colouring). */
function fill(count: number, ram: number, high = 0, low = 0) {
  return {
    ram: new Uint8Array(count).fill(ram & 15),
    screenHigh: new Uint8Array(count).fill(high & 15),
    screenLow: new Uint8Array(count).fill(low & 15),
  }
}

/** V5-V7 attributes: material in the high nibble, colour in the low. */
function fromAttributes(
  attributes: Uint8Array,
  method: CtmColouring,
  charColour: number,
) {
  const count = attributes.length
  const colours = fill(count, charColour)
  if (method === 'char') {
    attributes.forEach((a, i) => (colours.ram[i] = a & 15))
  }
  return { colours, materials: attributes.map((a) => a >> 4) }
}

function parseV5(r: Reader): CtmDoc {
  const registers = [r.byte(), r.byte(), r.byte(), 0] as const
  const charColour = r.byte()
  const method = colouring(r.byte())
  const flags = r.byte()
  if (flags & 1) throw new CharpadError(TILES_REFUSED)
  const charCount = r.word() + 1
  r.word() // tiles - 1
  r.byte() // tile width
  r.byte() // tile height
  const width = r.word()
  const height = r.word()
  const chars = r.take(charCount * 8)
  const { colours, materials } = fromAttributes(
    r.take(charCount),
    method,
    charColour,
  )
  return {
    version: 5,
    displayMode: flags & 4 ? 'multicolor' : 'hires',
    colouring: method,
    registers,
    charCount,
    chars,
    materials,
    colours,
    map: readMap(r, width, height),
  }
}

function parseV67(r: Reader, version: number): CtmDoc {
  const registers = [
    r.byte(),
    r.byte(),
    r.byte(),
    version === 7 ? r.byte() : 0,
  ] as const
  const charColour = r.byte()
  const method = colouring(r.byte())
  let mode: CtmDisplayMode
  let tiles: boolean
  if (version === 6) {
    const flags = r.byte()
    mode = flags & 1 ? 'multicolor' : 'hires'
    tiles = (flags & 2) !== 0
  } else {
    mode = displayMode(r.byte())
    tiles = (r.byte() & 1) !== 0
    if (mode === 'bitmap-hires' || mode === 'bitmap-multicolor') {
      throw new CharpadError(`Display mode ${mode} isn't known in version 7.`)
    }
  }
  if (tiles) throw new CharpadError(TILES_REFUSED)
  r.marker()
  const charCount = r.word() + 1
  const chars = r.take(charCount * 8)
  r.marker()
  const { colours, materials } = fromAttributes(
    r.take(charCount),
    method,
    charColour,
  )
  r.marker()
  const width = r.word()
  const height = r.word()
  return {
    version,
    displayMode: mode,
    colouring: method,
    registers,
    charCount,
    chars,
    materials,
    colours,
    map: readMap(r, width, height),
  }
}

function parseV89(r: Reader, version: number): CtmDoc {
  const mode = displayMode(r.byte())
  const method = colouring(r.byte())
  const flags = r.byte()
  if (version === 9) {
    r.word() // flexigrid width
    r.word() // flexigrid height
    r.byte()
  }
  const registers = [r.byte(), r.byte(), r.byte(), r.byte()] as const
  // CharPad 2.8's prototype V8 files have 4 header colours, in another order.
  const prototype =
    version === 8 && !r.isMarker(r.at + 3) && r.isMarker(r.at + 4)
  const base = r.take(prototype ? 4 : 3)
  if (flags & 1) throw new CharpadError(TILES_REFUSED)
  // Bytes per colour set, and which byte is colour RAM / screen high / low.
  const size = prototype
    ? 4
    : mode === 'bitmap-multicolor'
      ? 3
      : mode === 'bitmap-hires'
        ? 2
        : 1
  const [ramAt, highAt, lowAt] = prototype
    ? mode === 'bitmap-multicolor'
      ? [3, 1, 2]
      : mode === 'bitmap-hires'
        ? [1, 0, 3]
        : [3, 0, 0]
    : mode === 'bitmap-multicolor'
      ? [0, 2, 1]
      : mode === 'bitmap-hires'
        ? [0, 1, 0]
        : [0, 0, 0]

  r.marker()
  const charCount = r.word() + 1
  const chars = r.take(charCount * 8)
  r.marker()
  const materials = r.take(charCount).map((m) => m & 15)
  let colours = fill(charCount, base[ramAt], base[highAt], base[lowAt])
  if (method === 'char') {
    r.marker()
    const data = r.take(charCount * size)
    colours = {
      ram: new Uint8Array(charCount),
      screenHigh: new Uint8Array(charCount),
      screenLow: new Uint8Array(charCount),
    }
    for (let i = 0; i < charCount; i++) {
      colours.ram[i] = data[i * size + ramAt] & 15
      colours.screenHigh[i] = data[i * size + highAt] & 15
      colours.screenLow[i] = data[i * size + lowAt] & 15
    }
  }
  r.marker()
  const width = r.word()
  const height = r.word()
  return {
    version,
    displayMode: mode,
    colouring: method,
    registers,
    charCount,
    chars,
    materials,
    colours,
    map: readMap(r, width, height),
  }
}
