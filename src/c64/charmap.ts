import { MAX_BITMAP_TILES } from './charset'
import { newId } from './ids'
import { checkMapSprites, mapSprites, moveMapSprites } from './map-sprites'
import type { MapSprite } from './map-sprites'

export const MAX_MAP_SIZE = 1024
/** Visible text screen. */
export const SCREEN_WIDTH = 40
export const SCREEN_HEIGHT = 25

/**
 * A map of screen codes, any size; a 40×25 window of it is one C64 screen.
 * Codes are 0-255, or tile numbers up to MAX_BITMAP_TILES - 1 with a big
 * bitmap charset (the project checks they fit the map's charset). Colours
 * come from the charset (per-char colouring).
 */
export interface Charmap {
  readonly id: string
  readonly name: string
  readonly notes: string
  readonly charsetId: string
  readonly width: number
  readonly height: number
  /** Row-major screen codes, width × height. */
  readonly cells: Uint16Array
  /** Screen code the eraser writes (and new cells get): $00 unless changed. */
  readonly blank: number
  /**
   * Bitmap mode: colours set on cells over their char's own, 3 per cell
   * (pixel values 01, 10, 11), CELL_COLOR_NONE where the char's own shows.
   * Null until a cell is recoloured.
   */
  readonly cellColors: Uint8Array | null
  /** Sprites placed on the map (see map-sprites.ts); no key when none. */
  readonly sprites?: ReadonlyArray<MapSprite>
}

/** No colour set on the cell: the char's own shows. */
export const CELL_COLOR_NONE = 0xff

function checkSize(width: number, height: number) {
  for (const [label, v] of [
    ['Width', width],
    ['Height', height],
  ] as const) {
    if (!Number.isInteger(v) || v < 1 || v > MAX_MAP_SIZE) {
      throw new RangeError(`${label} ${v} outside 1-${MAX_MAP_SIZE}`)
    }
  }
}

/** Highest screen code / tile number a map can hold. */
export const MAX_CODE = MAX_BITMAP_TILES - 1

function checkCode(code: number) {
  if (!Number.isInteger(code) || code < 0 || code > MAX_CODE) {
    throw new RangeError(`Screen code ${code} outside 0-${MAX_CODE}`)
  }
}

export function createCharmap(
  init: Omit<Partial<Charmap>, 'cells'> &
    Pick<Charmap, 'charsetId'> & {
      /** Any numbers: maps from before format 5 stored bytes. */
      cells?: ArrayLike<number>
    },
): Charmap {
  const width = init.width ?? SCREEN_WIDTH
  const height = init.height ?? SCREEN_HEIGHT
  checkSize(width, height)
  const { sprites, ...rest } = init
  const placed = checkMapSprites(sprites, { width, height })
  const map: Charmap = {
    id: newId(),
    name: 'Map',
    notes: '',
    blank: 0,
    ...(placed.length > 0 ? { ...init, sprites: placed } : rest),
    cells: toCells(init.cells, width * height, init.blank ?? 0),
    // Maps from before bitmap mode (format 3) have none.
    cellColors: init.cellColors ?? null,
    width,
    height,
  }
  if (map.cells.length !== width * height) {
    throw new RangeError(`Map cells must have ${width * height} entries`)
  }
  if (map.cellColors) {
    if (map.cellColors.length !== width * height * 3) {
      throw new RangeError(
        `Map cell colours must have ${width * height * 3} entries`,
      )
    }
    for (const c of map.cellColors) {
      if (c > 15 && c !== CELL_COLOR_NONE)
        throw new RangeError(`Cell colour ${c} outside 0-15`)
    }
  }
  for (const c of map.cells) if (c > MAX_CODE) checkCode(c)
  checkCode(map.blank)
  return map
}

