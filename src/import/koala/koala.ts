import {
  CELL_COLOR_NONE,
  SCREEN_HEIGHT,
  SCREEN_WIDTH,
  createCharmap,
} from '@/c64/charmap'
import { CHARSET_SIZE, CHAR_BYTES, createCharset } from '@/c64/charset'
import { ImportFileError } from '../charset-import'
import type { CharsetImport } from '../charset-import'

/**
 * Koala Painter pictures (.kla / .koa): a 2-byte load address (usually
 * $6000), 8000 bytes of bitmap, 1000 of screen RAM (01 colour in the high
 * nibble, 10 in the low), 1000 of colour RAM (11) and the background colour.
 * Files without the load address (10001 bytes) are read too.
 */

export class KoalaError extends ImportFileError {}

const CELLS = SCREEN_WIDTH * SCREEN_HEIGHT // 1000
const BITMAP_BYTES = CELLS * CHAR_BYTES // 8000
const DATA_BYTES = BITMAP_BYTES + CELLS + CELLS + 1 // 10001

export interface KoalaPicture {
  /** Null when the file has none. */
  loadAddress: number | null
  bitmap: Uint8Array
  screen: Uint8Array
  /** Colour RAM, 0-15 per cell. */
  colours: Uint8Array
  background: number
}

export function parseKoala(bytes: Uint8Array): KoalaPicture {
  let at: number
  if (bytes.length === DATA_BYTES + 2) at = 2
  else if (bytes.length === DATA_BYTES) at = 0
  else {
    throw new KoalaError(
      `A Koala picture is ${DATA_BYTES + 2} bytes; this file is ${bytes.length}. Packed (compressed) Koala files can't be imported.`,
    )
  }
  const take = (n: number) => {
    const out = bytes.slice(at, at + n)
    at += n
    return out
  }
  const loadAddress = at === 2 ? bytes[0] | (bytes[1] << 8) : null
  return {
    loadAddress,
    bitmap: take(BITMAP_BYTES),
    screen: take(CELLS),
    colours: take(CELLS).map((c) => c & 15),
    background: bytes[at] & 15,
  }
}

/**
 * The picture as a multicolour bitmap charset and a 40×25 screen map. Each
 * different 8×8 cell becomes a char, in the order they first appear. A char's
 * own colours are the ones most of its cells use; cells that differ get them
 * as cell colours, so the picture comes back exactly.
 */
export function convertKoala(pic: KoalaPicture): CharsetImport {
  const shapes = new Map<string, number>()
  const cells = new Uint16Array(CELLS)
  const order: Array<number> = [] // first cell of each char
  for (let i = 0; i < CELLS; i++) {
    const key = pic.bitmap
      .subarray(i * CHAR_BYTES, (i + 1) * CHAR_BYTES)
      .join(',')
    let code = shapes.get(key)
    if (code === undefined) {
      code = shapes.size
      shapes.set(key, code)
      order.push(i)
    }
    cells[i] = code
  }
  // At most 1000 different cells: always fits a bitmap charset (1024 tiles).
  const count = shapes.size
  const size = Math.max(count, CHARSET_SIZE)
  const base = {
    facts: ['Multicolour bitmap, 40×25 cells', `${count} different cells`],
    notes: [] as Array<string>,
    mode: 'bitmap' as const,
    chars: count,
    map: { width: SCREEN_WIDTH, height: SCREEN_HEIGHT },
  }
  if (count > CHARSET_SIZE) {
    base.notes.push(
      `The charset gets ${count} tiles, more than 256: its maps export tile numbers as low and high bytes.`,
    )
  }

  // Colours per cell, by slot: 01, 10, 11.
  const slot = (i: number, k: number) =>
    k === 0 ? pic.screen[i] >> 4 : k === 1 ? pic.screen[i] & 15 : pic.colours[i]
  // Each char's colours: the most common per slot over its cells.
  const tallies = Array.from({ length: count * 3 }, () =>
    new Array<number>(16).fill(0),
  )
  for (let i = 0; i < CELLS; i++) {
    for (let k = 0; k < 3; k++) tallies[cells[i] * 3 + k][slot(i, k)]++
  }
  const own = tallies.map((t) => t.indexOf(Math.max(...t)))
  let recoloured = 0
  const cellColors = new Uint8Array(CELLS * 3).fill(CELL_COLOR_NONE)
  for (let i = 0; i < CELLS; i++) {
    let differs = false
    for (let k = 0; k < 3; k++) {
      const c = slot(i, k)
      if (c !== own[cells[i] * 3 + k]) {
        cellColors[i * 3 + k] = c
        differs = true
      }
    }
    if (differs) recoloured++
  }
  if (recoloured > 0) {
    base.notes.push(
      `${recoloured} cell${recoloured === 1 ? ' uses' : 's use'} different colours from the other cells with the same pattern; ${recoloured === 1 ? 'it keeps them' : 'they keep them'} as cell colours.`,
    )
  }

  return {
    ...base,
    build: (names) => {
      const data = new Uint8Array(size * CHAR_BYTES)
      const blank = createCharset({ mode: 'bitmap', data })
      const colors = blank.colors.slice()
      const screenColors = blank.screenColors.slice()
      order.forEach((cell, code) => {
        data.set(
          pic.bitmap.subarray(cell * CHAR_BYTES, (cell + 1) * CHAR_BYTES),
          code * CHAR_BYTES,
        )
        screenColors[code] = (own[code * 3] << 4) | own[code * 3 + 1]
        colors[code] = own[code * 3 + 2]
      })
      const charset = createCharset({
        name: names.charset,
        mode: 'bitmap',
        data,
        colors,
        screenColors,
        background: pic.background,
      })
      const map = createCharmap({
        name: names.map,
        charsetId: charset.id,
        width: SCREEN_WIDTH,
        height: SCREEN_HEIGHT,
        cells,
        blank: 0,
        cellColors: recoloured > 0 ? cellColors : null,
      })
      return { charset, map }
    },
  }
}

/** "titles.kla" → "titles". */
export function koalaBaseName(fileName: string): string {
  return fileName.replace(/\.(kla|koa)$/i, '') || 'Imported'
}
