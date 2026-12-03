import { describe, expect, it } from 'vitest'
import { createCharmap, encodeEcm } from '@/c64/charmap'
import { createCharset } from '@/c64/charset'
import { exportCharpadCtm } from '@/export/chars'
import { CharpadError, parseCtm } from './parse'
import { convertCtm, ctmBaseName } from './convert'
import { writeCtm } from './test-writer'

const A = [0x18, 0x3c, 0x66, 0x7e, 0x66, 0x66, 0x66, 0x00]
const B = [0xaa, 0x55, 0xaa, 0x55, 0xaa, 0x55, 0xaa, 0x55]
const C = [0xff, 0x81, 0x81, 0x81, 0x81, 0x81, 0x81, 0xff]

function importOf(bytes: Uint8Array) {
  const result = convertCtm(parseCtm(bytes))
  expect(result.error).toBeUndefined()
  return { result, ...result.build({ charset: 'cs', map: 'map' }) }
}

describe('parseCtm', () => {
  it('reads a V5 multicolour project with per-char colours', () => {
    const doc = parseCtm(
      writeCtm({
        version: 5,
        mode: 1,
        registers: [0, 2, 8, 0],
        chars: [A, B, C],
        colours: [[1], [10], [15]],
        materials: [0, 3, 1],
        map: { width: 3, height: 2, cells: [0, 1, 2, 2, 1, 0] },
      }),
    )
    expect(doc).toMatchObject({
      version: 5,
      displayMode: 'multicolor',
      colouring: 'char',
      registers: [0, 2, 8, 0],
      charCount: 3,
    })
    expect([...doc.colours.ram]).toEqual([1, 10, 15])
    expect([...doc.materials]).toEqual([0, 3, 1])
    expect([...doc.chars.subarray(8, 16)]).toEqual(B)
    expect([...doc.map.cells]).toEqual([0, 1, 2, 2, 1, 0])
  })

  it('gives every char the project colour when colouring is global', () => {
    for (const version of [5, 6, 7, 8, 9] as const) {
      const doc = parseCtm(
        writeCtm({
          version,
          colouring: 0,
          base: [5, 0, 0],
          chars: [A, B],
          colours: [[0], [0]],
          map: { width: 1, height: 1, cells: [1] },
        }),
      )
      expect([...doc.colours.ram], `V${version}`).toEqual([5, 5])
    }
  })

  it('reads each version without tiles', () => {
    for (const version of [5, 6, 7, 8, 9] as const) {
      const doc = parseCtm(
        writeCtm({
          version,
          chars: [A, B, C],
          colours: [[2], [3], [4]],
          materials: [1, 0, 15],
          map: { width: 2, height: 2, cells: [2, 1, 0, 2] },
        }),
      )
      expect(doc.version).toBe(version)
      expect(doc.displayMode, `V${version}`).toBe('hires')
      expect([...doc.colours.ram], `V${version}`).toEqual([2, 3, 4])
      expect([...doc.materials], `V${version}`).toEqual([1, 0, 15])
      expect([...doc.map.cells], `V${version}`).toEqual([2, 1, 0, 2])
    }
  })

  it('reads the bitmap colour layouts', () => {
    const mc = parseCtm(
      writeCtm({
        version: 8,
        mode: 4,
        chars: [A, B],
        // colour RAM (11), 10, 01
        colours: [
          [1, 2, 3],
          [4, 5, 6],
        ],
        map: { width: 2, height: 1, cells: [0, 1] },
      }),
    )
    expect(mc.displayMode).toBe('bitmap-multicolor')
    expect([...mc.colours.ram]).toEqual([1, 4])
    expect([...mc.colours.screenLow]).toEqual([2, 5])
    expect([...mc.colours.screenHigh]).toEqual([3, 6])

    const hires = parseCtm(
      writeCtm({
        version: 9,
        mode: 3,
        chars: [A],
        colours: [[0, 7]], // paper, ink
        map: { width: 1, height: 1, cells: [0] },
      }),
    )
    expect(hires.displayMode).toBe('bitmap-hires')
    expect([...hires.colours.screenHigh]).toEqual([7])
    expect([...hires.colours.screenLow]).toEqual([0])
  })

  it('reads its own exports (V7)', () => {
    const cs = createCharset({ mode: 'multicolor', background: 0 })
    cs.data.set(A, 8)
    cs.colors[1] = 13
    cs.attributes[1] = 4
    const map = createCharmap({
      charsetId: cs.id,
      width: 4,
      height: 2,
      cells: Uint8Array.from([1, 0, 0, 1, 1, 1, 0, 0]),
    })
    const doc = parseCtm(exportCharpadCtm(map, cs).bytes)
    expect(doc).toMatchObject({
      version: 7,
      displayMode: 'multicolor',
      charCount: 256,
    })
    expect(doc.colours.ram[1]).toBe(13)
    expect(doc.materials[1]).toBe(4)
    expect([...doc.map.cells]).toEqual([...map.cells])
  })

  it('says why a file is refused', () => {
    const refused = (bytes: Uint8Array) => {
      try {
        parseCtm(bytes)
      } catch (e) {
        expect(e).toBeInstanceOf(CharpadError)
        return (e as Error).message
      }
      throw new Error('not refused')
    }
    expect(refused(new Uint8Array(100))).toMatch(/Not a CharPad project/)
    expect(refused(Uint8Array.from([0x43, 0x54, 0x4d, 4]))).toMatch(
      /before CharPad 2/,
    )
    const map = { width: 1, height: 1, cells: [0] }
    for (const version of [5, 6, 7, 8, 9] as const) {
      expect(
        refused(writeCtm({ version, chars: [A], map, tiles: true })),
      ).toMatch(/tile system/)
    }
    const whole = writeCtm({ version: 8, chars: [A, B], map })
    expect(refused(whole.subarray(0, whole.length - 1))).toMatch(
      /ends too soon/,
    )
  })
})

