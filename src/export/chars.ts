import {
  CHARSET_SIZE,
  CHAR_BYTES,
  charCount,
  charsetSize,
  codeCount,
} from '@/c64/charset'
import { CELL_COLOR_NONE, SCREEN_HEIGHT, SCREEN_WIDTH } from '@/c64/charmap'
import { cellColorsOf, renderCharmap } from '@/c64/render'
import { asmLabel } from './sprites'
import type { Charmap } from '@/c64/charmap'
import type { Charset } from '@/c64/charset'
import type { IndexedImage } from '@/c64/render'

/**
 * Exports for charsets and maps. Byte layouts are those a C64 program uses
 * directly: the charset as the VIC reads it, colour RAM values per screen code
 * (bit 3 = multicolour), the map one screen code per cell, row by row.
 */

const hex2 = (n: number) => '$' + n.toString(16).padStart(2, '0')

/** VIC register values for the charset's mode ($D021-$D024). */
export function charsetRegisters(cs: Charset): {
  d021: number
  d022: number
  d023: number
  d024: number
} {
  if (cs.mode === 'ecm') {
    const [b1, b2, b3] = cs.ecmBackgrounds
    return { d021: cs.background, d022: b1, d023: b2, d024: b3 }
  }
  return {
    d021: cs.background,
    d022: cs.multicolor1,
    d023: cs.multicolor2,
    d024: 0,
  }
}

/**
 * The charset as the VIC reads it: 8 bytes per char, 256 chars (2048 bytes);
 * in ECM only the 64 shapes the VIC can show (512 bytes).
 */
export function exportCharsetBin(cs: Charset): Uint8Array {
  return cs.data.slice(0, charCount(cs) * CHAR_BYTES)
}

/**
 * Colour RAM value for each screen code 0-255 (a lookup table for drawing a
 * map): the char's colour, with bit 3 set for multicolour chars. In ECM a
 * code uses the colour of its shape (code & 63). A bitmap charset has one
 * per tile.
 */
export function exportCharColors(cs: Charset): Uint8Array {
  const out = new Uint8Array(codeCount(cs))
  for (let code = 0; code < out.length; code++) {
    out[code] = cs.colors[cs.mode === 'ecm' ? code & 63 : code] & 0x0f
  }
  return out
}

/**
 * Bitmap mode: screen RAM value for each char 0-255 (colour of 01 in the
 * high nibble, of 10 in the low one), a lookup table like the colours.
 */
export function exportCharScreenColors(cs: Charset): Uint8Array {
  return cs.screenColors.slice()
}

/**
 * Attribute (0-15) for each screen code 0-255, as a lookup table like the
 * colours; in ECM a code uses the attribute of its shape (code & 63).
 */
export function exportCharAttributes(cs: Charset): Uint8Array {
  const out = new Uint8Array(codeCount(cs))
  for (let code = 0; code < out.length; code++) {
    out[code] = cs.attributes[cs.mode === 'ecm' ? code & 63 : code] & 0x0f
  }
  return out
}

/** Whether any usable char has an attribute or any attribute is named. */
export function hasAttributes(cs: Charset): boolean {
  return (
    cs.attributes.subarray(0, charCount(cs)).some((a) => a !== 0) ||
    cs.attributeNames.some(Boolean)
  )
}

/** Attribute per map cell, one byte each, row by row like the map. */
export function exportMapAttributes(map: Charmap, cs: Charset): Uint8Array {
  const table = exportCharAttributes(cs)
  return Uint8Array.from(map.cells, (code) => table[code])
}

/**
 * Whether maps using the charset need two bytes per cell: a bitmap charset
 * of more than 256 tiles. Their tile numbers go in two tables, low bytes and
 * high bytes (tile = lo + hi * 256).
 */
export function wideTiles(cs: Charset): boolean {
  return charsetSize(cs) > CHARSET_SIZE
}

/** The low byte of each cell's code (the code itself up to 255). */
export function exportMapLow(map: Charmap): Uint8Array {
  return Uint8Array.from(map.cells, (code) => code & 0xff)
}

/** The high byte of each cell's tile number (wide tiles only). */
export function exportMapHigh(map: Charmap): Uint8Array {
  return Uint8Array.from(map.cells, (code) => code >> 8)
}

