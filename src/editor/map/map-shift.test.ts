import { describe, expect, it } from 'vitest'
import { createCharmap } from '@/c64/charmap'
import {
  anchorOffset,
  dropMapRows,
  insertMapRows,
  resizeMap,
  rowDropBetween,
  shiftBetween,
} from './map-shift'

describe('anchorOffset', () => {
  const from = { width: 40, height: 25 }
  const to = { width: 80, height: 50 }
  it('puts new cells on the sides away from the anchor', () => {
    expect(anchorOffset(0, from, to)).toEqual({ x: 0, y: 0 })
    expect(anchorOffset(4, from, to)).toEqual({ x: 20, y: 12 })
    expect(anchorOffset(5, from, to)).toEqual({ x: 40, y: 12 })
    expect(anchorOffset(8, from, to)).toEqual({ x: 40, y: 25 })
  })
  it('cuts from the sides away from the anchor', () => {
    expect(anchorOffset(8, to, from)).toEqual({ x: -40, y: -25 })
    expect(anchorOffset(1, to, from)).toEqual({ x: -20, y: 0 })
  })
})

describe('shiftBetween', () => {
  it('knows a resize moved the content, both ways', () => {
    const map = createCharmap({ charsetId: 'cs', width: 40, height: 25 })
    const left = resizeMap(map, 80, 25, { x: 40, y: 0 })
    expect(shiftBetween(map, left)).toEqual({ dx: 40, dy: 0 })
    expect(shiftBetween(left, map)).toEqual({ dx: -40, dy: 0 })
    const right = resizeMap(map, 80, 25)
    expect(shiftBetween(map, right)).toBeNull()
    expect(shiftBetween(left, right)).toBeNull()
  })
})

describe('rowDropBetween', () => {
  it('knows rows were dropped, and undone', () => {
    const map = createCharmap({ charsetId: 'cs', width: 40, height: 25 })
    const dropped = dropMapRows(map, 10, 2)
    expect(rowDropBetween(map, dropped)).toEqual({
      y: 10,
      count: 2,
      undo: false,
    })
    expect(rowDropBetween(dropped, map)).toEqual({
      y: 10,
      count: 2,
      undo: true,
    })
    expect(rowDropBetween(map, resizeMap(map, 40, 50))).toBeNull()
  })
  it('knows rows were inserted (a drop the other way), and undone', () => {
    const map = createCharmap({ charsetId: 'cs', width: 40, height: 25 })
    const inserted = insertMapRows(map, 10, 2)
    expect(rowDropBetween(map, inserted)).toEqual({
      y: 10,
      count: 2,
      undo: true,
    })
    expect(rowDropBetween(inserted, map)).toEqual({
      y: 10,
      count: 2,
      undo: false,
    })
  })
})
