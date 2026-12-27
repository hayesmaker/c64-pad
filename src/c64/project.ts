import { createCharmap } from './charmap'
import { charColor, charCount, codeCount, createCharset } from './charset'
import { ModelError } from './errors'
import { newId } from './ids'
import { createSpriteSet } from './sprite-set'
import type { Charmap } from './charmap'
import type { Charset } from './charset'
import { DEFAULT_PALETTE_ID, isPaletteId } from './palette'
import type { C64Color, PaletteId } from './palette'
import type { SpriteSet } from './sprite-set'

/** Bump when the stored shape changes; persistence migrates older versions. */
export const PROJECT_VERSION = 5

/** The unit of saving and export: holds any number of sprite sets, charsets and maps. */
export interface Project {
  readonly version: typeof PROJECT_VERSION
  readonly id: string
  readonly name: string
  /** The program the designs are for (worksheet "Program" field). */
  readonly program: string
  readonly notes: string
  /** How colours are shown (display only; data stores colour indices). */
  readonly palette: PaletteId
  /** Worksheet "Date designed", YYYY-MM-DD. */
  readonly dateDesigned: string
  readonly createdAt: string
  readonly updatedAt: string
  readonly spriteSets: ReadonlyArray<SpriteSet>
  readonly charsets: ReadonlyArray<Charset>
  readonly maps: ReadonlyArray<Charmap>
  /**
   * Pixels to draw the sprites placed on maps right of and below their place,
   * for games that line them up differently. No key when 0, 0.
   */
  readonly spriteOffset?: SpriteOffset
  /**
   * Earlier versions (their updatedAt) this one carries on from: those that
   * left a device, as a file or to the cloud, oldest first. An import uses it
   * to tell a file that carries on from this device's copy from one that
   * doesn't. The 3DS and Amiga keep it as it is. No key when there are none.
   */
  readonly history?: ReadonlyArray<string>
}

/** The most versions a project remembers. */
export const MAX_HISTORY = 50

export interface SpriteOffset {
  readonly x: number
  readonly y: number
}

export const NO_OFFSET: SpriteOffset = { x: 0, y: 0 }
/** The most a placed sprite can be moved, each way. */
export const MAX_SPRITE_OFFSET = 32

export type AssetKind = 'spriteSets' | 'charsets' | 'maps'

/** A new project with one sprite set, one charset and a 40×25 map using it. */
export function createProject(
  init: Partial<Omit<Project, 'version'>> = {},
  now: Date = new Date(),
): Project {
  const charset = createCharset({ name: 'Charset 1' })
  const iso = now.toISOString()
  const project: Project = {
    version: PROJECT_VERSION,
    id: newId(),
    name: 'Untitled project',
    program: '',
    notes: '',
    palette: DEFAULT_PALETTE_ID,
    dateDesigned: iso.slice(0, 10),
    createdAt: iso,
    updatedAt: iso,
    spriteSets: [createSpriteSet({ name: 'Sprites 1' })],
    charsets: [charset],
    maps: [createCharmap({ name: 'Map 1', charsetId: charset.id })],
    ...init,
  }
  checkIntegrity(project)
  return project
}

/** Throws if any map points at a charset that isn't in the project. */
export function checkIntegrity(project: Project): void {
  const ids = new Set<string>()
  for (const asset of [
    ...project.spriteSets,
    ...project.charsets,
    ...project.maps,
  ]) {
    if (ids.has(asset.id))
      throw new ModelError(`Duplicate asset id ${asset.id}`)
    ids.add(asset.id)
  }
  for (const map of project.maps) {
    if (!project.charsets.some((c) => c.id === map.charsetId)) {
      throw new ModelError(
        `Map ${map.name} uses missing charset ${map.charsetId}`,
      )
    }
  }
}

/** The highest code in the map (its cells and its blank). */
export function highestCode(map: Charmap): number {
  let max = map.blank
  for (const c of map.cells) if (c > max) max = c
  return max
}

/** Whether every code in the map has a char in the charset. */
export function mapFitsCharset(map: Charmap, cs: Charset): boolean {
  return highestCode(map) < codeCount(cs)
}