/** `.label`s for the named attributes (`<prefix>_attr_<name> = n`). */
function attributeLabels(cs: Charset, prefix: string): Array<string> {
  const taken = new Set<string>()
  const lines: Array<string> = []
  cs.attributeNames.forEach((name, v) => {
    if (v === 0 || !name) return
    let label = `${prefix}_attr_${asmLabel(name, String(v)).replace(/^_/, '')}`
    if (taken.has(label)) label = `${label}_${v}`
    taken.add(label)
    lines.push(`.label ${label} = ${v}  // ${name.replace(/[\r\n]/g, ' ')}`)
  })
  return lines
}

/** The .bin files of a charset to `.import binary`, by file name. */
export interface CharsetBins {
  chars?: string
  colours?: string
  /** Bitmap only. */
  screen?: string
  attributes?: string
}

const importBinary = (label: string, fileName: string) => [
  `${label}:`,
  `    .import binary "${fileName}"`,
]

/**
 * KickAssembler that pulls in a charset's .bin files with `.import
 * binary`, with its register values, attribute names and how to use them.
 */
export function charsetBinsImport(cs: Charset, files: CharsetBins): string {
  const prefix = asmLabel(cs.name, 'charset')
  const per = cs.mode === 'bitmap' ? 'per tile' : 'per screen code'
  // The registers go with the chars; a lone table needs only the name.
  const registers = registerLabels(cs, prefix)
  const lines = files.chars ? registers : registers.slice(0, 1)
  if (files.chars) {
    lines.push(
      '',
      ...(cs.mode === 'bitmap'
        ? [
            `// Chars .bin: ${exportCharsetBin(cs).length} bytes, 8 per tile; your code copies tiles into the bitmap`,
            `// (tile n is at ${prefix}_chars + n * 8)`,
          ]
        : [
            `// Chars .bin: ${exportCharsetBin(cs).length} bytes; the VIC needs it on a $800 boundary`,
            '.align $800',
          ]),
      ...importBinary(`${prefix}_chars`, files.chars),
    )
  }
  if (files.colours) {
    lines.push(
      '',
      `// Colours .bin: colour RAM value ${per}${cs.mode === 'multicolor' ? ' (8-15 = multicolour char)' : ''}`,
      ...importBinary(`${prefix}_colours`, files.colours),
    )
  }
  if (files.screen && cs.mode === 'bitmap') {
    lines.push(
      '',
      `// Screen .bin: screen RAM value ${per} (01 high nibble, 10 low nibble)`,
      ...importBinary(`${prefix}_screen`, files.screen),
    )
  }
  if (files.attributes) {
    lines.push(
      '',
      `// Attributes .bin: attribute (0-15, 0 = none) ${per}`,
      ...attributeLabels(cs, prefix),
      ...importBinary(`${prefix}_attributes`, files.attributes),
    )
  }
  if (files.chars && cs.mode !== 'bitmap') {
    lines.push(
      '',
      '// Point the VIC at the chars (bits 1-3 of $D018), within its 16K bank:',
      '//     lda $d018',
      '//     and #%11110001',
      `//     ora #((${prefix}_chars & $3fff) / $800) << 1`,
      '//     sta $d018',
    )
  }
  const tables = (
    [
      ['colours', 'colour RAM value'],
      ['screen', 'screen RAM value'],
      ['attributes', 'attribute'],
    ] as const
  ).filter(([t]) => files[t] && (t !== 'screen' || cs.mode === 'bitmap'))
  if (tables.length) {
    lines.push(
      '',
      `// The ${tables
        .map(([, what]) => what)
        .join(', ')
        .replace(
          /, ([^,]*)$/,
          ' and $1',
        )} of the ${cs.mode === 'bitmap' ? 'tile' : 'screen code'} in X:`,
      ...tables.map(([t]) => `//     lda ${prefix}_${t},x`),
    )
  }
  lines.push('')
  return lines.join('\n')
}

/** The .bin files of a map to `.import binary`, by file name. */
export interface MapBins {
  /** The codes; with wide tiles, their low bytes. */
  map?: string
  /** Wide tiles only: the high bytes. */
  mapHigh?: string
  colours?: string
  /** Bitmap only. */
  screen?: string
  attributes?: string
}

/**
 * KickAssembler that pulls in a map's .bin files with `.import binary`,
 * with its size and how to find a cell; a 40 x 25 map gets a loop that
 * copies it to the screen.
 */
