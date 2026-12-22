import { describe, expect, it } from 'vitest'
import {
  copyRegion,
  createCharmap,
  decodeEcm,
  canInsertRows,
  dropRows,
  insertRows,
  encodeEcm,
  fillRect,
  floodFillMap,
  getCell,
  pasteRegion,
  resizeCharmap,
  setCell,
  setMapBlank,
} from './charmap'

const map = () => createCharmap({ charsetId: 'cs' })

describe('charmap', () => {
  it('defaults to one 40×25 screen', () => {
    const m = map()
    expect([m.width, m.height, m.cells.length]).toEqual([40, 25, 1000])
    expect(() => createCharmap({ charsetId: 'cs', width: 0 })).toThrow(
      RangeError,
    )
    expect(() => createCharmap({ charsetId: 'cs', height: 1025 })).toThrow(
      RangeError,
    )
  })

  it('sets and gets screen codes', () => {
    const m = setCell(map(), 39, 24, 255)
    expect(getCell(m, 39, 24)).toBe(255)
    expect(m.cells[999]).toBe(255)
    expect(setCell(m, 39, 24, 255)).toBe(m)
    expect(() => setCell(m, 40, 0, 1)).toThrow(RangeError)
    expect(() => setCell(m, 0, 0, 1024)).toThrow(RangeError)
  })

  it('resizes keeping the top-left', () => {
    const m = setCell(setCell(map(), 0, 0, 1), 39, 0, 2)
    const small = resizeCharmap(m, 10, 2, { fill: 32 })
    expect([getCell(small, 0, 0), getCell(small, 9, 1)]).toEqual([1, 0])
    const big = resizeCharmap(small, 12, 3, { fill: 32 })
    expect([
      getCell(big, 0, 0),
      getCell(big, 11, 0),
      getCell(big, 0, 2),
    ]).toEqual([1, 32, 32])
  })

  it('resizes with the content moved, to add cells at the start', () => {
    const m = setCell(setCell(map(), 0, 0, 1), 39, 24, 2)
    // A screen to the left and one above: content moves right and down.
    const grown = resizeCharmap(m, 80, 50, { at: { x: 40, y: 25 }, fill: 32 })
    expect([
      getCell(grown, 40, 25),
      getCell(grown, 79, 49),
      getCell(grown, 0, 0),
      getCell(grown, 39, 49),
    ]).toEqual([1, 2, 32, 32])
    // And back: the start cut off.
    const back = resizeCharmap(grown, 40, 25, { at: { x: -40, y: -25 } })
    expect([...back.cells]).toEqual([...m.cells])
    // Cut off on one side, grown on the other.
    const moved = resizeCharmap(m, 40, 25, { at: { x: -39, y: 24 }, fill: 9 })
    expect([getCell(moved, 0, 24), getCell(moved, 1, 24)]).toEqual([0, 9])
    expect(getCell(moved, 0, 23)).toBe(9)
    expect(() => resizeCharmap(m, 40, 25, { at: { x: 0.5, y: 0 } })).toThrow(
      RangeError,
    )
  })

  it('fills, copies and pastes rectangles, clipped to the map', () => {
    let m = fillRect(map(), 38, 23, 5, 5, 7)
    expect([getCell(m, 39, 24), getCell(m, 37, 24)]).toEqual([7, 0])
    const region = copyRegion(m, 38, 23, 4, 4)
    expect([region.width, region.height]).toEqual([2, 2])
    m = pasteRegion(m, region, -1, 0)
    expect([getCell(m, 0, 0), getCell(m, 0, 1), getCell(m, 1, 0)]).toEqual([
      7, 7, 0,
    ])
  })

  it('encodes ECM screen codes', () => {
    expect(encodeEcm(1, 3)).toBe(0xc1)
    expect(decodeEcm(0xc1)).toEqual({ char: 1, background: 3 })
    expect(() => encodeEcm(64, 0)).toThrow(RangeError)
    expect(() => encodeEcm(0, 4)).toThrow(RangeError)
  })
})

