import { describe, expect, it } from 'vitest'
import { exportKoala } from '@/export/chars'
import { KoalaError, convertKoala, koalaBaseName, parseKoala } from './koala'
import { koalaFile } from './test-writer'

describe('parseKoala', () => {
  it('reads files with and without a load address', () => {
    const pic = parseKoala(koalaFile(10))
    expect(pic.loadAddress).toBe(0x6000)
    expect(pic.background).toBe(6)
    expect(pic.bitmap).toHaveLength(8000)
    const bare = parseKoala(koalaFile(10, false))
    expect(bare.loadAddress).toBeNull()
    expect(bare.screen).toEqual(pic.screen)
  })

  it('refuses files of the wrong size', () => {
    expect(() => parseKoala(new Uint8Array(5000))).toThrow(KoalaError)
    expect(() => parseKoala(new Uint8Array(5000))).toThrow(/10003 bytes/)
  })

  it('keeps the low nibble of colour RAM only', () => {
    const file = koalaFile(4)
    file[9002] = 0xf3
    expect(parseKoala(file).colours[0]).toBe(3)
  })
})

describe('convertKoala', () => {
  it('makes one char per different cell, and exports the same picture', () => {
    const file = koalaFile(200)
    const plan = convertKoala(parseKoala(file))
    expect(plan.error).toBeUndefined()
    expect(plan.chars).toBe(200)
    expect(plan.facts).toContain('200 different cells')
    const { charset, map } = plan.build({ charset: 'cs', map: 'm' })
    expect(charset.mode).toBe('bitmap')
    expect(charset.background).toBe(6)
    expect(map!.charsetId).toBe(charset.id)
    expect(map!.cells[0]).toBe(0)
    expect(map!.cells[201]).toBe(1)
    expect(exportKoala(map!, charset)).toEqual(file)
  })

  it('keeps the colours most cells of a pattern use on the char', () => {
    const plan = convertKoala(parseKoala(koalaFile(10)))
    const { charset, map } = plan.build({ charset: 'cs', map: 'm' })
    // Pattern 3: screen $34, colour RAM 5 in most cells.
    expect(charset.screenColors[3]).toBe(0x34)
    expect(charset.colors[3]).toBe(5)
    expect(map!.cellColors).not.toBeNull()
    expect(plan.notes[0]).toMatch(/cells use different colours/)
  })

  it('needs no cell colours when every pattern has one colour set', () => {
    const file = koalaFile(10)
    for (let i = 0; i < 1000; i++) {
      file[8002 + i] = 0x12
      file[9002 + i] = 3
    }
    const plan = convertKoala(parseKoala(file))
    expect(plan.notes).toEqual([])
    expect(plan.build({ charset: '', map: '' }).map!.cellColors).toBeNull()
  })

  it('takes pictures with more than 256 different cells as a big charset', () => {
    const file = koalaFile(1000)
    const plan = convertKoala(parseKoala(file))
    expect(plan.error).toBeUndefined()
    expect(plan.facts).toContain('1000 different cells')
    expect(plan.chars).toBe(1000)
    expect(plan.notes.join(' ')).toMatch(/1000 tiles, more than 256/)
    const { charset, map } = plan.build({ charset: 'cs', map: 'm' })
    expect(charset.colors).toHaveLength(1000)
    expect(map!.cells[999]).toBe(999)
    expect(exportKoala(map!, charset)).toEqual(file)
  })

  it('keeps a charset of 256 tiles for pictures with fewer cells', () => {
    const { charset } = convertKoala(parseKoala(koalaFile(10))).build({
      charset: '',
      map: '',
    })
    expect(charset.colors).toHaveLength(256)
  })

  it('names the import after the file', () => {
    expect(koalaBaseName('titles.KLA')).toBe('titles')
    expect(koalaBaseName('pic.koa')).toBe('pic')
  })
})