export function mapBinsImport(
  map: Charmap,
  cs: Charset,
  files: MapBins,
): string {
  const prefix = asmLabel(map.name, 'map')
  const bitmap = cs.mode === 'bitmap'
  const lines = [
    `// Map "${map.name}", ${map.width} x ${map.height} cells; each table has one byte per cell, row by row`,
    `.label ${prefix}_width = ${map.width}`,
    `.label ${prefix}_height = ${map.height}`,
  ]
  const tables: Array<string> = []
  const table = (
    name: string,
    fileName: string | undefined,
    about: string,
    extra: Array<string> = [],
  ) => {
    if (!fileName) return
    tables.push(`${prefix}_${name}`)
    lines.push(
      '',
      about,
      ...extra,
      ...importBinary(`${prefix}_${name}`, fileName),
    )
  }
  const wide = wideTiles(cs)
  if (wide) {
    table(
      'lo',
      files.map,
      "// Map lo .bin: the low byte of each cell's tile number (tile = lo + hi * 256)",
    )
    table(
      'hi',
      files.mapHigh,
      "// Map hi .bin: the high byte of each cell's tile number",
    )
  } else {
    table(
      'data',
      files.map,
      `// Map .bin: the ${bitmap ? 'tile number' : 'screen code'} of each cell`,
    )
  }
  table('colours', files.colours, '// Colours .bin: colour RAM of each cell')
  if (bitmap)
    table(
      'screen',
      files.screen,
      '// Screen .bin: screen RAM of each cell (01 high nibble, 10 low nibble)',
    )
  table(
    'attributes',
    files.attributes,
    '// Attributes .bin: attribute (0-15, 0 = none) of each cell',
    attributeLabels(cs, asmLabel(cs.name, 'charset')),
  )
  if (tables.length) {
    lines.push(
      '',
      '// The byte for the cell at (column, row) is at',
      `//     ${tables[0]} + row * ${prefix}_width + column`,
    )
  }
  const copies = [
    [
      bitmap
        ? files.screen && `${prefix}_screen`
        : files.map && `${prefix}_data`,
      '$0400',
    ],
    [files.colours && `${prefix}_colours`, '$d800'],
  ].filter((c): c is [string, string] => !!c[0])
  if (copies.length && map.width === 40 && map.height === 25) {
    lines.push(
      '',
      `// Copy it to ${copies.map(([, to]) => to).join(' and ')} (1000 bytes each, 4 x 250):`,
      '//     ldx #0',
      '//     copy:',
      ...copies.flatMap(([from, to]) =>
        [0, 250, 500, 750].flatMap((o) => [
          `//     lda ${from}${o ? ` + ${o}` : ''},x`,
          `//     sta ${to}${o ? ` + ${o}` : ''},x`,
        ]),
      ),
      '//     inx',
      '//     cpx #250',
      '//     bne copy',
    )
  }
  lines.push('')
  return lines.join('\n')
}

/**
 * Screen codes, one byte per cell, left to right then top to bottom. With
 * wide tiles, the low bytes (exportMapHigh has the rest).
 */
export function exportMapBin(map: Charmap): Uint8Array {
  return exportMapLow(map)
}

/**
 * Colour RAM for every map cell (what goes to $D800 for a screen). In
 * bitmap mode, with the colours set on cells.
 */
export function exportMapColors(map: Charmap, cs: Charset): Uint8Array {
  if (cs.mode === 'bitmap') {
    return Uint8Array.from(map.cells, (_, i) => cellColorsOf(map, cs, i)[3])
  }
  const table = exportCharColors(cs)
  return Uint8Array.from(map.cells, (code) => table[code])
}

/**
 * Bitmap mode: screen RAM for every map cell (colour of 01 in the high
 * nibble, of 10 in the low one), with the colours set on cells.
 */
export function exportMapScreenRam(map: Charmap, cs: Charset): Uint8Array {
  return Uint8Array.from(map.cells, (_, i) => {
    const c = cellColorsOf(map, cs, i)
    return (c[1] << 4) | c[2]
  })
}

