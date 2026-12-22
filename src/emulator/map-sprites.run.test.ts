import { describe, expect, it } from 'vitest'
import { createCharmap } from '@/c64/charmap'
import { createCharset, setCharBytes, setCharsetMode } from '@/c64/charset'
import { addMapSprite, spriteFootprint } from '@/c64/map-sprites'
import { renderCharmap } from '@/c64/render'
import { createSprite } from '@/c64/sprite'
import { createSpriteSet, findSprite, renderSprite } from '@/c64/sprite-set'
import { mapViewerPrg } from './charmap-viewer'
import { runPrg } from './run-prg'
import type { CharsetMode } from '@/c64/charset'
import type { Charmap } from '@/c64/charmap'
import type { TestC64 } from './run-prg'

/** Bytes that look random but never change. */
const noise = (n: number, seed: number) => {
  let s = seed
  return Uint8Array.from({ length: n }, () => {
    s = (Math.imul(s, 1664525) + 1013904223) >>> 0
    return s >>> 24
  })
}

const detail = createSprite({ mode: 'hires', color: 1, data: noise(63, 1) })
const paired = createSprite({
  color: 5,
  data: noise(63, 2),
  overlayId: detail.id,
})
const plain = createSprite({ color: 7, data: noise(63, 3) })
const hires = createSprite({ mode: 'hires', color: 13, data: noise(63, 4) })
const big = createSprite({
  color: 10,
  data: noise(63, 5),
  expandX: true,
  expandY: true,
})
const tall = createSprite({ color: 3, data: noise(63, 6), expandY: true })
const set = createSpriteSet({
  multicolor1: 9,
  multicolor2: 15,
  sprites: [paired, detail, plain, hires, big, tall],
})

type Placing = [sprite: { id: string }, x: number, y: number]

function scene(
  width: number,
  height: number,
  placings: Array<Placing>,
  mode: CharsetMode = 'multicolor',
) {
  let cs = setCharsetMode(createCharset({ background: 6 }), mode)
  for (let c = 1; c < 8; c++) cs = setCharBytes(cs, c, noise(8, 20 + c))
  let map: Charmap = createCharmap({
    charsetId: cs.id,
    width,
    height,
    cells: Uint16Array.from(noise(width * height, 9), (v) =>
      v < 40 ? v % 8 : 0,
    ),
  })
  for (const [sprite, x, y] of placings)
    map = addMapSprite(map, { setId: set.id, spriteId: sprite.id, x, y })
  return { map, cs }
}

/** What the app draws: the map from (sx, sy) with these sprites over it. */
function drawn(
  { map, cs }: ReturnType<typeof scene>,
  sx: number,
  sy: number,
  placings: Array<Placing>,
  offset = { x: 0, y: 0 },
) {
  const pixels = Array.from(
    renderCharmap(map, cs, { x: sx, y: sy, width: 40, height: 25 }).pixels,
  )
  for (const [{ id }, x, y] of placings) {
    const sprite = findSprite(set, id)!
    const image = renderSprite(set, sprite)
    const { width, height, top } = spriteFootprint(sprite)
    for (let py = 0; py < height; py++) {
      for (let px = 0; px < width; px++) {
        const c =
          image[
            Math.floor((py * 21) / height) * 24 + Math.floor((px * 24) / width)
          ]
        const cx = (x - sx) * 8 + offset.x + px
        const cy = (y - sy) * 8 + offset.y + top + py
        if (c >= 0 && cx >= 0 && cy >= 0 && cx < 320 && cy < 200)
          pixels[cy * 320 + cx] = c
      }
    }
  }
  return pixels
}

/**
 * Pixels that differ, up to which RGB the emulator gives each C64 colour
 * (the first pixel of a colour says).
 */
function differences(c64: TestC64, expected: Array<number>) {
  const screen = c64.screen()
  const votes = new Map<number, Map<number, number>>()
  expected.forEach((c, i) => {
    const of = votes.get(c) ?? new Map<number, number>()
    of.set(screen[i], (of.get(screen[i]) ?? 0) + 1)
    votes.set(c, of)
  })
  const rgb = new Map(
    [...votes].map(([c, of]) => [c, [...of].sort((a, b) => b[1] - a[1])[0][0]]),
  )
  expect(new Set(rgb.values()).size).toBe(rgb.size)
  const wrong = expected.flatMap((c, i) =>
    rgb.get(c) === screen[i] ? [] : [`${i % 320},${Math.floor(i / 320)}`],
  )
  return { count: wrong.length, first: wrong.slice(0, 5) }
}
const NONE = { count: 0, first: [] }

