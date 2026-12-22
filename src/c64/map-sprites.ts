import { newId } from './ids'
import { ModelError } from './errors'
import { SPRITE_HEIGHT } from './sprite'
import { SPRITE_RENDER_WIDTH, findSprite } from './sprite-set'
import type { Charmap } from './charmap'
import type { Project } from './project'
import type { Sprite } from './sprite'
import type { SpriteSet } from './sprite-set'

/**
 * A sprite placed on a map, e.g. where an enemy starts. It points at a
 * sprite of the project, so it shows that sprite as it's drawn now. The
 * sprite may have been deleted since: the placing stays (undoing the delete
 * brings the picture back).
 */
export interface MapSprite {
  readonly id: string
  readonly setId: string
  readonly spriteId: string
  /**
   * The top-left map cell of those it covers. It stands on the row under
   * them: see spriteFootprint's `top`.
   */
  readonly x: number
  readonly y: number
}

/** The map's placed sprites, in drawing order (the last one on top). */
export const mapSprites = (map: Charmap): ReadonlyArray<MapSprite> =>
  map.sprites ?? []

/**
 * The map with these placed sprites. A map without any has no `sprites` key,
 * so its file is the same as before sprites could be placed.
 */
export function withMapSprites(
  map: Charmap,
  sprites: ReadonlyArray<MapSprite>,
): Charmap {
  if (sprites.length > 0) return { ...map, sprites }
  if (!map.sprites) return map
  const { sprites: _none, ...rest } = map
  return rest
}

/**
 * Each placed sprite's new cell from `to` (null takes it off the map).
 * `sprites` stays as it was if there are none.
 */
export function moveMapSprites(
  map: Charmap,
  from: Charmap,
  to: (x: number, y: number) => { x: number; y: number } | null,
): Charmap {
  return withMapSprites(
    map,
    mapSprites(from).flatMap((s) => {
      const at = to(s.x, s.y)
      return at && inMap(map, at.x, at.y) ? [{ ...s, ...at }] : []
    }),
  )
}

const inMap = (
  { width, height }: { width: number; height: number },
  x: number,
  y: number,
) =>
  Number.isInteger(x) &&
  Number.isInteger(y) &&
  x >= 0 &&
  y >= 0 &&
  x < width &&
  y < height

/**
 * Placed sprites from a file, without any that aren't on the map: an older
 * C64-Pad that cut the map smaller kept them as they were.
 */
export function checkMapSprites(
  sprites: unknown,
  size: { width: number; height: number },
): Array<MapSprite> {
  if (sprites === undefined || sprites === null) return []
  if (!Array.isArray(sprites)) throw new ModelError('Map sprites is not a list')
  const seen = new Set<string>()
  return (sprites as Array<Partial<MapSprite> | null>).flatMap((s) => {
    if (
      typeof s?.id !== 'string' ||
      typeof s.setId !== 'string' ||
      typeof s.spriteId !== 'string'
    )
      throw new ModelError('A sprite placed on the map has no sprite')
    if (seen.has(s.id)) throw new ModelError(`Duplicate map sprite ${s.id}`)
    seen.add(s.id)
    return inMap(size, s.x ?? -1, s.y ?? -1) ? [s as MapSprite] : []
  })
}

/** Place a sprite with its top-left cell at (x, y), on top. */
export function addMapSprite(
  map: Charmap,
  init: Omit<MapSprite, 'id'> & { id?: string },
): Charmap {
  if (!inMap(map, init.x, init.y))
    throw new RangeError(`Cell ${init.x}, ${init.y} is outside the map`)
  return withMapSprites(map, [...mapSprites(map), { id: newId(), ...init }])
}

/** Move a placed sprite, kept on the map. The same map if it doesn't move. */
export function moveMapSprite(
  map: Charmap,
  id: string,
  x: number,
  y: number,
): Charmap {
  const cx = Math.min(map.width - 1, Math.max(0, x))
  const cy = Math.min(map.height - 1, Math.max(0, y))
  const now = mapSprites(map).find((s) => s.id === id)
  if (!now || (now.x === cx && now.y === cy)) return map
  return withMapSprites(
    map,
    mapSprites(map).map((s) => (s.id === id ? { ...s, x: cx, y: cy } : s)),
  )
}

/** Take a placed sprite off the map. */
export function removeMapSprite(map: Charmap, id: string): Charmap {
  const left = mapSprites(map).filter((s) => s.id !== id)
  return left.length === mapSprites(map).length
    ? map
    : withMapSprites(map, left)
}

/** The sprite a placing shows, or null if it was deleted. */
export function placedSprite(
  project: Pick<Project, 'spriteSets'>,
  { setId, spriteId }: Pick<MapSprite, 'setId' | 'spriteId'>,
): { set: SpriteSet; sprite: Sprite } | null {
  const set = project.spriteSets.find((s) => s.id === setId)
  const sprite = set && findSprite(set, spriteId)
  return sprite ? { set, sprite } : null
}

/**
 * A sprite's size on the map, in pixels and in cells covered. Its height isn't
 * whole cells: it goes at the bottom of them, `top` pixels down, so its feet
 * are on the ground.
 */
export function spriteFootprint(
  sprite: Pick<Sprite, 'expandX' | 'expandY'> | null,
): {
  width: number
  height: number
  cols: number
  rows: number
  top: number
} {
  const width = SPRITE_RENDER_WIDTH * (sprite?.expandX ? 2 : 1)
  const height = SPRITE_HEIGHT * (sprite?.expandY ? 2 : 1)
  const rows = Math.ceil(height / 8)
  return {
    width,
    height,
    cols: Math.ceil(width / 8),
    rows,
    top: rows * 8 - height,
  }
}

/** The topmost placed sprite over cell (x, y). */
export function mapSpriteAt(
  project: Pick<Project, 'spriteSets'>,
  map: Charmap,
  x: number,
  y: number,
): MapSprite | undefined {
  return [...mapSprites(map)].reverse().find((s) => {
    const { cols, rows } = spriteFootprint(
      placedSprite(project, s)?.sprite ?? null,
    )
    return x >= s.x && y >= s.y && x < s.x + cols && y < s.y + rows
  })
}