/** One screen of a bitmap map: 40 × 25 cells from `start` (clipped). */
export function bitmapScreen(
  map: Charmap,
  cs: Charset,
  start = { x: 0, y: 0 },
): { bitmap: Uint8Array; screen: Uint8Array; colours: Uint8Array } {
  const bitmap = new Uint8Array(SCREEN_WIDTH * SCREEN_HEIGHT * CHAR_BYTES)
  const screen = new Uint8Array(SCREEN_WIDTH * SCREEN_HEIGHT)
  const colours = new Uint8Array(SCREEN_WIDTH * SCREEN_HEIGHT)
  const x0 = Math.max(0, Math.min(start.x, map.width - SCREEN_WIDTH))
  const y0 = Math.max(0, Math.min(start.y, map.height - SCREEN_HEIGHT))
  for (let y = 0; y < Math.min(SCREEN_HEIGHT, map.height); y++) {
    for (let x = 0; x < Math.min(SCREEN_WIDTH, map.width); x++) {
      const i = (y0 + y) * map.width + x0 + x
      const o = y * SCREEN_WIDTH + x
      const code = map.cells[i]
      bitmap.set(
        cs.data.subarray(code * CHAR_BYTES, (code + 1) * CHAR_BYTES),
        o * CHAR_BYTES,
      )
      const c = cellColorsOf(map, cs, i)
      screen[o] = (c[1] << 4) | c[2]
      colours[o] = c[3]
    }
  }
  return { bitmap, screen, colours }
}

/**
 * A Koala Painter picture (load address $6000, bitmap, screen RAM, colour
 * RAM, background): one screen of a bitmap map, from `start`.
 */
export function exportKoala(
  map: Charmap,
  cs: Charset,
  start?: { x: number; y: number },
): Uint8Array {
  const { bitmap, screen, colours } = bitmapScreen(map, cs, start)
  const out = new Uint8Array(2 + 8000 + 1000 + 1000 + 1)
  out[0] = 0x00
  out[1] = 0x60
  out.set(bitmap, 2)
  out.set(screen, 8002)
  out.set(colours, 9002)
  out[10002] = cs.background
  return out
}

function byteLines(
  bytes: Uint8Array,
  perLine: number,
  comment?: (line: number) => string,
): Array<string> {
  const lines: Array<string> = []
  for (let i = 0; i < bytes.length; i += perLine) {
    const values = [...bytes.subarray(i, i + perLine)].map(hex2).join(',')
    const text = comment?.(i / perLine)
    const note = text ? `  // ${text}` : ''
    lines.push(`    .byte ${values}${note}`)
  }
  return lines
}

const MODE_NAME = {
  hires: 'hires',
  multicolor: 'multicolour',
  ecm: 'ECM (extended background colour)',
  bitmap: 'multicolour bitmap',
} as const

/** The charset's name, mode and register values as `.label`s. */
function registerLabels(cs: Charset, prefix: string): Array<string> {
  const r = charsetRegisters(cs)
  const lines = [
    `// Charset "${cs.name}", ${MODE_NAME[cs.mode]}`,
    `.label ${prefix}_d021 = ${r.d021}  // background`,
  ]
  if (cs.mode === 'bitmap') {
    lines.push(
      '// Bitmap: each char is an 8-byte tile for a cell of the bitmap;',
      '// 01 = screen RAM high nibble, 10 = low nibble, 11 = colour RAM.',
    )
  }
  if (cs.mode === 'multicolor') {
    lines.push(
      `.label ${prefix}_d022 = ${r.d022}  // multicolour 1`,
      `.label ${prefix}_d023 = ${r.d023}  // multicolour 2`,
    )
  }
  if (cs.mode === 'ecm') {
    lines.push(
      `.label ${prefix}_d022 = ${r.d022}  // ECM background 1`,
      `.label ${prefix}_d023 = ${r.d023}  // ECM background 2`,
      `.label ${prefix}_d024 = ${r.d024}  // ECM background 3`,
    )
  }
  return lines
}

