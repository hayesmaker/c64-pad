import { describe, expect, it } from 'vitest'
import { foldRail } from './rail-fold'
import type { MapTool } from './use-map-strokes'

const TOOLS: Array<MapTool> = [
  'paint',
  'erase',
  'fill',
  'pick',
  'select',
  'sprite',
  'pan',
  'pin',
]

describe('foldRail', () => {
  it('folds nothing with room for every button (or before measuring)', () => {
    expect(foldRail(TOOLS, 537, false).size).toBe(0)
    expect(foldRail(TOOLS, 0, false).size).toBe(0)
  })

  it('folds only what does not fit, the least used first', () => {
    // The test tablet, on a text and a bitmap map (with the Colour tool).
    expect([...foldRail(TOOLS, 483, false)]).toEqual(['attributes', 'grid'])
    expect([...foldRail([...TOOLS, 'colour'], 483, false)]).toEqual([
      'attributes',
      'grid',
      'pin',
    ])
  })

  it('folds everything it can on small screens', () => {
    expect(foldRail(TOOLS, 900, true).size).toBe(6)
  })
})
