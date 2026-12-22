import { base64ToBytes } from '@/storage/bytes'
import { mapSprites, placedSprite } from '@/c64/map-sprites'
import { SPRITE_BYTES, SPRITE_STRIDE } from '@/c64/sprite'
import { findSprite } from '@/c64/sprite-set'
import { mapSpritesPrg } from './stubs/map-sprites.gen'
import { NO_OFFSET } from '@/c64/project'
import type { Project, SpriteOffset } from '@/c64/project'
import type { Charmap } from '@/c64/charmap'
import type { Sprite } from '@/c64/sprite'
import type { SpriteSet } from '@/c64/sprite-set'

/** Memory layout shared with stubs/map-sprites.asm. */
export const MAP_SPRITES = {
  LOAD: 0x1000,
  CONFIG: 0x17c0,
  TABLES: 0x1b00,
  /** Bytes per table: one per placed sprite. */
  MAX_PLACED: 128,
} as const

/** What the viewers need of the project. */
export type SpriteSource = Pick<Project, 'spriteSets' | 'spriteOffset'>

/** The tables, in order. */
const TABLE = {
  xLo: 0,
  xHi: 1,
  yLo: 2,
  yHi: 3,
  pointer: 4,
  colour: 5,
  flags: 6,
  overlayPointer: 7,
  overlayColour: 8,
  overlayFlags: 9,
} as const

interface ViewerSprite {
  /** Index into `images`. */
  image: number
  colour: number
  /** 1 multicolour, 2 expand X, 4 expand Y. */
  flags: number
}

export interface ViewerSprites {
  /** 63 bytes each, every sprite once. */
  images: Array<Uint8Array>
  /** Sorted by row. */
  placed: Array<{
    x: number
    y: number
    base: ViewerSprite
    overlay: ViewerSprite | null
  }>
  /** The multicolours, which all hardware sprites share. */
  multicolor1: number
  multicolor2: number
  /** Pixels to move them all by. */
  offset: SpriteOffset
  /** Placed sprites that don't fit the viewer's memory. */
  leftOut: number
}

/**
 * The map's placed sprites for its viewer, or null when there are none to
 * show (deleted ones have no picture). The viewer holds 128 and `maxImages`
 * different pictures: the ones round row `startY` go first. All get the
 * multicolours of the set that most of them are from.
 */
export function placedForViewer(
  map: Charmap,
  { spriteSets, spriteOffset = NO_OFFSET }: SpriteSource,
  startY: number,
  maxImages: number,
): ViewerSprites | null {
  const all = mapSprites(map)
    .flatMap((s) => {
      const found = placedSprite({ spriteSets }, s)
      return found ? [{ x: s.x, y: s.y, ...found }] : []
    })
    .sort((a, b) => a.y - b.y)
  if (all.length === 0) return null
  const above = all.filter((s) => s.y < startY).length
  const max = MAP_SPRITES.MAX_PLACED
  const from = Math.max(0, Math.min(above - max / 2, all.length - max))
  const near = all.slice(from, from + max)

  const images: Array<Uint8Array> = []
  const imageOf = new Map<Sprite, number>()
  const users = new Map<SpriteSet, number>()
  const placed: ViewerSprites['placed'] = []
  for (const { x, y, set, sprite } of near) {
    const overlay = sprite.overlayId
      ? findSprite(set, sprite.overlayId)
      : undefined
    const layers = overlay ? [sprite, overlay] : [sprite]
    const added = layers.filter((s) => !imageOf.has(s))
    if (images.length + added.length > maxImages) continue
    for (const s of added) {
      imageOf.set(s, images.length)
      images.push(s.data)
    }
    const [base, front] = layers.map((s) => ({
      image: imageOf.get(s)!,
      colour: s.color,
      flags:
        (s.mode === 'multicolor' ? 1 : 0) |
        (s.expandX ? 2 : 0) |
        (s.expandY ? 4 : 0),
    })) as [ViewerSprite, ViewerSprite?]
    if (layers.some((s) => s.mode === 'multicolor'))
      users.set(set, (users.get(set) ?? 0) + 1)
    placed.push({ x, y, base, overlay: front ?? null })
  }
  // Most users; the first set in the project of equals.
  let colours: SpriteSet | null = null
  for (const set of spriteSets)
    if ((users.get(set) ?? 0) > (colours ? users.get(colours)! : 0))
      colours = set
  return {
    images,
    placed,
    multicolor1: colours?.multicolor1 ?? 0,
    multicolor2: colours?.multicolor2 ?? 0,
    offset: spriteOffset,
    leftOut: all.length - placed.length,
  }
}

/**
 * Put the sprite code, its tables and the images (from address `imagesAt`)
 * into a map viewer's PRG, which holds the map's rows from `firstRow`.
 */
export function writeMapSprites(
  prg: Uint8Array,
  sprites: ViewerSprites,
  imagesAt: number,
  firstRow: number,
  rows: number,
) {
  const at = (address: number) => 2 + address - (prg[0] | (prg[1] << 8))
  const shown = sprites.placed.filter(
    (s) => s.y >= firstRow && s.y < firstRow + rows,
  )
  // The offset, as whole cells and up to 7 pixels right and down.
  const cellsX = Math.floor(sprites.offset.x / 8)
  const cellsY = Math.floor(sprites.offset.y / 8)
  const right = sprites.offset.x - cellsX * 8
  const down = sprites.offset.y - cellsY * 8
  prg.set(base64ToBytes(mapSpritesPrg).subarray(2), at(MAP_SPRITES.LOAD))
  prg.set(
    [
      shown.length,
      sprites.multicolor1,
      sprites.multicolor2,
      24 + right,
      53 + down,
      // First columns and rows that reach into the screen: normal, expanded.
      right ? -3 : -2,
      right ? -6 : -5,
      down ? -3 : -2,
      down ? -6 : -5,
    ],
    at(MAP_SPRITES.CONFIG),
  )
  shown.forEach(({ x, y, base, overlay }, i) => {
    const put = (table: keyof typeof TABLE, value: number) => {
      prg[at(MAP_SPRITES.TABLES + TABLE[table] * MAP_SPRITES.MAX_PLACED + i)] =
        value
    }
    // May be negative: 16-bit two's complement.
    const column = x + cellsX
    const row = y - firstRow + cellsY
    put('xLo', column & 0xff)
    put('xHi', column >> 8)
    put('yLo', row & 0xff)
    put('yHi', row >> 8)
    put('pointer', imagesAt / 64 + base.image)
    put('colour', base.colour)
    put('flags', base.flags)
    if (!overlay) return
    put('overlayPointer', imagesAt / 64 + overlay.image)
    put('overlayColour', overlay.colour)
    put('overlayFlags', overlay.flags)
  })
  sprites.images.forEach((data, i) => {
    prg.set(data.subarray(0, SPRITE_BYTES), at(imagesAt + i * SPRITE_STRIDE))
  })
}