function charsetSource(cs: Charset, prefix: string): Array<string> {
  const lines = registerLabels(cs, prefix)
  const data = exportCharsetBin(cs)
  lines.push(
    '',
    ...(cs.mode === 'bitmap'
      ? [
          `// ${data.length} bytes, 8 per tile; your code copies tiles into the bitmap`,
        ]
      : [
          `// ${data.length} bytes; the VIC needs it on a $800 boundary`,
          '.align $800',
        ]),
    `${prefix}_chars:`,
    ...byteLines(data, CHAR_BYTES, (i) => `char ${hex2(i)}`),
    '',
    `// Colour RAM value per screen code${cs.mode === 'multicolor' ? ' (8-15 = multicolour char)' : ''}`,
    `${prefix}_colours:`,
    ...byteLines(exportCharColors(cs), 16, (i) => `${hex2(i * 16)}-`),
  )
  if (cs.mode === 'bitmap') {
    lines.push(
      '',
      '// Screen RAM value per char (01 high nibble, 10 low nibble)',
      `${prefix}_screen:`,
      ...byteLines(exportCharScreenColors(cs), 16, (i) => `${hex2(i * 16)}-`),
    )
  }
  if (hasAttributes(cs)) {
    lines.push(
      '',
      '// Attribute (0-15, 0 = none) per screen code',
      ...attributeLabels(cs, prefix),
      `${prefix}_attributes:`,
      ...byteLines(exportCharAttributes(cs), 16, (i) => `${hex2(i * 16)}-`),
    )
  }
  return lines
}

/** KickAssembler source: register values, the charset and its colours. */
export function exportCharsetKickAss(
  cs: Charset,
  { projectName }: { projectName: string },
): string {
  const prefix = asmLabel(cs.name, 'charset')
  return [
    `// ${projectName} · made with C64-Pad`,
    ...charsetSource(cs, prefix),
    '',
  ].join('\n')
}

/**
 * KickAssembler source for a map: its size, the screen codes row by row,
 * optionally colour RAM per cell and the charset.
 */
export function exportMapKickAss(
  map: Charmap,
  cs: Charset,
  {
    projectName,
    colours = true,
    attributes = false,
    charset = true,
  }: {
    projectName: string
    colours?: boolean
    /** Attribute per cell (from each char's attribute). */
    attributes?: boolean
    charset?: boolean
  },
): string {
  const prefix = asmLabel(map.name, 'map')
  const perLine = Math.min(map.width, 40)
  const rowNote = (line: number) => {
    const linesPerRow = Math.ceil(map.width / perLine)
    const row = Math.floor(line / linesPerRow)
    return linesPerRow === 1 || line % linesPerRow === 0 ? `row ${row}` : ''
  }
  const lines = [
    `// ${projectName} · made with C64-Pad`,
    wideTiles(cs)
      ? `// Map "${map.name}", ${map.width} x ${map.height} cells; tile numbers in two tables, tile = lo + hi * 256`
      : `// Map "${map.name}", ${map.width} x ${map.height} chars, one screen code per cell`,
    `.label ${prefix}_width = ${map.width}`,
    `.label ${prefix}_height = ${map.height}`,
    '',
    ...(wideTiles(cs)
      ? [
          `${prefix}_lo:`,
          ...byteLines(exportMapLow(map), perLine, rowNote),
          '',
          `${prefix}_hi:`,
          ...byteLines(exportMapHigh(map), perLine, rowNote),
        ]
      : [`${prefix}_data:`, ...byteLines(exportMapLow(map), perLine, rowNote)]),
  ]
  if (colours) {
    lines.push(
      '',
      '// Colour RAM per cell (copy a screen of it to $D800)',
      `${prefix}_colours:`,
      ...byteLines(exportMapColors(map, cs), perLine, rowNote),
    )
    if (cs.mode === 'bitmap') {
      lines.push(
        '',
        '// Screen RAM per cell: colours of 01 (high nibble) and 10 (low)',
        `${prefix}_screen:`,
        ...byteLines(exportMapScreenRam(map, cs), perLine, rowNote),
      )
    }
  }
  if (attributes) {
    lines.push(
      '',
      '// Attribute (0-15, 0 = none) per cell',
      `${prefix}_attributes:`,
      ...byteLines(exportMapAttributes(map, cs), perLine, rowNote),
    )
  }
  if (charset)
    lines.push('', ...charsetSource(cs, asmLabel(cs.name, 'charset')))
  lines.push('')
  return lines.join('\n')
}

/**
 * A CharPad project (.ctm version 7, as CharPad Free 2.86 saves and every
 * later CharPad reads): the charset with a colour per char, no tiles, and the
 * map as char numbers. Layout from batchpad's docs/charpad.md. A bitmap
 * charset of more than 256 tiles is saved as version 8 in CharPad's
 * multicolour bitmap mode instead (see exportCharpadBitmapCtm).
 */