/**
 * Throws unless every map's codes fit its charset. Scans every cell, so it
 * runs on load and when a map changes charset, not on every edit.
 */
export function checkMapCodes(project: Project): void {
  for (const map of project.maps) {
    const cs = project.charsets.find((c) => c.id === map.charsetId)
    if (cs && !mapFitsCharset(map, cs)) {
      throw new ModelError(
        `Map ${map.name} uses char ${highestCode(map)}; charset ${cs.name} has ${codeCount(cs)}`,
      )
    }
  }
}

/** Stamp the modification time (call when saving). */
export function touchProject(
  project: Project,
  now: Date = new Date(),
): Project {
  return { ...project, updatedAt: now.toISOString() }
}

export function renameProject(project: Project, name: string): Project {
  return { ...project, name }
}

/** Show the project in another palette. Returns the same project if unchanged. */
export function setProjectPalette(
  project: Project,
  palette: PaletteId,
): Project {
  if (!isPaletteId(palette)) throw new ModelError(`Unknown palette ${palette}`)
  return project.palette === palette ? project : { ...project, palette }
}

/** Move the pictures of all placed sprites (kept within the limits). */
export function setSpriteOffset(project: Project, at: SpriteOffset): Project {
  const limit = (n: number) =>
    Math.max(-MAX_SPRITE_OFFSET, Math.min(MAX_SPRITE_OFFSET, Math.round(n)))
  const [x, y] = [limit(at.x), limit(at.y)]
  const now = project.spriteOffset ?? NO_OFFSET
  if (now.x === x && now.y === y) return project
  if (x !== 0 || y !== 0) return { ...project, spriteOffset: { x, y } }
  const { spriteOffset: _none, ...rest } = project
  return rest
}

/** A stored offset, or null if it's none or not a valid one. */
export function readSpriteOffset(v: unknown): SpriteOffset | null {
  if (typeof v !== 'object' || v === null) return null
  const { x, y } = v as Partial<SpriteOffset>
  const ok = (n: unknown): n is number =>
    Number.isInteger(n) && Math.abs(n as number) <= MAX_SPRITE_OFFSET
  return ok(x) && ok(y) && (x !== 0 || y !== 0) ? { x, y } : null
}

/** Stored earlier versions, or null if there are none. */
export function readHistory(v: unknown): Array<string> | null {
  if (!Array.isArray(v)) return null
  const versions = v.filter((x) => typeof x === 'string').slice(-MAX_HISTORY)
  return versions.length ? versions : null
}

/** The project as it leaves this device: this version joins its history. */
export function withCheckpoint(project: Project): Project {
  const history = project.history ?? []
  if (history.includes(project.updatedAt)) return project
  return {
    ...project,
    history: [...history, project.updatedAt].slice(-MAX_HISTORY),
  }
}

// ---- generic asset helpers

type AssetOf<TKind extends AssetKind> = Project[TKind][number]

export function findAsset<TKind extends AssetKind>(
  project: Project,
  kind: TKind,
  id: string,
): AssetOf<TKind> | undefined {
  return (project[kind] as ReadonlyArray<AssetOf<TKind>>).find(
    (a) => a.id === id,
  )
}

function requireAsset<TKind extends AssetKind>(
  project: Project,
  kind: TKind,
  id: string,
) {
  const asset = findAsset(project, kind, id)
  if (!asset) throw new ModelError(`No ${kind} entry ${id}`)
  return asset
}

function replaceList<TKind extends AssetKind>(
  project: Project,
  kind: TKind,
  list: Array<AssetOf<TKind>>,
): Project {
  return { ...project, [kind]: list }
}

/** Apply a change to one asset. The id cannot be changed; integrity is checked. */
export function updateAsset<TKind extends AssetKind>(
  project: Project,
  kind: TKind,
  id: string,
  change: (asset: AssetOf<TKind>) => AssetOf<TKind>,
): Project {
  const current = requireAsset(project, kind, id)
  const next = change(current)
  if (next === current) return project
  if (next.id !== id) throw new ModelError('updateAsset cannot change an id')
  const list = (project[kind] as ReadonlyArray<AssetOf<TKind>>).map((a) =>
    a.id === id ? next : a,
  )
  const updated = replaceList(project, kind, list)
  checkIntegrity(updated)
  return updated
}

