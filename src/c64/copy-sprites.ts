import { SPRITE_SHAPE, readPixels, writePixels } from './bitmap'
import { newId } from './ids'
import { addAnimation, overlayBase, spritePixelColors } from './sprite-set'
import type { C64Color } from './palette'
import type { Sprite } from './sprite'
import type { SpriteSet } from './sprite-set'

/**
 * Copying sprites, and the animations made of them, from one sprite set to
 * another. The sets' shared multicolours can differ, so a copy's bit pairs
 * are rearranged to keep its colours when the other set can show them.
 */

/**
 * The sprite as `to` would hold it. `exact` is false when `to` can't show its
 * colours: then its bytes stay as they are and it takes on the set's colours.
 */
export function fitSpriteToSet(
  from: SpriteSet,
  sprite: Sprite,
  to: Pick<SpriteSet, 'multicolor1' | 'multicolor2'>,
): { sprite: Sprite; exact: boolean } {
  if (
    sprite.mode === 'hires' ||
    (from.multicolor1 === to.multicolor1 && from.multicolor2 === to.multicolor2)
  )
    return { sprite, exact: true }
  const colors = spritePixelColors(from, sprite)
  const pixels = readPixels(sprite.data, SPRITE_SHAPE, 'multicolor')
  let own: C64Color | null = null
  const pens = [0, 0, 0, 0]
  for (const pen of new Set(pixels)) {
    const color = colors[pen]
    if (color === null) continue
    if (color === to.multicolor1) pens[pen] = 1
    else if (color === to.multicolor2) pens[pen] = 3
    else if (own === null || own === color) {
      own = color
      pens[pen] = 2
    } else return { sprite, exact: false }
  }
  return {
    sprite: {
      ...sprite,
      color: own ?? sprite.color,
      data: writePixels(
        pixels.map((pen) => pens[pen]),
        SPRITE_SHAPE,
        'multicolor',
      ),
    },
    exact: true,
  }
}

/** The given sprites with their overlay partners, in the set's order. */
export function withOverlayPartners(
  set: SpriteSet,
  ids: Iterable<string>,
): Array<Sprite> {
  const wanted = new Set(ids)
  for (const id of [...wanted]) {
    const partner =
      set.sprites.find((s) => s.id === id)?.overlayId ??
      overlayBase(set, id)?.id
    if (partner) wanted.add(partner)
  }
  return set.sprites.filter((s) => wanted.has(s.id))
}

export interface CopiedSprites {
  /** `to` with the copies at its end. */
  set: SpriteSet
  /** The copies' ids, in order. */
  added: Array<string>
  /** Sprites of `from` whose colours `to` can't show. */
  recoloured: Array<Sprite>
}

/**
 * Copy sprites to the end of another set. Overlay pairs stay together, and
 * animations bring all their frames.
 */
export function copySprites(
  from: SpriteSet,
  to: SpriteSet,
  ids: ReadonlyArray<string>,
  animationIds: ReadonlyArray<string> = [],
): CopiedSprites {
  const animations = from.animations.filter((a) => animationIds.includes(a.id))
  const sprites = withOverlayPartners(from, [
    ...ids,
    ...animations.flatMap((a) => a.frames),
  ])
  const newIds = new Map(sprites.map((s) => [s.id, newId()]))
  const recoloured: Array<Sprite> = []
  const copies = sprites.map((original): Sprite => {
    const { sprite, exact } = fitSpriteToSet(from, original, to)
    if (!exact) recoloured.push(original)
    return {
      ...sprite,
      id: newIds.get(original.id)!,
      data: sprite.data.slice(),
      overlayId: original.overlayId
        ? (newIds.get(original.overlayId) ?? null)
        : null,
    }
  })
  let set: SpriteSet = { ...to, sprites: [...to.sprites, ...copies] }
  for (const a of animations) {
    set = addAnimation(set, {
      ...a,
      id: newId(),
      frames: a.frames.map((id) => newIds.get(id)!),
    })
  }
  return { set, added: copies.map((s) => s.id), recoloured }
}
