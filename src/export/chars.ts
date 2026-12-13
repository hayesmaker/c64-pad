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
export function charsetBinsImport(
  cs: Charset,
  files: CharsetBins,
  { program = false }: { program?: boolean } = {},
): string {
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
        : program
          ? [
              `// Chars .bin: ${exportCharsetBin(cs).length} bytes; the VIC reads them at ${PROGRAM_CHARS} ($D018 in the code)`,
              ...charsAt(),
            ]
          : [
              `// Chars .bin: ${exportCharsetBin(cs).length} bytes; the VIC needs it on a $800 boundary`,
              '.align $800',
            ]),
      ...importBinary(`${prefix}_chars`, files.chars),
      ...(program && cs.mode !== 'bitmap' ? charsDone() : []),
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
  if (files.chars && cs.mode !== 'bitmap' && !program) {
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
  { program = false }: { program?: boolean } = {},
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
  if (copies.length && map.width === 40 && map.height === 25 && !program) {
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

function charsetSource(
  cs: Charset,
  prefix: string,
  program = false,
): Array<string> {
  const lines = registerLabels(cs, prefix)
  const data = exportCharsetBin(cs)
  lines.push(
    '',
    ...(cs.mode === 'bitmap'
      ? [
          `// ${data.length} bytes, 8 per tile; your code copies tiles into the bitmap`,
        ]
      : program
        ? [
            `// ${data.length} bytes; the VIC reads them at ${PROGRAM_CHARS} ($D018 in the code)`,
            ...charsAt(),
          ]
        : [
            `// ${data.length} bytes; the VIC needs it on a $800 boundary`,
            '.align $800',
          ]),
    `${prefix}_chars:`,
    ...byteLines(data, CHAR_BYTES, (i) => `char ${hex2(i)}`),
    ...(program && cs.mode !== 'bitmap' ? charsDone() : []),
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

/**
 * A KickAssembler program that shows the charset: register values, the
 * charset and its colours as data, and code to put them on the screen.
 */
export function exportCharsetKickAss(
  cs: Charset,
  { projectName }: { projectName: string },
): string {
  const prefix = asmLabel(cs.name, 'charset')
  return kickAssProgram(
    projectName,
    showCharset(cs, {
      chars: `${prefix}_chars`,
      colours: `${prefix}_colours`,
      screen: cs.mode === 'bitmap' ? `${prefix}_screen` : null,
    }),
    charsetSource(cs, prefix, true),
  )
}

/**
 * The KickAss tab's ".bin imports": a program that imports the charset's
 * .bin files (by file name) and shows the charset.
 */
export function charsetBinsProgram(
  cs: Charset,
  files: CharsetBins,
  { projectName }: { projectName: string },
): string {
  const prefix = asmLabel(cs.name, 'charset')
  const label = (file: string | undefined, name: string) =>
    file ? `${prefix}_${name}` : null
  return kickAssProgram(
    projectName,
    showCharset(cs, {
      chars: label(files.chars, 'chars'),
      colours: label(files.colours, 'colours'),
      screen: cs.mode === 'bitmap' ? label(files.screen, 'screen') : null,
    }),
    charsetBinsImport(cs, files, { program: true })
      .replace(/\n$/, '')
      .split('\n'),
  )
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
  const csPrefix = asmLabel(cs.name, 'charset')
  const wide = wideTiles(cs)
  const bitmap = cs.mode === 'bitmap'
  const perLine = Math.min(map.width, 40)
  const rowNote = (line: number) => {
    const linesPerRow = Math.ceil(map.width / perLine)
    const row = Math.floor(line / linesPerRow)
    return linesPerRow === 1 || line % linesPerRow === 0 ? `row ${row}` : ''
  }
  const lines = [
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
  if (charset) lines.push('', ...charsetSource(cs, csPrefix, true))
  return kickAssProgram(
    projectName,
    showMap(map, cs, {
      cells: `${prefix}_${wide ? 'lo' : 'data'}`,
      high: wide ? `${prefix}_hi` : null,
      colours: colours ? `${prefix}_colours` : null,
      screen: colours && bitmap ? `${prefix}_screen` : null,
      chars: charset ? `${csPrefix}_chars` : null,
      charColours: charset ? `${csPrefix}_colours` : null,
      charScreen: charset && bitmap ? `${csPrefix}_screen` : null,
    }),
    lines,
  )
}

/**
 * The KickAss tab's ".bin imports": a program that imports the map's .bin
 * files (and the charset's chars, `charsetChars`) and shows the map.
 */
export function mapBinsProgram(
  map: Charmap,
  cs: Charset,
  files: MapBins & { charsetChars?: string },
  { projectName }: { projectName: string },
): string {
  const prefix = asmLabel(map.name, 'map')
  const csPrefix = asmLabel(cs.name, 'charset')
  const bitmap = cs.mode === 'bitmap'
  const wide = wideTiles(cs)
  const label = (file: string | undefined, name: string) =>
    file ? `${prefix}_${name}` : null
  const data = mapBinsImport(map, cs, files, { program: true })
    .replace(/\n$/, '')
    .split('\n')
  if (files.charsetChars) {
    data.push(
      '',
      ...charsetBinsImport(cs, { chars: files.charsetChars }, { program: true })
        .replace(/\n$/, '')
        .split('\n'),
    )
  }
  return kickAssProgram(
    projectName,
    showMap(map, cs, {
      cells: label(files.map, wide ? 'lo' : 'data'),
      high: wide ? label(files.mapHigh, 'hi') : null,
      colours: label(files.colours, 'colours'),
      screen: bitmap ? label(files.screen, 'screen') : null,
      chars: files.charsetChars ? `${csPrefix}_chars` : null,
      charColours: null,
      charScreen: null,
    }),
    data,
  )
}

// ---- KickAssembler programs: BasicUpstart, code that shows the data, data

/** Where the VIC reads a text charset in the programs ($D018 = $1e). */
const PROGRAM_CHARS = '$3800'
/** Where the data starts: after the screen, charset and bitmap. */
const PROGRAM_DATA = '$4000'

/** The chars go at PROGRAM_CHARS; the data carries on after. */
const charsAt = () => [
  '.label chars_skipped = *',
  `* = ${PROGRAM_CHARS} "Charset"`,
]
const charsDone = () => ['* = chars_skipped "Data"']

/** Lines of code (indented) and labels (not). */
const asm = (...lines: Array<string>) =>
  lines.map((l) => (l.endsWith(':') || l.startsWith('!') ? l : `        ${l}`))

const setPtr = (zp: string, value: string) =>
  asm(`lda #<${value}`, `sta ${zp}`, `lda #>${value}`, `sta ${zp} + 1`)

const addPtr = (zp: string, n: number) =>
  asm(
    'clc',
    `lda ${zp}`,
    `adc #<${n}`,
    `sta ${zp}`,
    `lda ${zp} + 1`,
    `adc #>${n}`,
    `sta ${zp} + 1`,
  )

/** Calls fill: n bytes of value from address. */
const fillCall = (address: string, n: number, value: number, about: string) => [
  ...setPtr('dst', address),
  ...setPtr('len', String(n)),
  ...asm(`lda #${value}`, `jsr fill${about ? `  // ${about}` : ''}`),
]

/** Calls copy: n bytes from label to address. */
const copyCall = (from: string, address: string, n: number, about: string) => [
  ...setPtr('src', from),
  ...setPtr('dst', address),
  ...setPtr('len', String(n)),
  ...asm(`jsr copy  // ${about}`),
]

/** Sets the VIC up for the charset's mode, with its colour registers. */
function vicSetup(cs: Charset, chars: boolean): Array<string> {
  const r = charsetRegisters(cs)
  const bitmap = cs.mode === 'bitmap'
  const lines = asm(
    'sei',
    'lda #$36  // BASIC ROM out: the data may lie under it',
    'sta $01',
    `lda #${r.d021}  // background`,
    'sta $d020',
    'sta $d021',
  )
  if (cs.mode === 'multicolor' || bitmap) {
    lines.push(
      ...asm(
        `lda #${r.d022}  // multicolour 1`,
        'sta $d022',
        `lda #${r.d023}  // multicolour 2`,
        'sta $d023',
      ),
    )
  }
  if (cs.mode === 'ecm') {
    lines.push(
      ...asm(
        `lda #${r.d022}  // ECM background 1`,
        'sta $d022',
        `lda #${r.d023}  // ECM background 2`,
        'sta $d023',
        `lda #${r.d024}  // ECM background 3`,
        'sta $d024',
      ),
    )
  }
  const d011 = bitmap
    ? '$3b  // bitmap mode'
    : cs.mode === 'ecm'
      ? '$5b  // ECM'
      : '$1b  // text mode'
  const d016 =
    bitmap || cs.mode === 'multicolor' ? '$d8  // multicolour' : '$c8  // hires'
  const d018 = bitmap
    ? '$18  // screen $0400, bitmap $2000'
    : chars
      ? `$1e  // screen $0400, chars ${PROGRAM_CHARS}`
      : '$15  // screen $0400, the ROM chars (no charset in this export)'
  lines.push(
    ...asm(
      `lda #${d011}`,
      'sta $d011',
      `lda #${d016}`,
      'sta $d016',
      `lda #${d018}`,
      'sta $d018',
    ),
  )
  return lines
}

/** First char with no pixels set (of the ones the VIC shows), else 32. */
function blankCode(cs: Charset): number {
  for (let i = 0; i < charCount(cs); i++) {
    if (cs.data.subarray(i * 8, i * 8 + 8).every((b) => b === 0)) return i
  }
  return 32
}

interface CharsetLabels {
  chars: string | null
  colours: string | null
  screen: string | null
}

/** Code that shows the charset: 16 x 16 chars, or tiles cell by cell. */
function showCharset(cs: Charset, at: CharsetLabels) {
  const colours = exportCharColors(cs)
  if (cs.mode === 'bitmap') {
    const tiles = Math.min(codeCount(cs), SCREEN_WIDTH * SCREEN_HEIGHT)
    const lines = [
      ...vicSetup(cs, true),
      ...fillCall('$2000', 8000, 0, 'clear the bitmap'),
      ...fillCall('$0400', 1000, cs.screenColors[0], 'screen RAM'),
      ...fillCall('$d800', 1000, colours[0], 'colour RAM'),
    ]
    if (at.chars)
      lines.push(
        ...copyCall(
          at.chars,
          '$2000',
          tiles * 8,
          `tiles 0-${tiles - 1}, one per cell`,
        ),
      )
    if (at.screen)
      lines.push(...copyCall(at.screen, '$0400', tiles, 'their screen RAM'))
    if (at.colours)
      lines.push(...copyCall(at.colours, '$d800', tiles, 'their colour RAM'))
    return {
      about: `the charset's tiles ${tiles < codeCount(cs) ? `0-${tiles - 1} ` : ''}one per cell`,
      lines,
    }
  }
  const blank = blankCode(cs)
  const top = '$0400 + 4 * 40 + 12'
  return {
    about: 'the charset, 16 x 16 chars',
    lines: [
      ...vicSetup(cs, !!at.chars),
      ...fillCall('$0400', 1000, blank, 'clear the screen'),
      ...fillCall('$d800', 1000, colours[blank], 'and its colours'),
      ...setPtr('dst', top),
      ...setPtr('cdst', top.replace('$0400', '$d800')),
      ...asm('ldx #0  // screen code'),
      'grid:',
      ...asm('ldy #0'),
      'gridCell:',
      ...asm(
        'txa',
        'sta (dst),y',
        at.colours
          ? `lda ${at.colours},x  // its colour`
          : `lda #${colours[0]}  // (no colours in this export)`,
        'sta (cdst),y',
        'inx',
        'iny',
        'cpy #16',
        'bne gridCell',
      ),
      ...addPtr('dst', 40),
      ...addPtr('cdst', 40),
      ...asm('cpx #0', 'bne grid'),
    ],
  }
}

interface MapLabels {
  /** Screen codes, or the low bytes of tile numbers. */
  cells: string | null
  high: string | null
  colours: string | null
  screen: string | null
  chars: string | null
  /** The charset's tables, per code (not with wide tiles). */
  charColours: string | null
  charScreen: string | null
}

/** Code that shows the map's top left screen (40 x 25 cells at most). */
function showMap(map: Charmap, cs: Charset, at: MapLabels) {
  const cols = Math.min(map.width, SCREEN_WIDTH)
  const rows = Math.min(map.height, SCREEN_HEIGHT)
  const part = cols < SCREEN_WIDTH || rows < SCREEN_HEIGHT
  const about = `the map${map.width > cols || map.height > rows ? `'s top left ${cols} x ${rows} cells` : ''}`
  const colours = exportCharColors(cs)
  const blank = Math.min(map.blank, colours.length - 1)
  if (!at.cells) return { about, lines: vicSetup(cs, !!at.chars) }
  if (cs.mode !== 'bitmap') {
    const colour = at.colours
      ? [`lda (csrc),y  // its colour RAM`]
      : at.charColours
        ? ['tax', `lda ${at.charColours},x  // its char's colour`]
        : [`lda #${colours[blank]}  // (no colours in this export)`]
    return {
      about,
      lines: [
        ...vicSetup(cs, !!at.chars),
        ...(part
          ? [
              ...fillCall(
                '$0400',
                1000,
                blank,
                'clear the screen (the blank char)',
              ),
              ...fillCall('$d800', 1000, colours[blank], 'and its colours'),
            ]
          : []),
        ...setPtr('src', at.cells),
        ...(at.colours ? setPtr('csrc', at.colours) : []),
        ...setPtr('dst', '$0400'),
        ...setPtr('cdst', '$d800'),
        ...asm(`lda #${rows}`, 'sta count'),
        'row:',
        ...asm(`ldy #${cols - 1}`),
        'cell:',
        ...asm(
          'lda (src),y',
          'sta (dst),y',
          ...colour,
          'sta (cdst),y',
          'dey',
          'bpl cell',
        ),
        ...addPtr('src', map.width),
        ...(at.colours ? addPtr('csrc', map.width) : []),
        ...addPtr('dst', 40),
        ...addPtr('cdst', 40),
        ...asm('dec count', 'bne row'),
      ],
    }
  }
  // Bitmap: each cell's tile (8 bytes) into the bitmap, its colours.
  const wide = wideTiles(cs)
  const screenOf = (code: number) => cs.screenColors[code]
  const screen = at.screen
    ? ['lda (ssrc),y  // its screen RAM']
    : at.charScreen && !wide
      ? [
          'lda (src),y',
          'tax',
          `lda ${at.charScreen},x  // its tile's screen RAM`,
        ]
      : [`lda #${screenOf(blank)}  // (no screen RAM in this export)`]
  const colour = at.colours
    ? ['lda (csrc),y  // its colour RAM']
    : at.charColours && !wide
      ? [
          'lda (src),y',
          'tax',
          `lda ${at.charColours},x  // its tile's colour RAM`,
        ]
      : [`lda #${colours[blank]}  // (no colour RAM in this export)`]
  const tile = at.chars
    ? [
        ...asm(
          'lda (src),y  // tile number',
          'sta tile',
          at.high ? 'lda (hsrc),y' : 'lda #0',
          'sta tile + 1',
          'asl tile  // x 8',
          'rol tile + 1',
          'asl tile',
          'rol tile + 1',
          'asl tile',
          'rol tile + 1',
          'clc',
          'lda tile',
          `adc #<${at.chars}`,
          'sta tile',
          'lda tile + 1',
          `adc #>${at.chars}`,
          'sta tile + 1',
          'ldy #7',
        ),
        'tileByte:',
        ...asm('lda (tile),y', 'sta (bmp),y', 'dey', 'bpl tileByte', 'ldy col'),
      ]
    : []
  return {
    about,
    lines: [
      ...vicSetup(cs, true),
      ...fillCall('$2000', 8000, 0, 'clear the bitmap'),
      ...(part
        ? [
            ...fillCall('$0400', 1000, screenOf(blank), 'screen RAM'),
            ...fillCall('$d800', 1000, colours[blank], 'colour RAM'),
          ]
        : []),
      ...setPtr('src', at.cells),
      ...(at.high ? setPtr('hsrc', at.high) : []),
      ...(at.screen ? setPtr('ssrc', at.screen) : []),
      ...(at.colours ? setPtr('csrc', at.colours) : []),
      ...setPtr('bmp', '$2000'),
      ...setPtr('dst', '$0400'),
      ...setPtr('cdst', '$d800'),
      ...asm(`lda #${rows}`, 'sta count'),
      'row:',
      ...asm('ldy #0'),
      'cell:',
      ...asm('sty col'),
      ...tile,
      ...asm(...screen, 'sta (dst),y', ...colour, 'sta (cdst),y'),
      ...addPtr('bmp', 8),
      ...asm(
        'iny',
        `cpy #${cols}`,
        'beq rowDone',
        'jmp cell  // (too far to branch)',
      ),
      'rowDone:',
      ...addPtr('src', map.width),
      ...(at.high ? addPtr('hsrc', map.width) : []),
      ...(at.screen ? addPtr('ssrc', map.width) : []),
      ...(at.colours ? addPtr('csrc', map.width) : []),
      ...addPtr('dst', 40),
      ...addPtr('cdst', 40),
      ...(cols < SCREEN_WIDTH ? addPtr('bmp', (SCREEN_WIDTH - cols) * 8) : []),
      ...asm('dec count', 'beq shown', 'jmp row'),
      'shown:',
    ],
  }
}

/** The whole program: header, BasicUpstart, the code, then the data. */
function kickAssProgram(
  projectName: string,
  show: { about: string; lines: Array<string> },
  data: Array<string>,
): string {
  return [
    `// ${projectName} · made with C64-Pad`,
    `// A KickAssembler program: assemble and run it to see ${show.about}.`,
    '//     java -jar KickAss.jar <this file>',
    `// The code is at $0810, the data from ${PROGRAM_DATA}; the screen is at $0400.`,
    '',
    '.const src = $f7  // zero page pointers',
    '.const dst = $f9',
    '.const csrc = $fb',
    '.const cdst = $fd',
    '.const len = $22',
    '.const tile = $24',
    '.const bmp = $26',
    '.const hsrc = $28',
    '.const ssrc = $2a',
    '.const count = $2c',
    '.const col = $2d',
    '',
    'BasicUpstart2(start)',
    '',
    '* = $0810 "Code"',
    'start:',
    ...show.lines,
    'done:',
    ...asm('jmp done  // stay on this screen'),
    '',
    '// Fills len bytes from dst with A.',
    'fill:',
    ...asm('ldy #0', 'ldx len + 1', 'beq fillRest'),
    'fillPage:',
    ...asm(
      'sta (dst),y',
      'iny',
      'bne fillPage',
      'inc dst + 1',
      'dex',
      'bne fillPage',
    ),
    'fillRest:',
    ...asm('ldx len', 'beq fillDone'),
    'fillByte:',
    ...asm('sta (dst),y', 'iny', 'dex', 'bne fillByte'),
    'fillDone:',
    ...asm('rts'),
    '',
    '// Copies len bytes from src to dst.',
    'copy:',
    ...asm('ldy #0', 'ldx len + 1', 'beq copyRest'),
    'copyPage:',
    ...asm(
      'lda (src),y',
      'sta (dst),y',
      'iny',
      'bne copyPage',
      'inc src + 1',
      'inc dst + 1',
      'dex',
      'bne copyPage',
    ),
    'copyRest:',
    ...asm('ldx len', 'beq copyDone'),
    'copyByte:',
    ...asm('lda (src),y', 'sta (dst),y', 'iny', 'dex', 'bne copyByte'),
    'copyDone:',
    ...asm('rts'),
    '',
    `* = ${PROGRAM_DATA} "Data"`,
    ...data,
    '',
    '.errorif * > $d000, "The data runs past $CFFF: too much to load into a C64 with this program"',
    '',
  ].join('\n')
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
