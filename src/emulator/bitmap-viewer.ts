import { base64ToBytes } from '@/storage/bytes'
import { exportMapColors, exportMapScreenRam } from '@/export/chars'
import { bitmapViewerPrg } from './stubs/bitmap-viewer.gen'
import { CHARSET_SIZE, charsetSize } from '@/c64/charset'
import { placedForViewer, writeMapSprites } from './map-sprites'
import type { ViewerSprites } from './map-sprites'
import type { SpriteSet } from '@/c64/sprite-set'
import type { Charmap } from '@/c64/charmap'
import type { Charset } from '@/c64/charset'
import type { C64Color } from '@/c64/palette'

/** Memory layout shared with stubs/bitmap-viewer.asm. */
export const BITMAP_VIEWER = {
  LOAD: 0x0801,
  CONFIG: 0x0c00,
  /** Up to 8 KB of tiles. */
  TILES: 0x4000,
  /** The map after 256 tiles (2 KB), or after 1024 (8 KB). */
  MAP: 0x4800,
  BIG_MAP: 0x6000,
  SCREEN: 0x0400,
  BITMAP: 0x2000,
  /** The map's arrays may fill up to $cfff. */
  MAP_END: 0xd000,
  /** The images of placed sprites: what the VIC sees up to $0fff. */
  IMAGES: 0x0c40,
  MAX_IMAGES: (0x1000 - 0x0c40) / 64,
} as const

const SCREEN_W = 40
const SCREEN_H = 25

const OFFSET = {
  border: 0,
  background: 1,
  mapWidth: 2,
  viewWidth: 4,
  viewHeight: 5,
  maxScrollX: 6,
  maxScrollY: 8,
  startX: 10,
  startY: 12,
  screenOffset: 14,
  colourOffset: 16,
  screenAt: 18,
  bitmapAt: 20,
  mapAt: 22,
  highOffset: 24,
  hasSprites: 26,
} as const

export interface BitmapView {
  /** Tile (char) per cell, row by row. */
  cells: Uint16Array
  /** Screen RAM per cell (01 high nibble, 10 low). */
  screen: Uint8Array
  /** Colour RAM per cell (11). */
  colours: Uint8Array
  width: number
  height: number
  /** Where a map smaller than the screen goes; default top left. */
  centre?: boolean
  border?: C64Color
  /** Map column and row at the top left of the screen to start with. */
  start?: { x: number; y: number }
  /** Sprites placed on the map. */
  sprites?: ViewerSprites | null
}

const clamp = (n: number, max: number) =>
  Math.max(0, Math.min(max, Math.round(n)))

/**
 * Make a runnable PRG showing a bitmap map: the viewer stub with the tiles
 * and the map's tiles and colours, starting at `view.start`. Maps too big
 * for memory keep `rows` rows from `firstRow`, centred on the start screen.
 */
