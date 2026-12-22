import { describe, expect, it } from 'vitest'
import { exportProjectFile, importProjectFile } from '@/storage/project-file'
import {
  canInsertRows,
  createCharmap,
  dropRows,
  insertRows,
  resizeCharmap,
} from './charmap'
import { importAssets, requiredSpriteSets } from './import-assets'
import {
  addMapSprite,
  mapSpriteAt,
  mapSprites,
  moveMapSprite,
  placedSprite,
  removeMapSprite,
  spriteFootprint,
} from './map-sprites'
import { addAsset, createProject, removeSpriteSet } from './project'
import { createSprite } from './sprite'
import { createSpriteSet } from './sprite-set'
import type { Charmap } from './charmap'

const place = (map: Charmap, id: string, x: number, y: number) =>
  addMapSprite(map, { id, setId: 'set', spriteId: 'sprite', x, y })
/** "a:1,2 b:3,4" */
const cells = (map: Charmap) =>
  mapSprites(map)
    .map((s) => `${s.id}:${s.x},${s.y}`)
    .join(' ')
const three = () => {
  const map = createCharmap({ charsetId: 'cs' })
  return place(place(place(map, 'a', 1, 4), 'b', 2, 10), 'c', 3, 20)
}

describe('sprites placed on a map', () => {
  it('are added, moved (kept on the map) and removed', () => {
    const map = three()
    expect(cells(moveMapSprite(map, 'b', 50, -1))).toBe('a:1,4 b:39,0 c:3,20')
    expect(moveMapSprite(map, 'b', 2, 10)).toBe(map)
    expect(cells(removeMapSprite(map, 'a'))).toBe('b:2,10 c:3,20')
    expect(removeMapSprite(map, 'z')).toBe(map)
    expect(() => place(map, 'd', 40, 0)).toThrow(RangeError)
  })

  it('leave no trace in a map without any', () => {
    const map = createCharmap({ charsetId: 'cs' })
    expect('sprites' in map).toBe(false)
    expect('sprites' in removeMapSprite(place(map, 'a', 0, 0), 'a')).toBe(false)
  })

  it('follow dropped and inserted rows', () => {
    const map = three()
    const dropped = dropRows(map, 9, 3)
    expect(cells(dropped)).toBe('a:1,7 c:3,20')
    expect(cells(insertRows(dropped, 9, 3))).toBe('a:1,4 c:3,20')
    // Row 4's sprite would be pushed off the top.
    expect(canInsertRows(map, 10, 4)).toBe(true)
    expect(canInsertRows(map, 10, 5)).toBe(false)
  })

  it('move with the content on a resize, and go when cut off', () => {
    const map = three()
    expect(cells(resizeCharmap(map, 80, 50, { at: { x: 40, y: 25 } }))).toBe(
      'a:41,29 b:42,35 c:43,45',
    )
    expect(cells(resizeCharmap(map, 40, 12, { at: { x: -2, y: 0 } }))).toBe(
      'b:0,10',
    )
  })

  it('are found by the cells they cover, the topmost first', () => {
    const wide = createSprite({ expandX: true })
    const small = createSprite()
    const set = createSpriteSet({ sprites: [wide, small] })
    const project = addAsset(createProject(), 'spriteSets', set)
    let map = createCharmap({ charsetId: 'cs' })
    const at = { setId: set.id, x: 2, y: 2 }
    map = addMapSprite(map, { ...at, id: 'wide', spriteId: wide.id })
    map = addMapSprite(map, { ...at, id: 'small', spriteId: small.id })
    expect(spriteFootprint(wide)).toEqual({
      width: 48,
      height: 21,
      cols: 6,
      rows: 3,
      top: 3,
    })
    expect(spriteFootprint({ expandX: false, expandY: true })).toMatchObject({
      rows: 6,
      top: 6,
    })
    expect(mapSpriteAt(project, map, 4, 4)?.id).toBe('small')
    expect(mapSpriteAt(project, map, 7, 4)?.id).toBe('wide')
    expect(mapSpriteAt(project, map, 8, 4)).toBeUndefined()
    expect(mapSpriteAt(project, map, 2, 5)).toBeUndefined()
  })
})

describe('placed sprites in a project', () => {
  const withPlaced = () => {
    const base = createProject({ name: 'Game' })
    const set = base.spriteSets[0]
    const map = addMapSprite(base.maps[0], {
      setId: set.id,
      spriteId: set.sprites[0].id,
      x: 7,
      y: 8,
    })
    return { ...base, maps: [map] }
  }

  it('are saved and opened again', () => {
    const project = withPlaced()
    const text = exportProjectFile(project)
    expect(importProjectFile(text)).toEqual(project)
    // An older version cut the map smaller but kept the sprite's cell.
    const off = importProjectFile(text.replace('"x": 7', '"x": 40'))
    expect('sprites' in off.maps[0]).toBe(false)
    expect(() =>
      importProjectFile(text.replace(/"spriteId": "[^"]+"/, '"spriteId": 5')),
    ).toThrow(/damaged/)
  })

  it('stay when their sprite set is deleted', () => {
    const project = withPlaced()
    const gone = removeSpriteSet(project, project.spriteSets[0].id)
    expect(mapSprites(gone.maps[0])).toHaveLength(1)
    expect(placedSprite(gone, mapSprites(gone.maps[0])[0])).toBeNull()
  })

  it('bring their sprite set along to another project', () => {
    const source = withPlaced()
    const picks = [{ kind: 'maps' as const, id: source.maps[0].id }]
    const target = createProject()
    expect([...requiredSpriteSets(target, source, picks)]).toEqual([
      source.spriteSets[0].id,
    ])
    const next = importAssets(target, source, picks)
    expect(placedSprite(next, mapSprites(next.maps[1])[0])).not.toBeNull()
    // Changed here: a copy comes in, and the placed sprite follows it.
    const other = {
      ...source,
      maps: [],
      spriteSets: [{ ...source.spriteSets[0], name: 'Mine' }],
    }
    const both = importAssets(other, source, picks)
    expect(mapSprites(both.maps[0])[0].setId).toBe(both.spriteSets[1].id)
  })
})
