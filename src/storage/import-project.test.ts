import { describe, expect, it } from 'vitest'
import {
  asVersionOf,
  importChanges,
  importStatus,
  importedCopy,
  originalsOf,
} from './import-project'
import { exportProjectFile, importProjectFile } from './project-file'
import { summarize } from './repository'
import {
  MAX_HISTORY,
  createProject,
  renameProject,
  touchProject,
  withCheckpoint,
} from '@/c64/project'
import type { Project } from '@/c64/project'

const at = (minute: number) => new Date(Date.UTC(2026, 11, 27, 10, minute))
const start = createProject({ name: 'Rainbow' }, at(0))
/** Through a file, as another device gets it. */
const send = (p: Project) =>
  importProjectFile(exportProjectFile(withCheckpoint(p)))
/** Edited and saved by the 3DS, which leaves the history alone. */
const edit = (p: Project, minute: number) =>
  touchProject({ ...p, notes: `edit ${minute}` }, at(minute))

describe('importStatus', () => {
  it('knows the same version', () => {
    expect(importStatus(start, send(start))).toBe('same')
  })

  it("knows a file that carries on from this device's version", () => {
    expect(importStatus(start, edit(send(start), 5))).toBe('continues')
  })

  it('goes by the history, not a clock that is behind', () => {
    const local = edit(start, 10)
    expect(importStatus(local, edit(send(local), 3))).toBe('continues')
  })

  it('is unsure when this device has changed since the export', () => {
    const back = edit(send(start), 5)
    expect(importStatus(edit(start, 3), back)).toBe('unsure')
    expect(importStatus(edit(start, 9), back)).toBe('unsure')
  })

  it('is not fooled by a later export of the changed version', () => {
    const back = edit(send(start), 9)
    const local = edit(start, 5)
    send(local)
    expect(importStatus(local, back)).toBe('unsure')
  })

  it('is unsure of a file without a history (from an older 3DS version)', () => {
    const { history: _, ...back } = edit(send(start), 5)
    expect(importStatus(start, back)).toBe('unsure')
  })

  it('knows an older version of one that was imported', () => {
    const file = send(start)
    expect(importStatus(edit(withCheckpoint(file), 8), file)).toBe('older')
  })

  it("doesn't take a renamed copy for the project", () => {
    const copy = renameProject(edit(send(start), 5), 'Rainbow copy')
    expect(importStatus(start, copy)).toBe('renamed')
  })

  it('is unsure of equal dates with different contents', () => {
    expect(importStatus(start, { ...start, notes: 'other' })).toBe('unsure')
  })
})

describe('importChanges', () => {
  it('names what is changed, added and removed', () => {
    const other = createProject({}, at(0))
    const incoming: Project = {
      ...send(start),
      spriteSets: [{ ...start.spriteSets[0], name: 'Heroes' }],
      charsets: [...start.charsets, { ...other.charsets[0], name: 'Font' }],
      maps: [],
    }
    expect(importChanges(start, incoming)).toEqual({
      changed: ['Heroes'],
      added: ['Font'],
      removed: ['Map 1'],
      details: false,
    })
  })

  it('sees a single changed byte', () => {
    const file = send(start)
    expect(importChanges(start, file).changed).toEqual([])
    file.charsets[0].data[9] ^= 1
    expect(importChanges(start, file).changed).toEqual(['Charset 1'])
  })
})

describe('copies', () => {
  it('finds the original of a copy and goes back into it', () => {
    const copy = importedCopy(edit(send(start), 5))
    expect(copy.id).not.toBe(start.id)
    expect(copy.name).toBe('Rainbow (imported)')
    const stranger = createProject({ name: 'Rainbow' }, at(1))
    const all = [start, copy, stranger].map(summarize)
    expect(originalsOf(all[1], all).map((p) => p.id)).toEqual([start.id])
    expect(originalsOf(all[0], all)).toEqual([])
    const version = asVersionOf(copy, start.id)
    expect(version).toMatchObject({ id: start.id, name: 'Rainbow' })
    expect(importStatus(start, version)).toBe('continues')
  })
})

it('a checkpoint is added once, and the history has a limit', () => {
  const once = withCheckpoint(start)
  expect(once.history).toEqual([start.updatedAt])
  expect(withCheckpoint(once)).toBe(once)
  let p = start
  for (let i = 1; i <= MAX_HISTORY + 5; i++) p = withCheckpoint(edit(p, i))
  expect(p.history).toHaveLength(MAX_HISTORY)
  expect(p.history?.at(-1)).toBe(p.updatedAt)
})