export function addAsset<TKind extends AssetKind>(
  project: Project,
  kind: TKind,
  asset: AssetOf<TKind>,
): Project {
  const updated = replaceList(project, kind, [
    ...(project[kind] as ReadonlyArray<AssetOf<TKind>>),
    asset,
  ])
  checkIntegrity(updated)
  return updated
}

export function renameAsset(
  project: Project,
  kind: AssetKind,
  id: string,
  name: string,
): Project {
  return updateAsset(project, kind, id, (a) => ({ ...a, name }))
}

// ---- specific rules

export function mapsUsingCharset(
  project: Project,
  charsetId: string,
): Array<Charmap> {
  return project.maps.filter((m) => m.charsetId === charsetId)
}

export function removeSpriteSet(project: Project, id: string): Project {
  requireAsset(project, 'spriteSets', id)
  return {
    ...project,
    spriteSets: project.spriteSets.filter((s) => s.id !== id),
  }
}

export function removeMap(project: Project, id: string): Project {
  requireAsset(project, 'maps', id)
  return { ...project, maps: project.maps.filter((m) => m.id !== id) }
}

/**
 * Remove a charset. If maps use it, `reassignTo` must name another charset
 * for them; otherwise this throws.
 */
export function removeCharset(
  project: Project,
  id: string,
  { reassignTo }: { reassignTo?: string } = {},
): Project {
  requireAsset(project, 'charsets', id)
  const users = mapsUsingCharset(project, id)
  if (users.length > 0) {
    if (!reassignTo) {
      throw new ModelError(
        `Charset is used by ${users.map((m) => m.name).join(', ')}; choose another charset for them first`,
      )
    }
    if (reassignTo === id)
      throw new ModelError('Cannot reassign maps to the charset being removed')
    requireAsset(project, 'charsets', reassignTo)
  }
  const updated: Project = {
    ...project,
    charsets: project.charsets.filter((c) => c.id !== id),
    maps: project.maps.map((m) =>
      m.charsetId === id && reassignTo ? { ...m, charsetId: reassignTo } : m,
    ),
  }
  checkIntegrity(updated)
  checkMapCodes(updated)
  return updated
}

/** Point a map at a different charset in the project. */
export function setMapCharset(
  project: Project,
  mapId: string,
  charsetId: string,
): Project {
  requireAsset(project, 'charsets', charsetId)
  const updated = updateAsset(project, 'maps', mapId, (m) => ({
    ...m,
    charsetId,
  }))
  checkMapCodes(updated)
  return updated
}

/** Copy an asset with a new id (and " copy" name) after the original. */
export function duplicateAsset(
  project: Project,
  kind: AssetKind,
  id: string,
): Project {
  const original = requireAsset(project, kind, id)
  const copy = structuredClone(original)
  const renamed = { ...copy, id: newId(), name: `${original.name} copy` }
  const list = [...(project[kind] as ReadonlyArray<AssetOf<typeof kind>>)]
  list.splice(list.indexOf(original) + 1, 0, renamed)
  const updated = replaceList(project, kind, list)
  checkIntegrity(updated)
  return updated
}

/**
 * Colours the project already uses (screen and shared registers, sprite and
 * char colours), in palette order: Zen mode's quick picks.
 */
export function projectColors(project: Project): Array<C64Color> {
  const used = new Set<number>()
  for (const set of project.spriteSets) {
    used.add(set.multicolor1).add(set.multicolor2)
    for (const s of set.sprites) used.add(s.color)
  }
  for (const cs of project.charsets) {
    used.add(cs.background)
    if (cs.mode === 'multicolor') used.add(cs.multicolor1).add(cs.multicolor2)
    if (cs.mode === 'ecm') cs.ecmBackgrounds.forEach((c) => used.add(c))
    if (cs.mode === 'bitmap')
      for (const v of cs.screenColors) used.add(v >> 4).add(v & 15)
    for (let i = 0; i < charCount(cs); i++) used.add(charColor(cs, i))
  }
  return [...used].sort((a, b) => a - b)
}
