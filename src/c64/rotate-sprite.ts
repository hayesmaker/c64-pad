import { SPRITE_SHAPE, readPixels, writePixels } from './bitmap'
import { SPRITE_HEIGHT, spriteWidth } from './sprite'
import { SPRITE_RENDER_WIDTH, updateSprite } from './sprite-set'
import type { Sprite } from './sprite'
import type { SpriteSet } from './sprite-set'

/** Each hires pixel is sampled at this many points each way. */
const SAMPLES = 4
/**
 * How much of a pixel must be drawn for it to stay drawn. Under a half, as
 * one pixel lines at an angle would otherwise break up.
 */
const COVER = 0.45

const CENTRE_X = SPRITE_RENDER_WIDTH / 2
const CENTRE_Y = SPRITE_HEIGHT / 2

/** 0-359, clockwise. */
export function normalizeAngle(degrees: number): number {
  return ((Math.round(degrees) % 360) + 360) % 360
}

function turn(degrees: number) {
  const angle = normalizeAngle(degrees)
  const radians = (angle * Math.PI) / 180
  // Quarter turns have to be exact, not 6e-17.
  const cos = angle % 180 === 90 ? 0 : Math.cos(radians)
  const sin = angle % 180 === 0 ? 0 : Math.sin(radians)
  // 24 is even and 21 odd, so a quarter turn about the middle lands between
  // pixels. Half a pixel aside, it moves whole hires pixels.
  const nudgeX = angle % 180 === 90 ? 0.5 : 0
  const nudgeY = angle === 90 ? 0.5 : angle === 270 ? -0.5 : 0
  return { angle, cos, sin, nudgeX, nudgeY }
}

/**
 * Turn the drawing clockwise about the sprite's middle, as it looks on
 * screen: multicolour pixels count as two wide. What leaves the 24×21 frame
 * is lost.
 */
export function rotateSprite(sprite: Sprite, degrees: number): Sprite {
  const { angle, cos, sin, nudgeX, nudgeY } = turn(degrees)
  if (angle === 0) return sprite
  const width = spriteWidth(sprite.mode)
  const scale = SPRITE_RENDER_WIDTH / width
  const source = readPixels(sprite.data, SPRITE_SHAPE, sprite.mode)
  const out = new Uint8Array(source.length)
  const columns = SAMPLES * scale
  for (let y = 0; y < SPRITE_HEIGHT; y++) {
    for (let x = 0; x < width; x++) {
      const votes = [0, 0, 0, 0]
      for (let j = 0; j < SAMPLES; j++) {
        for (let i = 0; i < columns; i++) {
          const dx = x * scale + (i + 0.5) / SAMPLES - CENTRE_X
          const dy = y + (j + 0.5) / SAMPLES - CENTRE_Y
          const sx = Math.floor(
            (cos * dx + sin * dy + CENTRE_X + nudgeX) / scale,
          )
          const sy = Math.floor(cos * dy - sin * dx + CENTRE_Y + nudgeY)
          if (sx >= 0 && sx < width && sy >= 0 && sy < SPRITE_HEIGHT)
            votes[source[sy * width + sx]]++
        }
      }
      const drawn = votes[1] + votes[2] + votes[3]
      if (drawn >= columns * SAMPLES * COVER)
        out[y * width + x] = votes.indexOf(Math.max(...votes.slice(1)), 1)
    }
  }
  return { ...sprite, data: writePixels(out, SPRITE_SHAPE, sprite.mode) }
}

/** Whether turning the sprite pushes any of its drawing out of the frame. */
export function rotationCrops(sprite: Sprite, degrees: number): boolean {
  const { angle, cos, sin, nudgeX, nudgeY } = turn(degrees)
  if (angle === 0) return false
  const width = spriteWidth(sprite.mode)
  const scale = SPRITE_RENDER_WIDTH / width
  return readPixels(sprite.data, SPRITE_SHAPE, sprite.mode).some((pen, at) => {
    if (pen === 0) return false
    const dx = ((at % width) + 0.5) * scale - CENTRE_X - nudgeX
    const dy = Math.floor(at / width) + 0.5 - CENTRE_Y - nudgeY
    const x = cos * dx - sin * dy + CENTRE_X
    const y = sin * dx + cos * dy + CENTRE_Y
    return x < 0 || x > SPRITE_RENDER_WIDTH || y < 0 || y > SPRITE_HEIGHT
  })
}

/** Turn some of a set's sprites, e.g. both layers of an overlay pair. */
export function rotateSprites(
  set: SpriteSet,
  ids: ReadonlyArray<string>,
  degrees: number,
): SpriteSet {
  return ids.reduce(
    (s, id) => updateSprite(s, id, (sprite) => rotateSprite(sprite, degrees)),
    set,
  )
}
