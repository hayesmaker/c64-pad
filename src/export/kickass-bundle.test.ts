import { describe, expect, it } from 'vitest'
import { createCharmap } from '@/c64/charmap'
import {
  createCharset,
  resizeCharset,
  setAttributeName,
  setCharsetMode,
} from '@/c64/charset'
import { charsetBinsProgram, mapBinsProgram } from './chars'
import { binNames, charsetBins, kickAssBundle, mapBins } from './kickass-bundle'
import type { Charset, CharsetMode } from '@/c64/charset'

const imported = (asm: string) =>
  [...asm.matchAll(/\.import binary "([^"]+)"/g)].map((m) => m[1]).sort()

const charsets = (): Array<Charset> => {
  const modes: Array<CharsetMode> = ['hires', 'multicolor', 'ecm', 'bitmap']
  const out = modes.map((mode) =>
    setCharsetMode(createCharset({ name: `Tiles ${mode}` }), mode),
  )
  out.push(setAttributeName(out[0], 1, 'solid'))
  out.push(resizeCharset(out[3], 600))
  return out
}

describe('KickAss bundles', () => {
  it('name the .bins each mode needs', () => {
    const names = (cs: Charset) =>
      charsetBins(cs, 'G').map((b) => b.name.slice(1))
    const [hires, , , bitmap, withAttributes, wide] = charsets()
    expect(names(hires)).toEqual(['-chars.bin', '-colours.bin'])
    expect(names(bitmap)).toEqual(['-chars.bin', '-colours.bin', '-screen.bin'])
    expect(names(withAttributes)).toEqual([
      '-chars.bin',
      '-colours.bin',
      '-attributes.bin',
    ])
    const mapNames = (cs: Charset) =>
      mapBins(createCharmap({ charsetId: cs.id }), cs, 'M', {
        colours: true,
        attributes: false,
        charsetFile: 'C',
      }).map((b) => b.name)
    expect(mapNames(hires)).toEqual([
      'M-map.bin',
      'M-colours.bin',
      'C-chars.bin',
    ])
    expect(mapNames(wide)).toEqual([
      'M-map-lo.bin',
      'M-map-hi.bin',
      'M-colours.bin',
      'M-screen.bin',
      'C-chars.bin',
    ])
  })

  it('hold every .bin the charset program imports, once', () => {
    for (const cs of charsets()) {
      const bins = charsetBins(cs, 'Game-Tiles')
      const asm = charsetBinsProgram(cs, binNames(bins), {
        projectName: 'Game',
      })
      const names = bins.map((b) => b.name).sort()
      expect(imported(asm)).toEqual(names)
      const files = kickAssBundle('Game-Tiles', asm, bins)
      expect(files[0]).toEqual({ name: 'Game-Tiles.asm', data: asm })
      expect(new Set(files.map((f) => f.name)).size).toBe(files.length)
    }
  })

  it('hold every .bin the map program imports, with the options', () => {
    for (const cs of charsets()) {
      const map = createCharmap({ charsetId: cs.id, name: 'Level 1' })
      for (const colours of [false, true])
        for (const attributes of [false, true])
          for (const charsetFile of [undefined, 'Game-Tiles']) {
            const bins = mapBins(map, cs, 'Game-Level-1', {
              colours,
              attributes,
              charsetFile,
            })
            const asm = mapBinsProgram(map, cs, binNames(bins), {
              projectName: 'Game',
            })
            expect(imported(asm)).toEqual(bins.map((b) => b.name).sort())
            for (const b of bins) expect(b.data().length).toBeGreaterThan(0)
          }
    }
  })
})