/** 16-bit cells: as given, converted (format 4 bytes), or all `fill`. */
function toCells(
  cells: ArrayLike<number> | undefined,
  length: number,
  fill: number,
): Uint16Array {
  if (!cells) return new Uint16Array(length).fill(fill)
  return cells instanceof Uint16Array ? cells : Uint16Array.from(cells)
}

function checkCoords(map: Charmap, x: number, y: number) {
  if (!Number.isInteger(x) || x < 0 || x >= map.width) {
    throw new RangeError(`x ${x} outside 0-${map.width - 1}`)
  }
  if (!Number.isInteger(y) || y < 0 || y >= map.height) {
    throw new RangeError(`y ${y} outside 0-${map.height - 1}`)
  }
}

export function getCell(map: Charmap, x: number, y: number): number {
  checkCoords(map, x, y)
  return map.cells[y * map.width + x]
}

/** Returns the same map when nothing changes. */
export function setCell(
  map: Charmap,
  x: number,
  y: number,
  code: number,
): Charmap {
  checkCoords(map, x, y)
  checkCode(code)
  const i = y * map.width + x
  if (map.cells[i] === code) return map
  const cells = map.cells.slice()
  cells[i] = code
  return { ...map, cells }
}

/**
 * Rows y..y + count - 1 taken out: the rows above move down to fill the gap
 * and `count` new rows at the top get the blank char and no cell colours.
 * The map keeps its size. Placed sprites move with their row, and those whose
 * top row is taken out go with it.
 */
export function dropRows(map: Charmap, y: number, count = 1): Charmap {
  if (
    !Number.isInteger(y) ||
    !Number.isInteger(count) ||
    count < 1 ||
    y < 0 ||
    y + count > map.height
  ) {
    throw new RangeError(
      `Rows ${y}-${y + count - 1} outside 0-${map.height - 1}`,
    )
  }
  const w = map.width
  const cells = new Uint16Array(map.cells.length).fill(map.blank)
  cells.set(map.cells.subarray(0, y * w), count * w)
  cells.set(map.cells.subarray((y + count) * w), (y + count) * w)
  let cellColors: Uint8Array | null = null
  if (map.cellColors) {
    cellColors = new Uint8Array(map.cellColors.length).fill(CELL_COLOR_NONE)
    cellColors.set(map.cellColors.subarray(0, y * w * 3), count * w * 3)
    cellColors.set(
      map.cellColors.subarray((y + count) * w * 3),
      (y + count) * w * 3,
    )
  }
  return moveMapSprites({ ...map, cells, cellColors }, map, (sx, sy) =>
    sy < y
      ? { x: sx, y: sy + count }
      : sy < y + count
        ? null
        : { x: sx, y: sy },
  )
}

/**
 * Whether `count` rows can be inserted at row y: there are rows above to
 * push up, and the top `count` rows, which are pushed off the map, hold only
 * the blank char and no placed sprites.
 */
export function canInsertRows(map: Charmap, y: number, count = 1): boolean {
  if (
    !Number.isInteger(y) ||
    !Number.isInteger(count) ||
    count < 1 ||
    y < 1 ||
    y + count > map.height
  ) {
    return false
  }
  return (
    map.cells.subarray(0, count * map.width).every((c) => c === map.blank) &&
    mapSprites(map).every((s) => s.y >= count)
  )
}

/**
 * The reverse of dropRows: `count` new rows at y..y + count - 1, with the
 * blank char and no cell colours. The rows that were there and those above
 * move up by `count`, over blank rows at the top (see canInsertRows). The
 * map keeps its size.
 */
export function insertRows(map: Charmap, y: number, count = 1): Charmap {
  if (!canInsertRows(map, y, count)) {
    throw new RangeError(`No room to insert ${count} rows at row ${y}`)
  }
  const w = map.width
  const end = (y + count) * w
  const cells = map.cells.slice()
  cells.copyWithin(0, count * w, end)
  cells.fill(map.blank, y * w, end)
  let cellColors: Uint8Array | null = null
  if (map.cellColors) {
    cellColors = map.cellColors.slice()
    cellColors.copyWithin(0, count * w * 3, end * 3)
    cellColors.fill(CELL_COLOR_NONE, y * w * 3, end * 3)
  }
  return moveMapSprites({ ...map, cells, cellColors }, map, (sx, sy) => ({
    x: sx,
    y: sy < y + count ? sy - count : sy,
  }))
}

