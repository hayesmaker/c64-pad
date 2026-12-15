import { describe, expect, it } from 'vitest'
import { createCharmap, setCell } from '@/c64/charmap'
import {
  createCharset,
  resizeCharset,
  setAttributeName,
  setCharAttribute,
  setCharBytes,
  setCharColor,
  setCharScreenColor,
  setCharMulticolor,
  setCharsetMode,
  setCharsetRegisters,
} from '@/c64/charset'
import {
  charsetBinsImport,
  charsetBinsProgram,
  exportCharAttributes,
  exportCharColors,
  exportCharpadCtm,
  exportCharsetBin,
  exportCharsetKickAss,
  exportMapAttributes,
  exportMapBin,
  exportMapColors,
  exportMapHigh,
  exportMapKickAss,
  mapBinsImport,
  mapBinsProgram,
  renderMapImage,
  wideTiles,
} from './chars'
import { parseCtm } from '@/import/charpad/parse'

const sample = () => {
  let cs = createCharset({ name: 'Level tiles' })
  cs = setCharBytes(cs, 1, Uint8Array.of(1, 2, 3, 4, 5, 6, 7, 8))
  cs = setCharsetMode(cs, 'multicolor')
  cs = setCharMulticolor(cs, 1, true)
  cs = setCharsetRegisters(cs, {
    background: 0,
    multicolor1: 9,
    multicolor2: 11,
  })
  let map = createCharmap({
    charsetId: cs.id,
    name: 'Level 1',
    width: 3,
    height: 2,
  })
  map = setCell(map, 1, 0, 1)
  map = setCell(map, 2, 1, 1)
  return { cs, map }
}

describe('charset and map binaries', () => {
  it('writes the charset as the VIC reads it (512 bytes in ECM)', () => {
    const { cs } = sample()
    const bin = exportCharsetBin(cs)
    expect(bin).toHaveLength(2048)
    expect([...bin.subarray(8, 16)]).toEqual([1, 2, 3, 4, 5, 6, 7, 8])
    expect(exportCharsetBin(setCharsetMode(cs, 'ecm'))).toHaveLength(512)
  })

  it('gives colour RAM per screen code, with the multicolour bit', () => {
    const { cs } = sample()
    const colours = exportCharColors(cs)
    expect(colours).toHaveLength(256)
    expect(colours[1] & 8).toBe(8)
    expect(colours[0] & 8).toBe(0)
    const ecm = setCharsetMode(createCharset(), 'ecm')
    // Codes share their shape's colour across the four backgrounds.
    expect(exportCharColors(ecm)[0x41]).toBe(exportCharColors(ecm)[0x01])
  })

  it('writes map cells and their colour RAM row by row', () => {
    const { cs, map } = sample()
    expect([...exportMapBin(map)]).toEqual([0, 1, 0, 0, 0, 1])
    const colours = exportMapColors(map, cs)
    expect(colours[1]).toBe(exportCharColors(cs)[1])
    expect(renderMapImage(map, cs)).toMatchObject({ width: 24, height: 16 })
  })
})

