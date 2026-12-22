import { describe, expect, it } from 'vitest'
import { createCharmap } from '@/c64/charmap'
import { createSprite } from '@/c64/sprite'
import { createSpriteSet } from '@/c64/sprite-set'
import { placedForViewer } from './map-sprites'

const setOf = (n: number, multicolor1: number) =>
  createSpriteSet({
    multicolor1,
    sprites: Array.from({ length: n }, () => createSprite()),
  })
const mapWith = (placed: Array<[ReturnType<typeof setOf>, number, number]>) =>
  createCharmap({
    charsetId: 'cs',
    height: 256,
    sprites: placed.map(([set, sprite, y], i) => ({
      id: String(i),
      setId: set.id,
      spriteId: set.sprites[sprite]?.id ?? 'deleted',
      x: 0,
      y,
    })),
  })

describe('placed sprites for the C64 viewer', () => {
  it('are none when every one was deleted', () => {
    const set = setOf(1, 2)
    expect(placedForViewer(mapWith([]), { spriteSets: [set] }, 0, 9)).toBeNull()
    expect(
      placedForViewer(mapWith([[set, 5, 0]]), { spriteSets: [set] }, 0, 9),
    ).toBeNull()
  })

  it('go by row, each picture once, in the colours most of them use', () => {
    const [a, b] = [setOf(2, 3), setOf(1, 4)]
    const map = mapWith([
      [b, 0, 9],
      [a, 1, 2],
      [b, 0, 5],
    ])
    const v = placedForViewer(map, { spriteSets: [a, b] }, 0, 9)!
    expect(v.placed.map((p) => [p.y, p.base.image])).toEqual([
      [2, 0],
      [5, 1],
      [9, 1],
    ])
    expect(v.images).toHaveLength(2)
    expect(v.multicolor1).toBe(4)
    expect(v.leftOut).toBe(0)
  })

  it('leave out what does not fit, keeping those round the start', () => {
    const set = setOf(3, 2)
    const map = mapWith(
      Array.from({ length: 200 }, (_, y): [typeof set, number, number] => [
        set,
        0,
        y,
      ]),
    )
    const v = placedForViewer(map, { spriteSets: [set] }, 100, 9)!
    expect([v.placed[0].y, v.placed.at(-1)!.y, v.leftOut]).toEqual([
      36, 163, 72,
    ])
    const three = mapWith([
      [set, 0, 0],
      [set, 1, 1],
      [set, 2, 2],
      [set, 0, 3],
    ])
    const two = placedForViewer(three, { spriteSets: [set] }, 0, 2)!
    expect(two.placed.map((p) => p.y)).toEqual([0, 1, 3])
    expect(two.leftOut).toBe(1)
  })
})