/**
 * Resize with the old content's top-left cell landing at `at` in the new map
 * (negative cuts columns or rows off the start). New cells get `fill` (the
 * blank char) and no cell colours. Placed sprites move with the content;
 * those cut off are gone. Default: content stays at the top left.
 */
export function resizeCharmap(
  map: Charmap,
  width: number,
  height: number,
  {
    at = { x: 0, y: 0 },
    fill = map.blank,
  }: { at?: { x: number; y: number }; fill?: number } = {},
): Charmap {
  checkSize(width, height)
  checkCode(fill)
  if (!Number.isInteger(at.x) || !Number.isInteger(at.y)) {
    throw new RangeError(`Offset ${at.x}, ${at.y} is not whole cells`)
  }
  // Old columns sx0..sx1-1 land at at.x + sx; the same for rows.
  const sx0 = Math.max(0, -at.x)
  const sx1 = Math.min(map.width, width - at.x)
  const sy0 = Math.max(0, -at.y)
  const sy1 = Math.min(map.height, height - at.y)
  const cells = new Uint16Array(width * height).fill(fill)
  const cellColors = map.cellColors
    ? new Uint8Array(width * height * 3).fill(CELL_COLOR_NONE)
    : null
  for (let sy = sy0; sy < sy1 && sx0 < sx1; sy++) {
    const from = sy * map.width
    const to = (sy + at.y) * width + at.x
    cells.set(map.cells.subarray(from + sx0, from + sx1), to + sx0)
    cellColors?.set(
      map.cellColors!.subarray((from + sx0) * 3, (from + sx1) * 3),
      (to + sx0) * 3,
    )
  }
  return moveMapSprites(
    { ...map, width, height, cells, cellColors },
    map,
    (x, y) => ({ x: x + at.x, y: y + at.y }),
  )
}

/** Which of a bitmap cell's colours: 1 (01), 2 (10) or 3 (11, colour RAM). */
export type CellColorSlot = 1 | 2 | 3

/** The colour set on a cell for the slot, or null for the char's own. */
export function getCellColor(
  map: Charmap,
  x: number,
  y: number,
  slot: CellColorSlot,
): number | null {
  checkCoords(map, x, y)
  const c = map.cellColors?.[(y * map.width + x) * 3 + slot - 1]
  return c === undefined || c === CELL_COLOR_NONE ? null : c
}

/**
 * Set a slot's colour on the cells of a rectangle (clipped to the map);
 * null goes back to the char's own. Returns the same map when nothing changes.
 */
export function setCellColor(
  map: Charmap,
  x: number,
  y: number,
  slot: CellColorSlot,
  color: number | null,
  w = 1,
  h = 1,
): Charmap {
  if (color !== null && (!Number.isInteger(color) || color < 0 || color > 15))
    throw new RangeError(`Colour ${color} outside 0-15`)
  if (color === null && !map.cellColors) return map
  const { x0, y0, x1, y1 } = clip(map, x, y, w, h)
  const value = color ?? CELL_COLOR_NONE
  let out: Uint8Array | null = null
  for (let yy = y0; yy < y1; yy++) {
    for (let xx = x0; xx < x1; xx++) {
      const i = (yy * map.width + xx) * 3 + slot - 1
      const old = map.cellColors ? map.cellColors[i] : CELL_COLOR_NONE
      if (old === value) continue
      out ??=
        map.cellColors?.slice() ??
        new Uint8Array(map.width * map.height * 3).fill(CELL_COLOR_NONE)
      out[i] = value
    }
  }
  return out ? { ...map, cellColors: out } : map
}

