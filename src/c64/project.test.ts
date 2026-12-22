import { describe, expect, it } from 'vitest'
import { createCharmap } from './charmap'
import { createCharset } from './charset'
import { ModelError } from './errors'
import {
  projectColors,
  addAsset,
  createProject,
  duplicateAsset,
  findAsset,
  mapsUsingCharset,
  removeCharset,
  removeMap,
  renameAsset,
  setMapCharset,
  setProjectPalette,
  setSpriteOffset,
  touchProject,
  updateAsset,
} from './project'

const now = new Date('2026-11-06T12:00:00Z')

describe('project', () => {
  it('starts with a sprite set, a charset and a map using it', () => {
    const p = createProject({ name: 'Star Patrol' }, now)
    expect(p.version).toBe(5)
    expect(p.palette).toBe('c64hq')
    expect(p.dateDesigned).toBe('2026-11-06')
    expect([p.spriteSets.length, p.charsets.length, p.maps.length]).toEqual([
      1, 1, 1,
    ])
    expect(p.maps[0].charsetId).toBe(p.charsets[0].id)
  })

  it('switches the display palette', () => {
    const p = createProject()
    expect(setProjectPalette(p, 'pepto').palette).toBe('pepto')
    expect(setProjectPalette(p, 'c64hq')).toBe(p)
    expect(() => setProjectPalette(p, 'nope' as 'pepto')).toThrow(ModelError)
  })

  it('moves placed sprites by an offset, with no key when 0, 0', () => {
    const p = createProject()
    expect(setSpriteOffset(p, { x: 0, y: 0 })).toBe(p)
    const moved = setSpriteOffset(p, { x: -4, y: 3 })
    expect(moved.spriteOffset).toEqual({ x: -4, y: 3 })
    expect(setSpriteOffset(moved, { x: -4, y: 3 })).toBe(moved)
    expect(setSpriteOffset(p, { x: 99, y: -99 }).spriteOffset).toEqual({
      x: 32,
      y: -32,
    })
    expect(setSpriteOffset(moved, { x: 0, y: 0 })).toEqual(p)
    expect('spriteOffset' in setSpriteOffset(moved, { x: 0, y: 0 })).toBe(false)
  })

  it('rejects maps pointing at missing charsets', () => {
    const p = createProject()
    expect(() =>
      addAsset(p, 'maps', createCharmap({ charsetId: 'missing' })),
    ).toThrow(ModelError)
    expect(() => setMapCharset(p, p.maps[0].id, 'missing')).toThrow(ModelError)
  })

  it("won't point a map at a charset without its codes", () => {
    let p = createProject()
    const big = createCharset({
      name: 'Big',
      mode: 'bitmap',
      data: new Uint8Array(500 * 8),
    })
    const wide = createCharmap({
      name: 'Wide',
      charsetId: big.id,
      cells: Uint16Array.from({ length: 1000 }, (_, i) => i % 500),
    })
    p = addAsset(addAsset(p, 'charsets', big), 'maps', wide)
    expect(() => setMapCharset(p, wide.id, p.charsets[0].id)).toThrow(
      /uses char 499/,
    )
    expect(() =>
      removeCharset(p, big.id, { reassignTo: p.charsets[0].id }),
    ).toThrow(/uses char 499/)
    // The text map fits the big charset.
    expect(setMapCharset(p, p.maps[0].id, big.id).maps[0].charsetId).toBe(
      big.id,
    )
  })

  it('will not remove a charset in use unless maps are reassigned', () => {
    let p = createProject()
    const used = p.charsets[0].id
    expect(mapsUsingCharset(p, used)).toHaveLength(1)
    expect(() => removeCharset(p, used)).toThrow(ModelError)
    expect(() => removeCharset(p, used, { reassignTo: used })).toThrow(
      ModelError,
    )
    const other = createCharset({ name: 'Other' })
    p = addAsset(p, 'charsets', other)
    p = removeCharset(p, used, { reassignTo: other.id })
    expect(p.charsets.map((c) => c.id)).toEqual([other.id])
    expect(p.maps[0].charsetId).toBe(other.id)
  })

  it('removes an unused charset directly', () => {
    let p = addAsset(createProject(), 'charsets', createCharset())
    p = removeCharset(p, p.charsets[1].id)
    expect(p.charsets).toHaveLength(1)
  })

  it('updates, renames and duplicates assets', () => {
    let p = createProject()
    const setId = p.spriteSets[0].id
    p = renameAsset(p, 'spriteSets', setId, 'Ships')
    expect(findAsset(p, 'spriteSets', setId)?.name).toBe('Ships')
    expect(() =>
      updateAsset(p, 'maps', p.maps[0].id, (m) => ({ ...m, id: 'x' })),
    ).toThrow(ModelError)
    p = duplicateAsset(p, 'charsets', p.charsets[0].id)
    expect(p.charsets[1].name).toBe('Charset 1 copy')
    expect(p.charsets[1].id).not.toBe(p.charsets[0].id)
    expect(p.charsets[1].data).not.toBe(p.charsets[0].data)
    p = removeMap(p, p.maps[0].id)
    expect(p.maps).toHaveLength(0)
  })

  it('stamps updatedAt on touch', () => {
    const p = createProject({}, now)
    expect(touchProject(p, new Date('2026-12-01T00:00:00Z')).updatedAt).toBe(
      '2026-12-01T00:00:00.000Z',
    )
  })
})

describe('projectColors', () => {
  it('lists the colours in use, in palette order', () => {
    const project = createProject({ name: 'P' })
    const colors = projectColors(project)
    // Defaults: sprites MC 11/1 + sprite colour 10; charset bg 6, chars 14.
    expect(colors).toEqual([1, 6, 10, 11, 14])
  })
})