describe('convertCtm', () => {
  it('keeps the mode, colours, registers and materials', () => {
    const { charset, map } = importOf(
      writeCtm({
        version: 9,
        mode: 1,
        registers: [0, 9, 8, 1],
        chars: [A, B],
        colours: [[3], [13]],
        materials: [0, 2],
        map: { width: 3, height: 1, cells: [1, 0, 1] },
      }),
    )
    expect(charset).toMatchObject({
      name: 'cs',
      mode: 'multicolor',
      background: 0,
      multicolor1: 9,
      multicolor2: 8,
    })
    expect([...charset.data.subarray(0, 16)]).toEqual([...A, ...B])
    expect([...charset.colors.subarray(0, 2)]).toEqual([3, 13])
    expect(charset.colors[2]).toBeLessThan(8) // no multicolour in unused chars
    expect([...charset.attributes.subarray(0, 2)]).toEqual([0, 2])
    expect(map).toMatchObject({ name: 'map', width: 3, height: 1 })
    expect(map!.charsetId).toBe(charset.id)
    expect([...map!.cells]).toEqual([1, 0, 1])
  })

  it('keeps ECM backgrounds and screen codes', () => {
    const code = encodeEcm(1, 3)
    const { charset, map } = importOf(
      writeCtm({
        version: 8,
        mode: 2,
        registers: [6, 2, 5, 7],
        chars: [A, B],
        colours: [[1], [1]],
        map: { width: 2, height: 1, cells: [0, code] },
      }),
    )
    expect(charset.mode).toBe('ecm')
    expect(charset.background).toBe(6)
    expect(charset.ecmBackgrounds).toEqual([2, 5, 7])
    expect([...map!.cells]).toEqual([0, code])
  })

  it('brings multicolour bitmaps in as bitmap charsets', () => {
    const { charset } = importOf(
      writeCtm({
        version: 8,
        mode: 4,
        registers: [0, 1, 2, 3],
        chars: [A],
        colours: [[9, 10, 11]],
        map: { width: 1, height: 1, cells: [0] },
      }),
    )
    expect(charset.mode).toBe('bitmap')
    expect(charset.colors[0]).toBe(9) // 11
    expect(charset.screenColors[0]).toBe((11 << 4) | 10) // 01, 10
  })

  it('brings hires bitmaps in as hires chars on the paper colour', () => {
    const { result, charset } = importOf(
      writeCtm({
        version: 8,
        mode: 3,
        chars: [A, B, C],
        colours: [
          [0, 7],
          [0, 1],
          [2, 5],
        ],
        map: { width: 3, height: 1, cells: [0, 1, 2] },
      }),
    )
    expect(charset.mode).toBe('hires')
    expect(charset.background).toBe(0)
    expect([...charset.colors.subarray(0, 3)]).toEqual([7, 1, 5])
    expect(result.notes).toHaveLength(2)
    expect(result.notes[1]).toMatch(/1 char has a different paper/)
  })

  it('keeps the first 256 chars of a bigger set the map fits in', () => {
    const chars = Array.from({ length: 300 }, () => A)
    const ok = convertCtm(
      parseCtm(
        writeCtm({
          version: 9,
          chars,
          map: { width: 1, height: 1, cells: [255] },
        }),
      ),
    )
    expect(ok.error).toBeUndefined()
    expect(ok.chars).toBe(256)
    expect(ok.notes[0]).toMatch(/300 chars/)

    const tooMany = convertCtm(
      parseCtm(
        writeCtm({
          version: 9,
          chars,
          map: { width: 1, height: 1, cells: [299] },
        }),
      ),
    )
    expect(tooMany.error).toMatch(/up to 299/)
  })

  it('brings up to 1024 multicolour bitmap chars in as tiles', () => {
    const bitmap = (count: number, cell: number) =>
      convertCtm(
        parseCtm(
          writeCtm({
            version: 8,
            mode: 4,
            chars: Array.from({ length: count }, (_, i) =>
              i === count - 1 ? B : A,
            ),
            colours: Array.from({ length: count }, (_, i) => [i & 15, 2, 3]),
            map: { width: 2, height: 1, cells: [cell, 1] },
          }),
        ),
      )
    const plan = bitmap(600, 599)
    expect(plan.error).toBeUndefined()
    expect(plan.chars).toBe(600)
    expect(plan.notes.join(' ')).toMatch(/600 tiles, more than 256/)
    const { charset, map } = plan.build({ charset: 'cs', map: 'm' })
    expect(charset.mode).toBe('bitmap')
    expect(charset.colors).toHaveLength(600)
    expect(charset.colors[599]).toBe(599 & 15)
    expect([...charset.data.subarray(599 * 8, 600 * 8)]).toEqual(B)
    expect([...map!.cells]).toEqual([599, 1])

    const over = bitmap(1100, 500)
    expect(over.error).toBeUndefined()
    expect(over.chars).toBe(1024)
    expect(over.notes[0]).toMatch(/first 1024; chars 1024-1099/)

    expect(bitmap(1100, 1050).error).toMatch(
      /up to 1050; a bitmap charset holds 1024/,
    )
  })

  it('names the import after the file', () => {
    expect(ctmBaseName('level 1.CTM')).toBe('level 1')
    expect(ctmBaseName('.ctm')).toBe('Imported')
  })
})