describe('KickAssembler source', () => {
  it('labels registers, chars and colours', () => {
    const { cs } = sample()
    const asm = exportCharsetKickAss(cs, { projectName: 'RI' })
    expect(asm).toContain('.label level_tiles_d022 = 9')
    expect(asm).toContain('.byte $01,$02,$03,$04,$05,$06,$07,$08  // char $01')
  })

  it('is a program: BasicUpstart, code that shows it, then the data', () => {
    const { cs, map } = sample()
    const charset = exportCharsetKickAss(cs, { projectName: 'RI' })
    expect(charset).toContain('BasicUpstart2(start)')
    expect(charset).toContain('        lda #$1e  // screen $0400, chars $3800')
    expect(charset).toContain('* = $3800 "Charset"\nlevel_tiles_chars:')
    expect(charset).toContain('* = chars_skipped "Data"')
    expect(charset).toContain(
      '        lda level_tiles_colours,x  // its colour',
    )
    expect(charset).not.toContain('.align $800')
    const asm = exportMapKickAss(map, cs, { projectName: 'RI' })
    expect(asm).toContain('BasicUpstart2(start)')
    expect(asm).toContain('        lda #<level_1_data')
    expect(asm).toContain('        lda (csrc),y  // its colour RAM')
    expect(asm.indexOf('* = $4000 "Data"')).toBeLessThan(
      asm.indexOf('level_1_data:'),
    )
    // No charset: the ROM chars.
    const bare = exportMapKickAss(map, cs, {
      projectName: 'RI',
      charset: false,
    })
    expect(bare).toContain('lda #$15  // screen $0400, the ROM chars')
  })

  it('makes programs of the .bin imports too, without the commented examples', () => {
    const { cs } = sample()
    const screen = createCharmap({ charsetId: cs.id, width: 40, height: 25 })
    const asm = mapBinsProgram(
      screen,
      cs,
      { map: 'm.bin', colours: 'c.bin', charsetChars: 'cs-chars.bin' },
      { projectName: 'P' },
    )
    expect(asm).toContain('BasicUpstart2(start)')
    expect(asm).toContain('map_data:\n    .import binary "m.bin"')
    expect(asm).toContain(
      '* = $3800 "Charset"\nlevel_tiles_chars:\n    .import binary "cs-chars.bin"',
    )
    expect(asm).not.toContain('//     lda map_data + 750,x')
    expect(asm).not.toContain('//     sta $d018')
    const charset = charsetBinsProgram(
      cs,
      { chars: 'c.bin', colours: 'k.bin' },
      { projectName: 'P' },
    )
    expect(charset).toContain('BasicUpstart2(start)')
    expect(charset).toContain(
      '        lda level_tiles_colours,x  // its colour',
    )
  })

  it('writes the map with size labels, colours and the charset', () => {
    const { cs, map } = sample()
    const asm = exportMapKickAss(map, cs, { projectName: 'RI' })
    expect(asm).toContain('.label level_1_width = 3')
    expect(asm).toContain('.byte $00,$01,$00  // row 0')
    expect(asm).toContain('level_1_colours:')
    expect(asm).toContain('level_tiles_chars:')
    const bare = exportMapKickAss(map, cs, {
      projectName: 'RI',
      colours: false,
      charset: false,
    })
    expect(bare).not.toContain('_colours:')
    expect(bare).not.toContain('_chars:')
  })
})

describe('CharPad .ctm (version 7)', () => {
  it('writes the header, chars, attributes and a word map in marked blocks', () => {
    const { cs, map } = sample()
    const { bytes, warnings } = exportCharpadCtm(map, cs)
    expect(warnings).toEqual([])
    expect([...bytes.subarray(0, 4)]).toEqual([0x43, 0x54, 0x4d, 7])
    // $d021-$d024, char colour, per-char colouring, multicolour text, no tiles
    expect([...bytes.subarray(4, 12)]).toEqual([0, 9, 11, 0, 1, 2, 1, 0])
    let at = 12
    expect([...bytes.subarray(at, at + 4)]).toEqual([0xda, 0xb0, 0xff, 0x00])
    at += 4 + 2048
    expect([bytes[at], bytes[at + 1]]).toEqual([0xda, 0xb1])
    expect(bytes[at + 2 + 1]).toBe(exportCharColors(cs)[1])
    at += 2 + 256
    expect([...bytes.subarray(at, at + 6)]).toEqual([0xda, 0xb2, 3, 0, 2, 0])
    at += 6
    // Cells as words: 0, 1, 0 / 0, 0, 1
    expect([...bytes.subarray(at, at + 12)]).toEqual([
      0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0,
    ])
    expect(bytes.length).toBe(at + 12)
  })

  it('warns that ECM needs CharPad 2.8', () => {
    const { cs, map } = sample()
    expect(
      exportCharpadCtm(map, setCharsetMode(cs, 'ecm')).warnings,
    ).toHaveLength(1)
  })
})

