import { describe, expect, it } from 'vitest'
import { createCharmap } from '@/c64/charmap'
import {
  createCharset,
  setAttributeName,
  setCharAttribute,
} from '@/c64/charset'
import { bytesToBase64 } from './bytes'
import { PROJECT_VERSION, createProject } from '@/c64/project'
import { setSpritePixel } from '@/c64/sprite'
import { updateSprite } from '@/c64/sprite-set'
import {
  ProjectFileError,
  exportProjectFile,
  importProjectFile,
} from './project-file'

function sampleProject() {
  const p = createProject({ name: 'Star Patrol', program: 'Game' })
  const set = p.spriteSets[0]
  const spriteId = set.sprites[0].id
  return {
    ...p,
    spriteSets: [
      updateSprite(set, spriteId, (s) => setSpritePixel(s, 3, 4, 2)),
    ],
  }
}

describe('.c64pad files', () => {
  it('round-trips a project including pixel bytes', () => {
    const p = sampleProject()
    const text = exportProjectFile(p)
    const back = importProjectFile(text)
    expect(back).toEqual(p)
    expect(back.spriteSets[0].sprites[0].data).toBeInstanceOf(Uint8Array)
  })

  it('keeps the offset of placed sprites, and drops one that is not valid', () => {
    const p = { ...createProject(), spriteOffset: { x: -4, y: 3 } }
    const text = exportProjectFile(p)
    expect(importProjectFile(text).spriteOffset).toEqual({ x: -4, y: 3 })
    for (const bad of [{ x: 33, y: 0 }, { x: 1.5, y: 0 }, { x: 0, y: 0 }, 7]) {
      const file = JSON.parse(text)
      file.project.spriteOffset = bad
      expect('spriteOffset' in importProjectFile(JSON.stringify(file))).toBe(
        false,
      )
    }
  })

  it('keeps the palette, and gives v1 projects Colodore', () => {
    const p = { ...sampleProject(), palette: 'pepto' as const }
    expect(importProjectFile(exportProjectFile(p)).palette).toBe('pepto')
    const json = JSON.parse(exportProjectFile(p))
    json.version = 1
    json.project.version = 1
    delete json.project.palette
    const v1 = importProjectFile(JSON.stringify(json))
    expect(v1.version).toBe(PROJECT_VERSION)
    expect(v1.palette).toBe('colodore')
    json.project.palette = 'made-up'
    expect(importProjectFile(JSON.stringify(json)).palette).toBe('colodore')
  })

  it('keeps char attributes, and gives v2 charsets none', () => {
    const p = sampleProject()
    const cs = setAttributeName(
      setCharAttribute(p.charsets[0], 5, 3),
      3,
      'Ladder',
    )
    const withAttrs = { ...p, charsets: [cs] }
    const back = importProjectFile(exportProjectFile(withAttrs))
    expect(back.charsets[0].attributes[5]).toBe(3)
    expect(back.charsets[0].attributes).toBeInstanceOf(Uint8Array)
    expect(back.charsets[0].attributeNames[3]).toBe('Ladder')

    const json = JSON.parse(exportProjectFile(p))
    json.version = 2
    json.project.version = 2
    delete json.project.charsets[0].attributes
    delete json.project.charsets[0].attributeNames
    const v2 = importProjectFile(JSON.stringify(json))
    expect(v2.version).toBe(PROJECT_VERSION)
    expect([...v2.charsets[0].attributes].every((a) => a === 0)).toBe(true)
    expect(v2.charsets[0].attributeNames).toHaveLength(16)
    expect(v2.charsets[0].attributeNames.every((n) => n === '')).toBe(true)
  })

  it('round-trips a bitmap charset of more than 256 tiles and its map', () => {
    const p = sampleProject()
    const cs = createCharset({
      name: 'Big',
      mode: 'bitmap',
      data: new Uint8Array(600 * 8).fill(0x55),
    })
    const map = createCharmap({
      name: 'Wide',
      charsetId: cs.id,
      width: 3,
      height: 1,
      cells: Uint16Array.of(0, 300, 599),
    })
    const big = { ...p, charsets: [...p.charsets, cs], maps: [...p.maps, map] }
    const text = exportProjectFile(big)
    expect(text).toContain('"$words"')
    const back = importProjectFile(text)
    expect(back).toEqual(big)
    expect(back.maps[1].cells).toBeInstanceOf(Uint16Array)
    expect([...back.maps[1].cells]).toEqual([0, 300, 599])
    expect(back.charsets[1].colors).toHaveLength(600)
  })

  it('widens v4 byte cells to 16 bits, keeping every value', () => {
    const p = sampleProject()
    const cells = Uint8Array.from({ length: 1000 }, (_, i) => (i * 7) % 256)
    const json = JSON.parse(exportProjectFile(p))
    json.version = 4
    json.project.version = 4
    json.project.maps[0].cells = { $bytes: bytesToBase64(cells) }
    const v4 = importProjectFile(JSON.stringify(json))
    expect(v4.version).toBe(PROJECT_VERSION)
    expect(v4.maps[0].cells).toBeInstanceOf(Uint16Array)
    expect([...v4.maps[0].cells]).toEqual([...cells])
  })

  it("rejects a map using chars its charset doesn't have", () => {
    const p = sampleProject()
    const json = JSON.parse(exportProjectFile(p))
    const words = new Uint8Array(2000)
    words[0] = 0x2c // 300
    words[1] = 0x01
    json.project.maps[0].cells = { $words: bytesToBase64(words) }
    expect(() => importProjectFile(JSON.stringify(json))).toThrow(
      /uses char 300/,
    )
  })

  it('stores bytes as base64, not number arrays', () => {
    const text = exportProjectFile(sampleProject())
    expect(text).toContain('"$bytes"')
    expect(JSON.parse(text).format).toBe('c64pad-project')
  })

  it('rejects other JSON, newer versions and damaged data', () => {
    expect(() => importProjectFile('not json')).toThrow(ProjectFileError)
    expect(() => importProjectFile('{"format":"other"}')).toThrow(
      ProjectFileError,
    )
    const json = JSON.parse(exportProjectFile(sampleProject()))
    json.project.version = 99
    expect(() => importProjectFile(JSON.stringify(json))).toThrow(
      /newer C64-Pad/,
    )
    json.project.version = 1
    json.project.maps[0].charsetId = 'missing'
    expect(() => importProjectFile(JSON.stringify(json))).toThrow(/damaged/)
  })
})
