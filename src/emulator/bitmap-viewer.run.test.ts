import { describe, expect, it } from 'vitest'
import { createCharmap, setCell } from '@/c64/charmap'
import {
  createCharset,
  resizeCharset,
  setCharBytes,
  setCharsetMode,
} from '@/c64/charset'
import { mapViewerPrg } from './charmap-viewer'
import { runPrg } from './run-prg'
import type { Charmap } from '@/c64/charmap'
import type { TestC64 } from './run-prg'

/** Tile n: its number's bytes, then markers. */
const tileBytes = (n: number) =>
  Uint8Array.of(n & 255, n >> 8, 0xa5, 1, 2, 3, 4, 0x5a)

/** The 8 bitmap bytes of the screen cell at (x, y). */
const cellOnScreen = (ram: TestC64, x: number, y: number) =>
  Array.from({ length: 8 }, (_, i) => ram.ramRead(0x2000 + y * 320 + x * 8 + i))

async function drawn(
  size: number,
  placed: Array<[number, number, number]>,
  start?: { x: number; y: number },
) {
  let cs = resizeCharset(setCharsetMode(createCharset(), 'bitmap'), size)
  let map: Charmap = createCharmap({ charsetId: cs.id, width: 60, height: 30 })
  for (const [x, y, t] of placed) {
    cs = setCharBytes(cs, t, tileBytes(t))
    map = setCell(map, x, y, t)
  }
  const ram = await runPrg(mapViewerPrg(map, cs, start).prg)
  const at = start ?? { x: 0, y: 0 }
  return placed.map(([x, y]) => cellOnScreen(ram, x - at.x, y - at.y))
}

// The real stub on the emulator, so the 6502 side is checked too.
describe('bitmap viewer on the emulator', () => {
  it('draws tiles of a 256-tile charset', async () => {
    const placed: Array<[number, number, number]> = [
      [0, 0, 255],
      [39, 24, 7],
    ]
    expect(await drawn(256, placed)).toEqual(
      placed.map(([, , t]) => [...tileBytes(t)]),
    )
  }, 30000)

  it('draws tiles past 255, scrolled into the map', async () => {
    const placed: Array<[number, number, number]> = [
      [10, 3, 1023],
      [11, 3, 256],
      [12, 3, 255],
      [49, 3, 700],
      [10, 27, 511],
      [49, 27, 1],
    ]
    expect(await drawn(1024, placed, { x: 10, y: 3 })).toEqual(
      placed.map(([, , t]) => [...tileBytes(t)]),
    )
  }, 30000)
})
