import { MAX_MAP_SIZE, createCharmap } from '@/c64/charmap'
import {
  CHARSET_SIZE,
  CHAR_BYTES,
  MAX_BITMAP_TILES,
  createCharset,
} from '@/c64/charset'
import { COLOR_NAMES } from '@/c64/palette'
import { failedImport } from '../charset-import'
import type { CharsetMode } from '@/c64/charset'
import type { CharsetImport } from '../charset-import'
import type { CtmDisplayMode, CtmDoc } from './parse'

export const DISPLAY_MODE_LABELS: Record<CtmDisplayMode, string> = {
  hires: 'Hires text',
  multicolor: 'Multicolour text',
  ecm: 'ECM text (extended background colour)',
  'bitmap-hires': 'Hires bitmap',
  'bitmap-multicolor': 'Multicolour bitmap',
}

const MODES: Record<CtmDisplayMode, CharsetMode> = {
  hires: 'hires',
  multicolor: 'multicolor',
  ecm: 'ecm',
  'bitmap-hires': 'hires',
  'bitmap-multicolor': 'bitmap',
}

/** Checks a parsed .ctm and says how it maps onto a charset and screen map. */
export function convertCtm(doc: CtmDoc): CharsetImport {
  const notes: Array<string> = []
  const mode = MODES[doc.displayMode]
  const { width, height, cells } = doc.map
  const hasMap = width > 0 && height > 0
  const facts = [
    DISPLAY_MODE_LABELS[doc.displayMode],
    `${doc.charCount} chars, coloured ${doc.colouring === 'char' ? 'per char' : 'globally'}`,
  ]
  if (hasMap) facts.push(`Map of ${width}×${height} chars`)
  // A bitmap charset holds up to 1024 tiles; text modes 256 chars.
  const capacity = mode === 'bitmap' ? MAX_BITMAP_TILES : CHARSET_SIZE
  const base = {
    facts,
    notes,
    mode,
    chars: Math.min(doc.charCount, capacity),
    map: hasMap ? { width, height } : null,
  }
  const fail = (error: string) => failedImport(base, error)

  if (width > MAX_MAP_SIZE || height > MAX_MAP_SIZE) {
    return fail(
      `The map is ${width}×${height}; screen maps can be at most ${MAX_MAP_SIZE}×${MAX_MAP_SIZE}.`,
    )
  }
  let highest = 0
  for (const c of cells) highest = Math.max(highest, c)
  if (highest >= capacity) {
    return fail(
      mode === 'bitmap'
        ? `The map uses chars up to ${highest}; a bitmap charset holds ${capacity} (0-${capacity - 1}).`
        : `The map uses chars up to ${highest}; a ${mode === 'hires' && doc.displayMode === 'bitmap-hires' ? 'hires' : 'text'} charset holds 256 (0-255).`,
    )
  }
  if (doc.charCount > capacity) {
    notes.push(
      `The file has ${doc.charCount} chars and the map uses only the first ${capacity}; chars ${capacity}-${doc.charCount - 1} are left out.`,
    )
  }
  if (mode === 'bitmap' && base.chars > CHARSET_SIZE) {
    notes.push(
      `The charset gets ${base.chars} tiles, more than 256: its maps export tile numbers as low and high bytes.`,
    )
  }
  if (!hasMap) notes.push('The file has no map, so only the charset comes in.')

  const [d021, d022, d023, d024] = doc.registers.map((c) => c & 15)
  let background = d021
  if (doc.displayMode === 'bitmap-hires') {
    // C64-Pad has no hires bitmap: the ink is the char colour and the paper
    // (screen RAM low nibble) the background, which is one colour for all.
    const used = usedChars(doc)
    const counts = new Array<number>(16).fill(0)
    for (const c of used) counts[doc.colours.screenLow[c]]++
    background = counts.indexOf(Math.max(...counts))
    const others = used.filter((c) => doc.colours.screenLow[c] !== background)
    notes.push(
      `C64-Pad has no hires bitmap mode, so this comes in as hires chars: each char's ink is its colour, and the paper is the background (${COLOR_NAMES[background]}).`,
    )
    if (others.length > 0) {
      notes.push(
        `${others.length} char${others.length === 1 ? ' has' : 's have'} a different paper colour; ${others.length === 1 ? 'it shows' : 'they show'} on ${COLOR_NAMES[background]} instead.`,
      )
    }
  }

  return {
    ...base,
    build: (names) => {
      const count = base.chars
      const size = Math.max(count, CHARSET_SIZE)
      const data = new Uint8Array(size * CHAR_BYTES)
      data.set(doc.chars.subarray(0, count * CHAR_BYTES))
      const blank = createCharset({
        mode: mode === 'bitmap' ? 'bitmap' : 'hires',
        data,
      })
      const colors = blank.colors.slice()
      const screenColors = blank.screenColors.slice()
      const attributes = new Uint8Array(size)
      for (let i = 0; i < count; i++) {
        colors[i] =
          doc.displayMode === 'bitmap-hires'
            ? doc.colours.screenHigh[i]
            : doc.colours.ram[i]
        screenColors[i] =
          (doc.colours.screenHigh[i] << 4) | doc.colours.screenLow[i]
        attributes[i] = doc.materials[i]
      }
      if (mode === 'multicolor') {
        // Chars past the file's: hires, so no multicolour shows in them.
        for (let i = count; i < CHARSET_SIZE; i++) colors[i] &= 7
      }
      const charset = createCharset({
        name: names.charset,
        mode,
        data,
        colors,
        screenColors,
        attributes,
        background,
        multicolor1: d022,
        multicolor2: d023,
        ecmBackgrounds: [d022, d023, d024],
      })
      const map = hasMap
        ? createCharmap({
            name: names.map,
            charsetId: charset.id,
            width,
            height,
            cells: cells.slice(),
            blank: 0,
          })
        : null
      return { charset, map }
    },
  }
}

/** Chars the map uses (all the file's when there's no map). */
function usedChars(doc: CtmDoc): Array<number> {
  // Hires bitmap only: it comes in as hires chars, 256 of them.
  const limit = Math.min(doc.charCount, CHARSET_SIZE)
  if (doc.map.cells.length === 0) {
    return Array.from({ length: limit }, (_, i) => i)
  }
  const seen = new Set<number>()
  for (const c of doc.map.cells) if (c < limit) seen.add(c)
  return [...seen]
}

/** "level1.ctm" → "level1". */
export function ctmBaseName(fileName: string): string {
  return fileName.replace(/\.ctm$/i, '') || 'Imported'
}
