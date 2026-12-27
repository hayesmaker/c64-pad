import { newId } from '@/c64/ids'
import { withCheckpoint } from '@/c64/project'
import type { AssetKind, Project } from '@/c64/project'
import type { ProjectSummary } from './repository'

/**
 * Importing a project that is already on this device: how the incoming
 * version compares with this device's, and putting it in its place.
 */
export type ImportStatus =
  /** The very same version. */
  | 'same'
  /** Made from this device's version: replacing loses nothing. */
  | 'continues'
  /** This device's version was made from it: replacing goes back. */
  | 'older'
  /** Another name: maybe a copy, as the 3DS and Amiga keep a copy's id. */
  | 'renamed'
  /** Each may have changes the other doesn't. */
  | 'unsure'

export function importStatus(local: Project, incoming: Project): ImportStatus {
  if (incoming.updatedAt === local.updatedAt) {
    // Dates can't be trusted alone: another device's clock may be wrong.
    return sameContent(local, incoming) ? 'same' : 'unsure'
  }
  if (local.history?.includes(incoming.updatedAt)) return 'older'
  if (incoming.name !== local.name) return 'renamed'
  return incoming.history?.includes(local.updatedAt) ? 'continues' : 'unsure'
}

export interface ImportChanges {
  /** In both, but different. */
  changed: Array<string>
  /** Only in the incoming version. */
  added: Array<string>
  /** Only in this device's version: replacing deletes them. */
  removed: Array<string>
  /** Name, notes, palette and so on. */
  details: boolean
}

const KINDS: ReadonlyArray<AssetKind> = ['spriteSets', 'charsets', 'maps']
const DETAILS = [
  'name',
  'program',
  'notes',
  'palette',
  'dateDesigned',
  'spriteOffset',
] as const

/** What replacing `local` with `incoming` would do, by asset name. */
export function importChanges(
  local: Project,
  incoming: Project,
): ImportChanges {
  const out: ImportChanges = {
    changed: [],
    added: [],
    removed: [],
    details: DETAILS.some((k) => !sameValue(local[k], incoming[k])),
  }
  for (const kind of KINDS) {
    const mine = new Map(local[kind].map((a) => [a.id, a]))
    for (const theirs of incoming[kind]) {
      const own = mine.get(theirs.id)
      mine.delete(theirs.id)
      if (!own) out.added.push(theirs.name)
      else if (!sameValue(own, theirs)) out.changed.push(theirs.name)
    }
    for (const left of mine.values()) out.removed.push(left.name)
  }
  return out
}

function sameContent(a: Project, b: Project) {
  const c = importChanges(a, b)
  return !(c.changed.length || c.added.length || c.removed.length || c.details)
}

/** Deep equality of model data; a key set to undefined counts as missing. */
function sameValue(a: unknown, b: unknown): boolean {
  if (Object.is(a, b)) return true
  if (typeof a !== 'object' || typeof b !== 'object' || !a || !b) return false
  if (Object.getPrototypeOf(a) !== Object.getPrototypeOf(b)) return false
  const x = a as Record<string, unknown>
  const y = b as Record<string, unknown>
  if (ArrayBuffer.isView(a) || Array.isArray(a)) {
    if (x.length !== y.length) return false
    for (let i = 0; i < (x.length as number); i++)
      if (!sameValue(x[i], y[i])) return false
    return true
  }
  return [...new Set([...Object.keys(x), ...Object.keys(y)])].every((k) =>
    sameValue(x[k], y[k]),
  )
}

const COPY_SUFFIX = / \((?:imported|cloud)\)$/

/** A separate project from an incoming one whose id is taken. */
export function importedCopy(incoming: Project): Project {
  return {
    ...withCheckpoint(incoming),
    id: newId(),
    name: `${incoming.name} (imported)`,
  }
}

/** A copy made by Keep both, as a version of the project it came from. */
export function asVersionOf(copy: Project, id: string): Project {
  return { ...copy, id, name: copy.name.replace(COPY_SUFFIX, '') }
}

/**
 * The projects an "(imported)" or "(cloud)" copy could go back into: such
 * copies keep the date their original was created, to the millisecond.
 */
export function originalsOf(
  copy: ProjectSummary,
  all: ReadonlyArray<ProjectSummary>,
): Array<ProjectSummary> {
  if (!COPY_SUFFIX.test(copy.name) || !copy.createdAt) return []
  return all.filter(
    (p) =>
      p.id !== copy.id &&
      p.createdAt === copy.createdAt &&
      !COPY_SUFFIX.test(p.name),
  )
}