describe('char attributes', () => {
  const tagged = () => {
    const { cs, map } = sample()
    let next = setCharAttribute(cs, 1, 2)
    next = setAttributeName(next, 2, 'Solid wall')
    next = setAttributeName(next, 3, 'Solid wall')
    return { cs: next, map }
  }

  it('gives an attribute per screen code and per map cell', () => {
    const { cs, map } = tagged()
    const table = exportCharAttributes(cs)
    expect(table).toHaveLength(256)
    expect([table[0], table[1]]).toEqual([0, 2])
    expect([...exportMapAttributes(map, cs)]).toEqual([0, 2, 0, 0, 0, 2])
    // ECM: codes 64 and up share their shape's attribute.
    const ecm = setCharAttribute(createCharset({ mode: 'ecm' }), 1, 5)
    expect(exportCharAttributes(ecm)[64 + 1]).toBe(5)
  })

  it('adds attribute labels and a table to KickAss source only when used', () => {
    const { cs } = sample()
    expect(exportCharsetKickAss(cs, { projectName: 'P' })).not.toContain(
      '_attributes',
    )
    const asm = exportCharsetKickAss(tagged().cs, { projectName: 'P' })
    expect(asm).toContain(
      '.label level_tiles_attr_solid_wall = 2  // Solid wall',
    )
    // Same name twice: the second label gets its number.
    expect(asm).toContain('.label level_tiles_attr_solid_wall_3 = 3')
    expect(asm).toContain('level_tiles_attributes:')
    expect(asm).toContain('    .byte $00,$02,$00')
  })

  it('gives one KickAss block that imports all the charset .bins', () => {
    const asm = charsetBinsImport(tagged().cs, {
      chars: 'P-chars.bin',
      colours: 'P-colours.bin',
      attributes: 'P-attributes.bin',
    })
    expect(asm).toContain('.label level_tiles_d022 = 9')
    expect(asm).toContain(
      '.align $800\nlevel_tiles_chars:\n    .import binary "P-chars.bin"',
    )
    expect(asm).toContain(
      'level_tiles_colours:\n    .import binary "P-colours.bin"',
    )
    expect(asm).toContain('.label level_tiles_attr_solid_wall = 2')
    expect(asm).toContain(
      'level_tiles_attributes:\n    .import binary "P-attributes.bin"',
    )
    expect(asm).toContain('//     lda level_tiles_attributes,x')
    // Screen RAM is for bitmap charsets only.
    expect(
      charsetBinsImport(sample().cs, { screen: 'P-screen.bin' }),
    ).not.toContain('P-screen.bin')
    // Left out: not imported.
    expect(charsetBinsImport(sample().cs, { chars: 'c.bin' })).not.toContain(
      '_colours',
    )
    // One table alone (its own tab): no register values, no $D018.
    const alone = charsetBinsImport(tagged().cs, { attributes: 'a.bin' })
    expect(alone).toContain('// Charset "Level tiles"')
    expect(alone).not.toContain('_d022')
    expect(alone).not.toContain('$D018')
    expect(alone).toContain('//     lda level_tiles_attributes,x')
  })

  it('gives one KickAss block that imports all the map .bins', () => {
    const { cs, map } = tagged()
    const asm = mapBinsImport(map, cs, {
      map: 'P-map.bin',
      colours: 'P-colours.bin',
      attributes: 'P-attributes.bin',
    })
    expect(asm).toContain('.label level_1_width = 3')
    expect(asm).toContain('level_1_data:\n    .import binary "P-map.bin"')
    expect(asm).toContain(
      'level_1_colours:\n    .import binary "P-colours.bin"',
    )
    expect(asm).toContain('.label level_tiles_attr_solid_wall = 2')
    expect(asm).toContain('//     level_1_data + row * level_1_width + column')
    // Only a full screen gets the copy loop.
    expect(asm).not.toContain('bne copy')
    const screen = createCharmap({ charsetId: cs.id, width: 40, height: 25 })
    const full = mapBinsImport(screen, cs, { map: 'm.bin', colours: 'c.bin' })
    expect(full).toContain('//     lda map_data + 750,x')
    expect(full).toContain('//     sta $0400 + 750,x')
    expect(full).toContain('//     lda map_colours + 750,x')
    expect(full).toContain('//     sta $d800 + 750,x')
  })

  it('writes attributes per map cell in KickAss when asked', () => {
    const { cs, map } = tagged()
    const opts = { projectName: 'P', charset: false }
    expect(exportMapKickAss(map, cs, opts)).not.toContain('level_1_attributes')
    const asm = exportMapKickAss(map, cs, { ...opts, attributes: true })
    expect(asm).toContain(
      'level_1_attributes:\n    .byte $00,$02,$00  // row 0',
    )
  })

  it('puts the attribute in the high nibble of the .ctm char attribute', () => {
    const { cs, map } = tagged()
    const { bytes } = exportCharpadCtm(map, cs)
    const at = 12 + 4 + 2048 + 2
    expect(bytes[at + 1]).toBe((2 << 4) | exportCharColors(cs)[1])
    expect(bytes[at]).toBe(exportCharColors(cs)[0])
  })
})

