import { describe, expect, it } from 'vitest'
import {
  normalizeAngle,
  rotateSprite,
  rotateSprites,
  rotationCrops,
} from './rotate-sprite'
import { createSprite, getSpritePixel, setSpritePixel } from './sprite'
import { createSpriteSet } from './sprite-set'
import type { PixelMode } from './bitmap'
import type { Sprite } from './sprite'

const draw = (
  mode: PixelMode,
  points: Array<[x: number, y: number, pen?: number]>,
) =>
  points.reduce(
    (s, [x, y, pen = 1]) => setSpritePixel(s, x, y, pen),
    createSprite({ mode }),
  )
const drawn = (s: Sprite) => {
  const out: Array<string> = []
  for (let y = 0; y < 21; y++)
    for (let x = 0; x < (s.mode === 'hires' ? 24 : 12); x++)
      if (getSpritePixel(s, x, y)) out.push(`${x},${y}`)
  return out
}
/** A filled block. */
const block = (x0: number, y0: number, x1: number, y1: number) => {
  const points: Array<[number, number]> = []
  for (let y = y0; y <= y1; y++)
    for (let x = x0; x <= x1; x++) points.push([x, y])
  return points
}

describe('rotateSprite', () => {
  // An L, so that a turn the wrong way shows.
  const shape = draw('hires', [
    [10, 6],
    [10, 7],
    [10, 8],
    [11, 8],
  ])

  it('turns hires pixels exactly by quarters, clockwise', () => {
    expect(drawn(rotateSprite(shape, 90))).toEqual([
      '14,8',
      '15,8',
      '16,8',
      '14,9',
    ])
    expect(drawn(rotateSprite(shape, 180))).toEqual([
      '12,12',
      '13,12',
      '13,13',
      '13,14',
    ])
  })

  it('undoes a quarter turn with one the other way', () => {
    expect(rotateSprite(rotateSprite(shape, 90), -90).data).toEqual(shape.data)
    expect(rotateSprite(rotateSprite(shape, 270), 90).data).toEqual(shape.data)
  })

  it('turns multicolour by halves exactly, keeping the pens', () => {
    const s = rotateSprite(
      draw('multicolor', [
        [0, 0, 1],
        [3, 5, 2],
        [11, 20, 3],
      ]),
      180,
    )
    expect(getSpritePixel(s, 11, 20)).toBe(1)
    expect(getSpritePixel(s, 8, 15)).toBe(2)
    expect(getSpritePixel(s, 0, 0)).toBe(3)
  })

  it('turns multicolour as it looks: a wide bar becomes a tall one', () => {
    // 16 × 4 hires pixels
    const s = rotateSprite(draw('multicolor', block(2, 9, 9, 12)), 90)
    const points = drawn(s).map((p) => p.split(',').map(Number))
    const xs = points.map(([x]) => x)
    const ys = points.map(([, y]) => y)
    expect(Math.max(...ys) - Math.min(...ys) + 1).toBe(16)
    expect(Math.max(...xs) - Math.min(...xs) + 1).toBeLessThanOrEqual(3)
  })

  it('keeps about as much drawn at any angle', () => {
    for (const mode of ['hires', 'multicolor'] as const) {
      const s = draw(
        mode,
        mode === 'hires' ? block(8, 7, 15, 14) : block(4, 7, 7, 14),
      )
      const before = drawn(s).length
      for (let a = 5; a < 360; a += 5) {
        const ratio = drawn(rotateSprite(s, a)).length / before
        expect(ratio).toBeGreaterThan(0.85)
        // An edge halfway through a wide pixel is kept, not lost.
        expect(ratio).toBeLessThan(1.3)
      }
    }
  })

  it('returns the same sprite for a full turn', () => {
    expect(rotateSprite(shape, 0)).toBe(shape)
    expect(rotateSprite(shape, -360)).toBe(shape)
    expect(normalizeAngle(-15)).toBe(345)
  })
})

it('knows when the drawing leaves the frame', () => {
  const middle = draw('hires', block(8, 7, 15, 14))
  const edge = draw('hires', [[0, 10]])
  expect(rotationCrops(middle, 45)).toBe(false)
  expect(rotationCrops(edge, 90)).toBe(true)
  expect(rotationCrops(edge, 180)).toBe(false)
  expect(rotationCrops(edge, 0)).toBe(false)
})

it('turns only the sprites it is given', () => {
  const [a, b] = [draw('hires', [[3, 3]]), draw('hires', [[3, 3]])]
  const set = createSpriteSet({ sprites: [a, b] })
  const next = rotateSprites(set, [a.id], 180)
  expect(drawn(next.sprites[0])).toEqual(['20,17'])
  expect(next.sprites[1]).toBe(b)
})