describe('blank char and flood fill', () => {
  it('erases and grows with the blank char', () => {
    const m = createCharmap({ charsetId: 'cs', width: 2, height: 1, blank: 32 })
    expect([...m.cells]).toEqual([32, 32])
    expect(map().blank).toBe(0)
    const grown = resizeCharmap(setMapBlank(m, 5), 3, 1)
    expect([...grown.cells]).toEqual([32, 32, 5])
    expect(() => setMapBlank(m, 1024)).toThrow(RangeError)
  })

  it('fills the connected area only', () => {
    let m = createCharmap({ charsetId: 'cs', width: 4, height: 3 })
    for (let y = 0; y < 3; y++) m = setCell(m, 2, y, 9) // a wall
    const filled = floodFillMap(m, 0, 0, 1)
    expect(getCell(filled, 1, 2)).toBe(1)
    expect(getCell(filled, 3, 0)).toBe(0)
    expect(getCell(filled, 2, 1)).toBe(9)
    expect(floodFillMap(filled, 0, 0, 1)).toBe(filled)
  })
})

describe('dropRows', () => {
  const rows = (blank = 0) =>
    createCharmap({
      charsetId: 'cs',
      width: 2,
      height: 4,
      blank,
      cells: [1, 1, 2, 2, 3, 3, 4, 4],
    })

  it('moves the rows above down and blanks the top', () => {
    expect([...dropRows(rows(), 2).cells]).toEqual([0, 0, 1, 1, 2, 2, 4, 4])
    expect([...dropRows(rows(9), 0).cells]).toEqual([9, 9, 2, 2, 3, 3, 4, 4])
    expect([...dropRows(rows(), 3).cells]).toEqual([0, 0, 1, 1, 2, 2, 3, 3])
    expect([...dropRows(rows(), 1, 2).cells]).toEqual([0, 0, 0, 0, 1, 1, 4, 4])
  })

  it('moves cell colours along', () => {
    const m = {
      ...rows(),
      cellColors: Uint8Array.from({ length: 24 }, (_, i) => i % 16),
    }
    const next = dropRows(m, 1)
    expect([...next.cellColors!.subarray(0, 6)]).toEqual(Array(6).fill(0xff))
    expect([...next.cellColors!.subarray(6, 12)]).toEqual([0, 1, 2, 3, 4, 5])
    expect([...next.cellColors!.subarray(12)]).toEqual([
      ...m.cellColors.subarray(12),
    ])
  })

  it('refuses rows off the map', () => {
    expect(() => dropRows(rows(), 4)).toThrow(RangeError)
    expect(() => dropRows(rows(), 3, 2)).toThrow(RangeError)
    expect(() => dropRows(rows(), 0, 0)).toThrow(RangeError)
  })
})

describe('insertRows', () => {
  const map = (cells: Array<number>, blank = 0) =>
    createCharmap({
      charsetId: 'cs',
      width: 2,
      height: cells.length / 2,
      blank,
      cells,
    })

  it('pushes the rows up and leaves blank rows at y', () => {
    const m = map([0, 0, 1, 1, 2, 2, 3, 3])
    expect([...insertRows(m, 2).cells]).toEqual([1, 1, 2, 2, 0, 0, 3, 3])
    expect([...insertRows(m, 3).cells]).toEqual([1, 1, 2, 2, 3, 3, 0, 0])
    const two = map([9, 9, 9, 9, 1, 1, 2, 2, 3, 3], 9)
    expect([...insertRows(two, 2, 2).cells]).toEqual([
      1, 1, 2, 2, 9, 9, 9, 9, 3, 3,
    ])
  })

  it('is undone by dropping the same rows', () => {
    const m = map([0, 0, 1, 1, 2, 2, 3, 3])
    expect([...dropRows(insertRows(m, 2), 2).cells]).toEqual([...m.cells])
  })

  it('moves cell colours along', () => {
    const m = {
      ...map([0, 0, 1, 1, 2, 2, 3, 3]),
      cellColors: Uint8Array.from({ length: 24 }, (_, i) => i % 16),
    }
    const next = insertRows(m, 1).cellColors!
    expect([...next.subarray(0, 6)]).toEqual([...m.cellColors.subarray(6, 12)])
    expect([...next.subarray(6, 12)]).toEqual(Array(6).fill(0xff))
    expect([...next.subarray(12)]).toEqual([...m.cellColors.subarray(12)])
  })

  it('needs blank rows at the top and rows to push', () => {
    const m = map([0, 0, 0, 1, 2, 2, 3, 3])
    expect(canInsertRows(m, 1)).toBe(true)
    expect(canInsertRows(m, 1, 2)).toBe(false) // row 1 isn't blank
    expect(canInsertRows(m, 0)).toBe(false)
    expect(canInsertRows(m, 4)).toBe(false)
    expect(canInsertRows(m, 1, 0)).toBe(false)
    expect(() => insertRows(m, 1, 2)).toThrow(RangeError)
  })
})