export interface Region {
  readonly width: number
  readonly height: number
  readonly cells: Uint16Array
}

/** Rectangle clipped to the map; empty sizes give an empty region. */
function clip(map: Charmap, x: number, y: number, w: number, h: number) {
  const x0 = Math.max(0, x)
  const y0 = Math.max(0, y)
  const x1 = Math.min(map.width, x + w)
  const y1 = Math.min(map.height, y + h)
  return { x0, y0, x1, y1 }
}

export function fillRect(
  map: Charmap,
  x: number,
  y: number,
  w: number,
  h: number,
  code: number,
): Charmap {
  checkCode(code)
  const { x0, y0, x1, y1 } = clip(map, x, y, w, h)
  if (x0 >= x1 || y0 >= y1) return map
  const cells = map.cells.slice()
  for (let yy = y0; yy < y1; yy++)
    cells.fill(code, yy * map.width + x0, yy * map.width + x1)
  return { ...map, cells }
}

/** Copy a rectangle (clipped to the map). */
export function copyRegion(
  map: Charmap,
  x: number,
  y: number,
  w: number,
  h: number,
): Region {
  const { x0, y0, x1, y1 } = clip(map, x, y, w, h)
  const width = Math.max(0, x1 - x0)
  const height = Math.max(0, y1 - y0)
  const cells = new Uint16Array(width * height)
  for (let yy = 0; yy < height; yy++) {
    cells.set(
      map.cells.subarray(
        (y0 + yy) * map.width + x0,
        (y0 + yy) * map.width + x1,
      ),
      yy * width,
    )
  }
  return { width, height, cells }
}

/** Paste a region with its top-left at (x, y); parts outside the map are dropped. */
export function pasteRegion(
  map: Charmap,
  region: Region,
  x: number,
  y: number,
): Charmap {
  const cells = map.cells.slice()
  for (let ry = 0; ry < region.height; ry++) {
    for (let rx = 0; rx < region.width; rx++) {
      const mx = x + rx
      const my = y + ry
      if (mx >= 0 && my >= 0 && mx < map.width && my < map.height) {
        cells[my * map.width + mx] = region.cells[ry * region.width + rx]
      }
    }
  }
  return { ...map, cells }
}

/** ECM screen code: char 0-63 in the low bits, background 0-3 in the top two. */
export function encodeEcm(char: number, background: number): number {
  if (!Number.isInteger(char) || char < 0 || char > 63) {
    throw new RangeError(`ECM char ${char} outside 0-63`)
  }
  if (!Number.isInteger(background) || background < 0 || background > 3) {
    throw new RangeError(`ECM background ${background} outside 0-3`)
  }
  return (background << 6) | char
}

export function decodeEcm(code: number): { char: number; background: number } {
  checkCode(code)
  return { char: code & 63, background: code >> 6 }
}

export function setMapBlank(map: Charmap, blank: number): Charmap {
  checkCode(blank)
  return blank === map.blank ? map : { ...map, blank }
}

/** Flood-fill the 4-connected area of equal codes at (x, y) with `code`. */
export function floodFillMap(
  map: Charmap,
  x: number,
  y: number,
  code: number,
): Charmap {
  checkCoords(map, x, y)
  checkCode(code)
  const target = map.cells[y * map.width + x]
  if (target === code) return map
  const cells = map.cells.slice()
  const stack = [y * map.width + x]
  while (stack.length > 0) {
    const i = stack.pop()!
    if (cells[i] !== target) continue
    cells[i] = code
    const cx = i % map.width
    if (cx > 0) stack.push(i - 1)
    if (cx < map.width - 1) stack.push(i + 1)
    if (i >= map.width) stack.push(i - map.width)
    if (i + map.width < cells.length) stack.push(i + map.width)
  }
  return { ...map, cells }
}
