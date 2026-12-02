import { MAX_MAP_SIZE, createCharmap } from '@/c64/charmap'
import {
  CHARSET_BYTES,
  CHARSET_SIZE,
  CHAR_BYTES,
  charCount,
  createCharset,
} from '@/c64/charset'
import { COLOR_NAMES } from '@/c64/palette'
import type { Charmap } from '@/c64/charmap'
import type { Charset, CharsetMode } from '@/c64/charset'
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

/** What a CharPad project becomes, before it gets names and ids. */
export interface CtmImport {
  /** Why it can't be imported (nothing else is set then). */
  error?: string
  /** Changes on the way in, worth knowing. */
  notes: Array<string>
  mode: CharsetMode
  /** Chars that come in (at most 256). */
  chars: number
  hasMap: boolean
  build: (names: { charset: string; map: string }) => {
    charset: Charset
    map: Charmap | null
  }
}

/** Checks a parsed .ctm and says how it maps onto a charset and screen map. */
export function convertCtm(doc: CtmDoc): CtmImport {
  const notes: Array<string> = []
  const mode = MODES[doc.displayMode]
  const { width, height, cells } = doc.map
  const hasMap = width > 0 && height > 0
  const base = {
    notes,
    mode,
    chars: Math.min(doc.charCount, CHARSET_SIZE),
    hasMap,
  }
  const fail = (error: string): CtmImport => ({
    ...base,
    error,
    build: () => {
      throw new Error(error)
    },
  })

  if (width > MAX_MAP_SIZE || height > MAX_MAP_SIZE) {
    return fail(
      `The map is ${width}×${height}; screen maps can be at most ${MAX_MAP_SIZE}×${MAX_MAP_SIZE}.`,
    )
  }
  let highest = 0
  for (const c of cells) highest = Math.max(highest, c)
  if (highest >= CHARSET_SIZE) {
    return fail(
      `The map uses chars up to ${highest}; a charset holds 256 (0-255).`,
    )
  }
  if (doc.charCount > CHARSET_SIZE) {
    notes.push(
      `The file has ${doc.charCount} chars and the map uses only the first 256; chars 256-${doc.charCount - 1} are left out.`,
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
      const data = new Uint8Array(CHARSET_BYTES)
      data.set(doc.chars.subarray(0, count * CHAR_BYTES))
      const blank = createCharset()
      const colors = blank.colors.slice()
      const screenColors = blank.screenColors.slice()
      const attributes = new Uint8Array(CHARSET_SIZE)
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
            cells: Uint8Array.from(cells),
            blank: 0,
          })
        : null
      return { charset, map }
    },
  }
}

/** Chars the map uses (all the file's when there's no map). */
function usedChars(doc: CtmDoc): Array<number> {
  const limit = Math.min(doc.charCount, CHARSET_SIZE)
  if (doc.map.cells.length === 0) {
    return Array.from({ length: limit }, (_, i) => i)
  }
  const seen = new Set<number>()
  for (const c of doc.map.cells) if (c < limit) seen.add(c)
  return [...seen]
}

/** Usable chars in the charset's mode, for the preview. */
export function shownChars(result: CtmImport): number {
  return Math.min(result.chars, charCount(result.mode))
}

/** "level1.ctm" → "level1". */
export function ctmBaseName(fileName: string): string {
  return fileName.replace(/\.ctm$/i, '') || 'Imported'
}