export function exportCharpadCtm(
  map: Charmap,
  cs: Charset,
): { bytes: Uint8Array; warnings: Array<string> } {
  if (wideTiles(cs)) return exportCharpadBitmapCtm(map, cs)
  const warnings: Array<string> = []
  const r = charsetRegisters(cs)
  const displayMode = { hires: 0, multicolor: 1, ecm: 2, bitmap: 1 }[cs.mode]
  if (cs.mode === 'bitmap') {
    warnings.push(
      'CharPad has no bitmap mode: saved as multicolour chars, without the screen RAM colours.',
    )
  }
  if (cs.mode === 'ecm') {
    warnings.push(
      'ECM needs CharPad 2.8 or later (Free 2.86 opens ECM as hires).',
    )
  }
  const colours = exportCharColors(cs)
  const attributes = exportCharAttributes(cs)
  const header = [
    ...[0x43, 0x54, 0x4d], // "CTM"
    7,
    r.d021,
    r.d022,
    r.d023,
    r.d024,
    1, // char colour when colouring per project (unused: per char)
    2, // colouring method: per char
    displayMode,
    0, // flags: tile system off
  ]
  const blocks: Array<Array<number>> = []
  const block = (data: Array<number>) =>
    blocks.push([0xda, 0xb0 | blocks.length, ...data])
  // Chars: count - 1 (word), then 8 bytes each. All 256, as CharPad keeps them.
  block([0xff, 0x00, ...cs.data])
  // Attribute per char: material (high nibble) and colour (low nibble).
  block([...colours].map((c, i) => (attributes[i] << 4) | c))
  block(ctmMapBlock(map))
  return { bytes: joinCtm(header, blocks), warnings }
}

/** Map block: width, height (words), then a word per cell. */
function ctmMapBlock(map: Charmap): Array<number> {
  const out = [
    map.width & 0xff,
    map.width >> 8,
    map.height & 0xff,
    map.height >> 8,
  ]
  for (const code of map.cells) out.push(code & 0xff, code >> 8)
  return out
}

function joinCtm(
  header: Array<number>,
  blocks: Array<Array<number>>,
): Uint8Array {
  const total = header.length + blocks.reduce((n, b) => n + b.length, 0)
  const bytes = new Uint8Array(total)
  bytes.set(header)
  let at = header.length
  for (const b of blocks) {
    bytes.set(b, at)
    at += b.length
  }
  return bytes
}

/**
 * A bitmap charset of more than 256 tiles as a CharPad version 8 project in
 * multicolour bitmap mode: every tile with its colour RAM (11) and screen RAM
 * colours (10, 01), its material, and the map. The same layout C64-Pad's
 * CharPad import reads.
 */
function exportCharpadBitmapCtm(
  map: Charmap,
  cs: Charset,
): { bytes: Uint8Array; warnings: Array<string> } {
  const warnings = [
    'Saved as a CharPad 2.8+ project (file version 8) in multicolour bitmap mode, as CharPad keeps more than 256 tiles.',
  ]
  if (map.cellColors?.some((c) => c !== CELL_COLOR_NONE)) {
    warnings.push(
      "CharPad has no colours per cell: cells keep their tile's own colours.",
    )
  }
  const size = charsetSize(cs)
  const header = [
    ...[0x43, 0x54, 0x4d], // "CTM"
    8,
    4, // display mode: multicolour bitmap
    2, // colouring method: per char
    0, // flags: tile system off
    cs.background,
    cs.multicolor1,
    cs.multicolor2,
    0,
    // Global colours (unused: per char): colour RAM, 10, 01.
    cs.colors[0],
    cs.screenColors[0] & 15,
    cs.screenColors[0] >> 4,
  ]
  const blocks: Array<Array<number>> = []
  const block = (data: Array<number>) =>
    blocks.push([0xda, 0xb0 | blocks.length, ...data])
  block([(size - 1) & 0xff, (size - 1) >> 8, ...cs.data])
  block([...cs.attributes])
  const colours: Array<number> = []
  for (let i = 0; i < size; i++)
    colours.push(cs.colors[i], cs.screenColors[i] & 15, cs.screenColors[i] >> 4)
  block(colours)
  block(ctmMapBlock(map))
  return { bytes: joinCtm(header, blocks), warnings }
}

/** The whole map as an image (8 × 8 px per cell). */
export function renderMapImage(map: Charmap, cs: Charset): IndexedImage {
  return renderCharmap(map, cs, {
    x: 0,
    y: 0,
    width: map.width,
    height: map.height,
  })
}
