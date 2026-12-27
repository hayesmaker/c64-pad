import { describe, expect, it } from 'vitest'
import { copySprites, fitSpriteToSet } from './copy-sprites'
import { createSprite, setSpritePixel } from './sprite'
import {
  addAnimation,
  createSpriteSet,
  renderSprite,
  setOverlay,
} from './sprite-set'
import type { Sprite } from './sprite'

/** A multicolour sprite using the given bit pairs. */
const drawn = (pens: Array<number>, init: Partial<Sprite> = {}) =>
  pens.reduce(
    (s, pen, x) => setSpritePixel(s, x, 0, pen),
    createSprite({ color: 10, ...init }),
  )
const setOf = (sprites: Array<Sprite>, mc1 = 11, mc2 = 1) =>
  createSpriteSet({ sprites, multicolor1: mc1, multicolor2: mc2 })

describe('fitSpriteToSet', () => {
  it.each([
    ['swapped multicolours', [1, 2, 3], 1, 11],
    ['its own colour shared there', [1, 2], 10, 5],
    ['a multicolour becoming its own', [1, 3], 1, 6],
    ['nothing drawn', [], 5, 6],
  ])('keeps the picture with %s', (_, pens, mc1, mc2) => {
    const sprite = drawn(pens)
    const from = setOf([sprite])
    const to = setOf([], mc1, mc2)
    const fit = fitSpriteToSet(from, sprite, to)
    expect(fit.exact).toBe(true)
    expect(renderSprite(to, fit.sprite)).toEqual(renderSprite(from, sprite))
  })

  it("leaves the bytes alone when the colours don't fit", () => {
    const sprite = drawn([1, 2, 3])
    const fit = fitSpriteToSet(setOf([sprite]), sprite, setOf([], 5, 6))
    expect(fit).toEqual({ sprite, exact: false })
  })

  it('never touches hires sprites', () => {
    const sprite = createSprite({ mode: 'hires' })
    expect(fitSpriteToSet(setOf([sprite]), sprite, setOf([], 5, 6))).toEqual({
      sprite,
      exact: true,
    })
  })
})

describe('copySprites', () => {
  const [a, b, front, c] = ['a', 'b', 'front', 'c'].map((name) =>
    createSprite({ name }),
  )
  let from = setOverlay(setOf([a, b, front, c]), b.id, front.id)
  from = addAnimation(from, {
    name: 'Walk',
    frames: [c.id, b.id, c.id],
    speed: 5,
    mode: 'pingpong',
  })
  const to = setOf([createSprite({ name: 'there' })])

  it('adds copies at the end in order, leaving both sets as they were', () => {
    const r = copySprites(from, to, [c.id, a.id])
    expect(r.set.sprites.map((s) => s.name)).toEqual(['there', 'a', 'c'])
    expect(r.added).toEqual(r.set.sprites.slice(1).map((s) => s.id))
    expect(from.sprites.some((s) => r.added.includes(s.id))).toBe(false)
    expect(r.set.sprites[1].data).not.toBe(a.data)
    expect(to.sprites).toHaveLength(1)
    expect(r.set.animations).toEqual([])
  })

  it('keeps overlay pairs together, from either half', () => {
    for (const id of [b.id, front.id]) {
      const [, back, over] = copySprites(from, to, [id]).set.sprites
      expect([back.name, over.name]).toEqual(['b', 'front'])
      expect(back.overlayId).toBe(over.id)
    }
  })

  it('brings an animation with its frames, each sprite once', () => {
    const { set } = copySprites(from, to, [], [from.animations[0].id])
    expect(set.sprites.map((s) => s.name)).toEqual(['there', 'b', 'front', 'c'])
    const [anim] = set.animations
    expect(anim).toMatchObject({ name: 'Walk', speed: 5, mode: 'pingpong' })
    expect(anim.id).not.toBe(from.animations[0].id)
    const [, back, , last] = set.sprites
    expect(anim.frames).toEqual([last.id, back.id, last.id])
  })

  it('says which sprites change colour', () => {
    const odd = drawn([1, 2, 3], { name: 'odd' })
    const r = copySprites(setOf([a, odd]), setOf([], 5, 6), [a.id, odd.id])
    expect(r.recoloured).toEqual([odd])
  })
})