export function buildBitmapViewerPrg(
  cs: Charset,
  view: BitmapView,
): { prg: Uint8Array; rows: number; firstRow: number } {
  const { width } = view
  // More than 256 tiles: tile numbers need a high byte, in a fourth array,
  // and the tiles take up to 8 KB, so the map starts later.
  const big = charsetSize(cs) > CHARSET_SIZE
  const mapAt = big ? BITMAP_VIEWER.BIG_MAP : BITMAP_VIEWER.MAP
  const arrays = big ? 4 : 3
  const rows = Math.min(
    view.height,
    Math.floor((BITMAP_VIEWER.MAP_END - mapAt) / (arrays * width)),
  )
  if (rows < 1) throw new RangeError('The map is too wide for the viewer')
  const startY = clamp(view.start?.y ?? 0, view.height - 1)
  const firstRow = clamp(
    startY - (rows - Math.min(SCREEN_H, rows)) / 2,
    view.height - rows,
  )
  const n = width * rows

  const stub = base64ToBytes(bitmapViewerPrg)
  const end = mapAt + arrays * n
  const prg = new Uint8Array(2 + end - BITMAP_VIEWER.LOAD)
  prg.set(stub)
  const at = (address: number) => 2 + address - BITMAP_VIEWER.LOAD
  const cfg = (offset: number, value: number) => {
    prg[at(BITMAP_VIEWER.CONFIG + offset)] = value
  }
  const word = (offset: number, value: number) => {
    cfg(offset, value & 0xff)
    cfg(offset + 1, value >> 8)
  }

  const viewW = Math.min(SCREEN_W, width)
  const viewH = Math.min(SCREEN_H, rows)
  const offX = view.centre ? (SCREEN_W - viewW) >> 1 : 0
  const offY = view.centre ? (SCREEN_H - viewH) >> 1 : 0
  cfg(OFFSET.border, view.border ?? 0)
  cfg(OFFSET.background, cs.background)
  word(OFFSET.mapWidth, width)
  cfg(OFFSET.viewWidth, viewW)
  cfg(OFFSET.viewHeight, viewH)
  word(OFFSET.maxScrollX, width - viewW)
  word(OFFSET.maxScrollY, rows - viewH)
  word(OFFSET.startX, clamp(view.start?.x ?? 0, width - viewW))
  word(OFFSET.startY, clamp(startY - firstRow, rows - viewH))
  word(OFFSET.screenOffset, n)
  word(OFFSET.colourOffset, 2 * n)
  word(OFFSET.screenAt, BITMAP_VIEWER.SCREEN + offY * SCREEN_W + offX)
  word(OFFSET.bitmapAt, BITMAP_VIEWER.BITMAP + offY * 320 + offX * 8)
  word(OFFSET.mapAt, mapAt)
  word(OFFSET.highOffset, big ? 3 * n : 0)

  const window = <T extends Uint8Array | Uint16Array>(a: T) =>
    a.subarray(firstRow * width, (firstRow + rows) * width)
  const cells = window(view.cells)
  prg.set(cs.data, at(BITMAP_VIEWER.TILES))
  prg.set(
    cells.map((c) => c & 0xff),
    at(mapAt),
  )
  prg.set(window(view.screen), at(mapAt + n))
  prg.set(window(view.colours), at(mapAt + 2 * n))
  if (big)
    prg.set(
      cells.map((c) => c >> 8),
      at(mapAt + 3 * n),
    )
  if (view.sprites) {
    cfg(OFFSET.hasSprites, 1)
    writeMapSprites(prg, view.sprites, BITMAP_VIEWER.IMAGES, firstRow, rows)
  }
  return { prg, rows, firstRow }
}

/**
 * Run a bitmap map from `start`, scrolling with joystick port 2, with the
 * sprites placed on it.
 */
export function bitmapMapViewerPrg(
  map: Charmap,
  cs: Charset,
  start?: { x: number; y: number },
  spriteSets: ReadonlyArray<SpriteSet> = [],
) {
  const sprites = placedForViewer(
    map,
    spriteSets,
    start?.y ?? 0,
    BITMAP_VIEWER.MAX_IMAGES,
  )
  const built = buildBitmapViewerPrg(cs, {
    cells: map.cells,
    screen: exportMapScreenRam(map, cs),
    colours: exportMapColors(map, cs),
    width: map.width,
    height: map.height,
    start,
    sprites,
  })
  return { ...built, leftOut: sprites?.leftOut ?? 0 }
}

/**
 * Run a bitmap charset: its tiles as a grid in the middle, 16 wide for 256
 * and 32 wide for more (scrolling when it's taller than the screen).
 */
export function bitmapCharsetViewerPrg(cs: Charset) {
  const size = charsetSize(cs)
  const width = size > CHARSET_SIZE ? 32 : 16
  const height = Math.ceil(size / width)
  const cells = Uint16Array.from({ length: width * height }, (_, i) =>
    Math.min(i, size - 1),
  )
  return buildBitmapViewerPrg(cs, {
    cells,
    screen: Uint8Array.from(cells, (t, i) =>
      i < size ? cs.screenColors[t] : 0,
    ),
    colours: Uint8Array.from(cells, (t, i) =>
      i < size ? cs.colors[t] & 15 : 0,
    ),
    width,
    height,
    centre: true,
  })
}