describe('bitmap charsets of more than 256 tiles', () => {
  const wideSample = () => {
    let cs = resizeCharset(
      setCharsetMode(createCharset({ name: 'Picture' }), 'bitmap'),
      600,
    )
    cs = setCharBytes(cs, 599, Uint8Array.of(1, 2, 3, 4, 5, 6, 7, 8))
    cs = setCharAttribute(cs, 599, 4)
    cs = setCharScreenColor(setCharScreenColor(cs, 599, 1, 2), 599, 2, 5)
    cs = setCharColor(cs, 599, 7)
    let map = createCharmap({
      name: 'Title',
      charsetId: cs.id,
      width: 3,
      height: 1,
    })
    map = setCell(setCell(map, 0, 0, 599), 1, 0, 255)
    map = setCell(map, 2, 0, 256)
    return { cs, map }
  }

  it('splits tile numbers into low and high bytes', () => {
    const { cs, map } = wideSample()
    expect(wideTiles(cs)).toBe(true)
    expect(wideTiles(setCharsetMode(createCharset(), 'bitmap'))).toBe(false)
    expect([...exportMapBin(map)]).toEqual([599 & 0xff, 255, 0])
    expect([...exportMapHigh(map)]).toEqual([2, 0, 1])
    expect(exportCharsetBin(cs)).toHaveLength(600 * 8)
    expect(exportCharColors(cs)).toHaveLength(600)
    expect(exportMapColors(map, cs)[0]).toBe(7)
  })

  it('writes map_lo and map_hi tables in KickAss source and .bin imports', () => {
    const { cs, map } = wideSample()
    const asm = exportMapKickAss(map, cs, { projectName: 'P' })
    expect(asm).toContain('tile = lo + hi * 256')
    expect(asm).toContain('title_lo:\n    .byte $57,$ff,$00')
    expect(asm).toContain('title_hi:\n    .byte $02,$00,$01')
    expect(asm).not.toContain('title_data:')
    expect(asm).not.toContain('.align $800')
    const bins = mapBinsImport(map, cs, { map: 'lo.bin', mapHigh: 'hi.bin' })
    expect(bins).toContain('title_lo:\n    .import binary "lo.bin"')
    expect(bins).toContain('title_hi:\n    .import binary "hi.bin"')
  })

  it('saves CharPad version 8 multicolour bitmap that reads back', () => {
    const { cs, map } = wideSample()
    const { bytes, warnings } = exportCharpadCtm(map, cs)
    expect(warnings[0]).toMatch(/version 8/)
    const doc = parseCtm(bytes)
    expect(doc).toMatchObject({
      version: 8,
      displayMode: 'bitmap-multicolor',
      colouring: 'char',
      charCount: 600,
    })
    expect([...doc.map.cells]).toEqual([599, 255, 256])
    expect(doc.colours.ram[599]).toBe(7)
    expect(doc.colours.screenHigh[599]).toBe(2)
    expect(doc.colours.screenLow[599]).toBe(5)
    expect(doc.materials[599]).toBe(4)
    expect([...doc.chars.subarray(599 * 8)]).toEqual([1, 2, 3, 4, 5, 6, 7, 8])
  })
})
