import { readFileSync } from 'node:fs'
import { describe, expect, it } from 'vitest'
import { C64Headless } from 'c64-ready/headless'
import { createCharmap, setCell } from '@/c64/charmap'
import {
  createCharset,
  resizeCharset,
  setCharBytes,
  setCharsetMode,
} from '@/c64/charset'
import { mapViewerPrg } from './charmap-viewer'
import type { Charmap } from '@/c64/charmap'

interface Ram {
  ramRead: (address: number) => number
  ramWrite: (address: number, value: number) => void
}

/** Run a PRG on the emulator for a few seconds; its RAM afterwards. */
async function runPrg(prg: Uint8Array): Promise<Ram> {
  // Node's fetch can't read files: hand the WASM over as a data: URL.
  const wasm = readFileSync('node_modules/c64-ready/public/c64.wasm')
  const c64 = new C64Headless(
    `data:application/wasm;base64,${wasm.toString('base64')}`,
  )
  await c64.init()
  const frames = (n: number) => {
    for (let i = 0; i < n; i++) c64.stepAndCapture(20)
  }
  frames(150) // boot to READY.
  await c64.loadGame({ type: 'prg', data: prg })
  const ram = (c64 as unknown as { emulator: Ram }).emulator
  // Type RUN: the keyboard buffer at $0277, its length at $c6.
  ;[...'RUN\r'].forEach((ch, i) => ram.ramWrite(0x277 + i, ch.charCodeAt(0)))
  ram.ramWrite(0xc6, 4)
  frames(150)
  return ram
}

/** Tile n: its number's bytes, then markers. */
const tileBytes = (n: number) =>
  Uint8Array.of(n & 255, n >> 8, 0xa5, 1, 2, 3, 4, 0x5a)

/** The 8 bitmap bytes of the screen cell at (x, y). */
const cellOnScreen = (ram: Ram, x: number, y: number) =>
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