const every: Array<Placing> = [
  [big, 2, 0], // reaches in from above, as do the next two
  [plain, 12, 3],
  [tall, 39, 2],
  [paired, 20, 6],
  [hires, 37, 7],
  [plain, 9, 9],
  [big, 28, 10],
  [paired, 36, 14],
  [tall, 14, 15],
  [plain, 24, 18],
  [paired, 5, 20],
  [hires, 11, 21],
  [plain, 17, 27],
  [big, 30, 28],
  [paired, 21, 30],
]

// The real programs on the emulator, pixel by pixel.
describe('placed sprites on the emulator', () => {
  it.each(['hires', 'multicolor', 'ecm', 'bitmap'] as const)(
    'look as in the app on a %s map',
    async (mode) => {
      const s = scene(80, 60, every, mode)
      const { prg, leftOut } = mapViewerPrg(
        s.map,
        s.cs,
        { x: 4, y: 5 },
        { spriteSets: [set] },
      )
      expect(leftOut).toBe(0)
      const c64 = await runPrg(prg)
      expect(differences(c64, drawn(s, 4, 5, every))).toEqual(NONE)
      // Scroll: still right once it stands still.
      for (const [direction, sx, sy] of [
        [2, 0, 1],
        [8, 1, 0],
        [1, 0, -1],
        [4, -1, 0],
      ] as const) {
        const [fromX, fromY] = [scrollX(c64), scrollY(c64)]
        c64.joystick(direction, true)
        c64.frames(40)
        c64.joystick(direction, false)
        c64.frames(40)
        const [x, y] = [scrollX(c64), scrollY(c64)]
        expect([Math.sign(x - fromX), Math.sign(y - fromY)]).toEqual([sx, sy])
        expect(differences(c64, drawn(s, x, y, every))).toEqual(NONE)
      }
    },
    60000,
  )

  it.each([
    { x: 3, y: 4 },
    { x: -5, y: -3 },
    { x: 32, y: -32 },
    { x: -32, y: 31 },
    { x: 0, y: 8 },
  ])(
    'moves them all by the project’s offset $x, $y',
    async (offset) => {
      // Some at the map's edges, where the offset takes them past it.
      const more: Array<Placing> = [
        ...every,
        [plain, 0, 11],
        [big, 0, 24],
        [hires, 1, 0],
      ]
      const s = scene(80, 60, more)
      for (const start of [
        { x: 0, y: 0 },
        { x: 4, y: 5 },
      ]) {
        const { prg } = mapViewerPrg(s.map, s.cs, start, {
          spriteSets: [set],
          spriteOffset: offset,
        })
        const c64 = await runPrg(prg)
        expect(
          differences(c64, drawn(s, start.x, start.y, more, offset)),
        ).toEqual(NONE)
      }
    },
    60000,
  )

  it('uses the 8 hardware sprites again down the screen', async () => {
    const rows = [0, 6, 12, 18]
    const many = rows.flatMap((y, r) =>
      Array.from({ length: 8 }, (_, i): Placing => [
        [plain, hires][(i + r) % 2],
        i * 5,
        y,
      ]),
    )
    const s = scene(40, 25, many)
    const c64 = await runPrg(
      mapViewerPrg(s.map, s.cs, undefined, { spriteSets: [set] }).prg,
    )
    // Every frame, not just one: no flicker.
    for (let i = 0; i < 50; i++) {
      expect(differences(c64, drawn(s, 0, 0, many))).toEqual(NONE)
      c64.frames(1)
    }
  }, 30000)

  it('leaves out what is more than 8 side by side', async () => {
    const row = Array.from({ length: 10 }, (_, i): Placing => [plain, i * 4, 8])
    const s = scene(40, 25, row)
    const c64 = await runPrg(
      mapViewerPrg(s.map, s.cs, undefined, { spriteSets: [set] }).prg,
    )
    expect(differences(c64, drawn(s, 0, 0, row.slice(0, 8)))).toEqual(NONE)
  }, 30000)
})

/** The scroll position the viewer gave the sprite code. */
const scrollX = (c64: TestC64) => c64.ramRead(2) | (c64.ramRead(3) << 8)
const scrollY = (c64: TestC64) => c64.ramRead(4) | (c64.ramRead(5) << 8)
