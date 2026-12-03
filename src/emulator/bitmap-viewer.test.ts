import { describe, expect, it } from 'vitest'
import { createCharmap, setCell, setCellColor } from '@/c64/charmap'
import {
  createCharset,
  resizeCharset,
  setCharBytes,
  setCharsetMode,
} from '@/c64/charset'
import { BITMAP_VIEWER } from './bitmap-viewer'
import { charsetViewerPrg, mapViewerPrg } from './charmap-viewer'

const at = (address: number) => 2 + address - BITMAP_VIEWER.LOAD

describe('bitmap viewer PRG', () => {
  it('lays out config, tiles and the three map arrays', () => {
    let cs = setCharsetMode(createCharset({ background: 6 }), 'bitmap')
    cs = setCharBytes(cs, 5, new Uint8Array(8).fill(0x1b))
    let map = createCharmap({ charsetId: cs.id, width: 80, height: 30 })
    map = setCell(map, 79, 29, 5)
    map = setCellColor(map, 79, 29, 3, 2)
    const { prg, rows, firstRow } = mapViewerPrg(map, cs, { x: 40, y: 5 })
    expect([rows, firstRow]).toEqual([30, 0])
    const n = 80 * 30
    expect(prg).toHaveLength(2 + BITMAP_VIEWER.MAP + 3 * n - BITMAP_VIEWER.LOAD)
    const cfg = (o: number) => prg[at(BITMAP_VIEWER.CONFIG + o)]
    const word = (o: number) => cfg(o) | (cfg(o + 1) << 8)
    expect(cfg(1)).toBe(6) // background
    expect(word(2)).toBe(80) // map width
    expect([cfg(4), cfg(5)]).toEqual([40, 25]) // view
    expect([word(6), word(8)]).toEqual([40, 5]) // scroll range
    expect([word(10), word(12)]).toEqual([40, 5]) // start
    expect([word(14), word(16)]).toEqual([n, 2 * n]) // array offsets
    expect([word(18), word(20)]).toEqual([0x0400, 0x2000])
    expect([word(22), word(24)]).toEqual([BITMAP_VIEWER.MAP, 0]) // no high bytes
    expect(prg[at(BITMAP_VIEWER.TILES + 5 * 8)]).toBe(0x1b)
    expect(prg[at(BITMAP_VIEWER.MAP + n - 1)]).toBe(5)
    expect(prg[at(BITMAP_VIEWER.MAP + 2 * n - 1)]).toBe(0xbc) // default MC
    expect(prg[at(BITMAP_VIEWER.MAP + 3 * n - 1)]).toBe(2) // the cell's own
  })

  it('gives more than 256 tiles high bytes, with the map after 8 KB of tiles', () => {
    let cs = resizeCharset(setCharsetMode(createCharset(), 'bitmap'), 700)
    cs = setCharBytes(cs, 699, new Uint8Array(8).fill(0x2d))
    let map = createCharmap({ charsetId: cs.id, width: 40, height: 25 })
    map = setCell(map, 0, 0, 699)
    map = setCell(map, 1, 0, 255)
    map = setCell(map, 2, 0, 256)
    const { prg } = mapViewerPrg(map, cs)
    const n = 40 * 25
    const big = BITMAP_VIEWER.BIG_MAP
    expect(prg).toHaveLength(2 + big + 4 * n - BITMAP_VIEWER.LOAD)
    const cfg = (o: number) => prg[at(BITMAP_VIEWER.CONFIG + o)]
    const word = (o: number) => cfg(o) | (cfg(o + 1) << 8)
    expect([word(14), word(16)]).toEqual([n, 2 * n])
    expect([word(22), word(24)]).toEqual([big, 3 * n])
    expect(prg[at(BITMAP_VIEWER.TILES + 699 * 8)]).toBe(0x2d)
    // Low bytes, then (after screen and colour RAM) high bytes.
    expect([0, 1, 2].map((i) => prg[at(big + i)])).toEqual([699 & 0xff, 255, 0])
    expect([0, 1, 2].map((i) => prg[at(big + 3 * n + i)])).toEqual([2, 0, 1])
  })

  it('keeps fewer rows of a big map, as memory allows', () => {
    const cs = resizeCharset(setCharsetMode(createCharset(), 'bitmap'), 300)
    const map = createCharmap({ charsetId: cs.id, width: 200, height: 100 })
    const { rows } = mapViewerPrg(map, cs)
    expect(rows).toBe(Math.floor((0xd000 - 0x6000) / (4 * 200)))
  })

  it('shows a big bitmap charset 32 tiles wide', () => {
    const cs = resizeCharset(setCharsetMode(createCharset(), 'bitmap'), 1024)
    const { prg, rows } = charsetViewerPrg(cs)
    const cfg = (o: number) => prg[at(BITMAP_VIEWER.CONFIG + o)]
    expect([cfg(4), cfg(5)]).toEqual([32, 25])
    expect(rows).toBe(32)
  })

  it('shows a bitmap charset as a centred 16 × 16 grid', () => {
    const cs = setCharsetMode(createCharset(), 'bitmap')
    const { prg } = charsetViewerPrg(cs)
    const cfg = (o: number) => prg[at(BITMAP_VIEWER.CONFIG + o)]
    const word = (o: number) => cfg(o) | (cfg(o + 1) << 8)
    expect([cfg(4), cfg(5)]).toEqual([16, 16])
    expect(word(18)).toBe(0x0400 + 4 * 40 + 12)
    expect(word(20)).toBe(0x2000 + 4 * 320 + 12 * 8)
  })
})
