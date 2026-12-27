// Writes native/tests/fixtures from the app's own project code, so the shared
// C core (Amiga and 3DS) is tested against exactly what the TypeScript app reads and writes.
// Run with `make fixtures` (needs the repo's node_modules for jiti).
//
// For each case NAME:
//   NAME.in.c64pad   a project file as some app (or person) might write it
//   NAME.out.c64pad  exportProjectFile(importProjectFile(in)): the Amiga must
//                    load NAME.in and save exactly this
//   NAME.err         the app refuses the file with this message
// index.txt lists "NAME ok", "NAME err", or "NAME old" (v1-4: the app
// migrates these; the Amiga refuses them by design).
import { mkdirSync, readdirSync, rmSync, writeFileSync } from 'node:fs'
import { dirname, join } from 'node:path'
import { fileURLToPath } from 'node:url'
import type { PetsciiSet } from '@/c64/charset'

let idCounter = 0
const nextId = () =>
  `00000000-0000-4000-8000-${String(++idCounter).padStart(12, '0')}`
Object.defineProperty(globalThis.crypto, 'randomUUID', { value: nextId })

const { createProject } = await import('@/c64/project')
const { createSpriteSet } = await import('@/c64/sprite-set')
const { createSprite } = await import('@/c64/sprite')
const { createCharset } = await import('@/c64/charset')
const { createCharmap } = await import('@/c64/charmap')
const { ModelError } = await import('@/c64/errors')
const { exportProjectFile, importProjectFile } =
  await import('@/storage/project-file')

const here = dirname(fileURLToPath(import.meta.url))
const outDir = join(here, '../tests/fixtures')
rmSync(outDir, { recursive: true, force: true })
mkdirSync(outDir, { recursive: true })
const index: Array<string> = []

/** Deterministic bytes (an LCG) so base64 sees every value. */
function noise(n: number, seed: number, max = 256): Uint8Array {
  const out = new Uint8Array(n)
  let s = seed >>> 0
  for (let i = 0; i < n; i++) {
    s = (Math.imul(s, 1664525) + 1013904223) >>> 0
    out[i] = (s >>> 24) % max
  }
  return out
}

const NOW = new Date('2026-12-12T03:04:05.678Z')

// ---- base projects, built through the app's constructors

const fresh = createProject({ name: 'Fresh' }, NOW)

function fullProject() {
  const hires = createSprite({
    name: 'Ship detail',
    mode: 'hires',
    color: 1,
    data: noise(63, 1),
    expandX: true,
  })
  const base = createSprite({
    name: 'Ship',
    color: 2,
    data: noise(63, 2),
    expandY: true,
    overlayId: hires.id,
  })
  const walk = [0, 1, 2].map((i) =>
    createSprite({ name: `Walk ${i}`, data: noise(63, 10 + i), color: 5 + i }),
  )
  const set = createSpriteSet({
    name: 'Hero',
    notes: 'Shared MCs\nline two',
    multicolor1: 9,
    multicolor2: 15,
    sprites: [base, hires, ...walk],
    animations: [
      {
        id: 'anim-1',
        name: 'Walk',
        frames: walk.map((s) => s.id).concat(walk[1].id),
        speed: 6,
        mode: 'pingpong',
      },
    ],
  })
  const empty = createSpriteSet({ name: 'Empty', sprites: [] })

  const text = createCharset({
    name: 'Font',
    data: noise(2048, 3),
    colors: noise(256, 4, 16),
    attributes: noise(256, 5, 16),
    attributeNames: ['', 'Solid', 'Ladder', 'Hazard ☠', 'Emoji 😀'],
  })
  const mc = createCharset({
    name: 'Multi',
    mode: 'multicolor',
    data: noise(2048, 6),
    colors: noise(256, 7, 16),
    background: 0,
    multicolor1: 2,
    multicolor2: 8,
  })
  const ecm = createCharset({
    name: 'ECM',
    mode: 'ecm',
    ecmBackgrounds: [1, 3, 4],
  })
  const bitmap = createCharset({
    name: 'Bitmap tiles',
    mode: 'bitmap',
    data: noise(1024 * 8, 8),
    colors: noise(1024, 9, 16),
    screenColors: noise(1024, 10),
    attributes: noise(1024, 11, 16),
  })
  // Sprites placed on two maps, one of them of a deleted sprite.
  const placed = (id: string, spriteId: string, x: number, y: number) => ({
    id,
    setId: set.id,
    spriteId,
    x,
    y,
  })
  const textMap = createCharmap({
    name: 'Level 1',
    charsetId: text.id,
    width: 48,
    height: 30,
    blank: 32,
    cells: Uint16Array.from(noise(48 * 30, 12)),
    sprites: [
      placed('place-1', base.id, 5, 9),
      placed('place-2', walk[0].id, 6, 11),
      placed('place-3', walk[1].id, 47, 27),
      placed('place-4', 'deleted', 0, 29),
      placed('place-5', walk[2].id, 20, 15),
    ],
  })
  const ecmMap = createCharmap({
    name: 'ECM map',
    charsetId: ecm.id,
    cells: Uint16Array.from(noise(40 * 25, 13)),
  })
  const cellColors = noise(64 * 20 * 3, 14, 16)
  for (let i = 0; i < cellColors.length; i += 7) cellColors[i] = 0xff
  const bitmapMap = createCharmap({
    name: 'Title',
    charsetId: bitmap.id,
    width: 64,
    height: 20,
    cells: Uint16Array.from({ length: 64 * 20 }, (_, i) => (i * 7) % 1024),
    cellColors,
    sprites: [
      placed('place-6', walk[0].id, 63, 19),
      placed('place-7', walk[0].id, 1, 3),
    ],
  })
  const wide = createCharmap({
    name: 'Widest',
    charsetId: mc.id,
    width: 1024,
    height: 2,
  })
  return createProject(
    {
      name: 'Full "quoted" \\ project',
      program: 'Legend of\tWilf',
      notes: 'Ünïcödé, emoji 😀, control \u0001\u001f, line\r\nbreak',
      palette: 'pepto',
      dateDesigned: '2026-11-06',
      spriteSets: [set, empty],
      charsets: [text, mc, ecm, bitmap],
      maps: [textMap, ecmMap, bitmapMap, wide],
      spriteOffset: { x: 3, y: -8 },
      history: ['2026-12-19T10:00:00.000Z', '2026-12-20T11:30:00.250Z'],
    },
    NOW,
  )
}

const full = fullProject()

// ---- writing cases

/** What the app's importProjectFile gets: file.text() decodes UTF-8,
 *  dropping a BOM and replacing invalid bytes with U+FFFD. */
const fileText = (input: string | Buffer) =>
  new TextDecoder().decode(
    typeof input === 'string' ? Buffer.from(input) : input,
  )

function ok(name: string, input: string | Buffer) {
  const output = exportProjectFile(importProjectFile(fileText(input)))
  writeFileSync(join(outDir, `${name}.in.c64pad`), input)
  writeFileSync(join(outDir, `${name}.out.c64pad`), output)
  index.push(`${name} ok`)
}

function err(name: string, input: string, kind: 'err' | 'old' = 'err') {
  writeFileSync(join(outDir, `${name}.in.c64pad`), input)
  if (kind === 'old') {
    importProjectFile(fileText(input)) // the app opens it; the Amiga must not
    index.push(`${name} old`)
    return
  }
  try {
    importProjectFile(fileText(input))
  } catch (e) {
    writeFileSync(join(outDir, `${name}.err`), (e as Error).message + '\n')
    index.push(`${name} err`)
    return
  }
  throw new Error(`${name}: expected the app to refuse this file`)
}

type Raw = Record<string, any>
const raw = (text: string): Raw => JSON.parse(text)
/** list[i], or a RangeError naming what is missing (as a script error). */
function pick<T>(list: ReadonlyArray<T>, i: number, what: string): T {
  if (!(i in list)) throw new RangeError(`no ${what}`)
  return list[i]
}
const pretty = (v: unknown) => JSON.stringify(v, null, 2)
const fullText = exportProjectFile(full)

/** Every object's keys reversed ($bytes/$words wrappers stay as they are). */
function reverseKeys(v: unknown): unknown {
  if (Array.isArray(v)) return v.map(reverseKeys)
  if (v && typeof v === 'object') {
    const keys = Object.keys(v)
    if (keys.length === 1 && keys[0].startsWith('$')) return v
    return Object.fromEntries(
      keys.reverse().map((k) => [k, reverseKeys((v as Raw)[k])]),
    )
  }
  return v
}

ok('fresh', exportProjectFile(fresh))
ok('full', fullText)
ok('compact', JSON.stringify(raw(fullText)))
ok('reordered', pretty(reverseKeys(raw(fullText))))
ok('bom-crlf', '﻿' + fullText.replace(/\n/g, '\r\n'))

{
  // Invalid UTF-8 inside strings: overlong, surrogate, truncated sequences.
  const t = fullText.replace('"Hero"', '"H@1@2@3@4@5"')
  const parts = t.split(/@[1-5]/)
  const bad = [
    Buffer.from([0xc0, 0xaf]),
    Buffer.from([0xed, 0xa0, 0x80]),
    Buffer.from([0xe2, 0x82]),
    Buffer.from([0xf4, 0x90, 0x80, 0x80]),
    Buffer.from([0xff, 0xf0, 0x9f, 0x98]),
  ]
  ok(
    'bad-utf8',
    Buffer.concat(
      parts.flatMap((p, i) =>
        i < bad.length ? [Buffer.from(p), bad[i]] : [Buffer.from(p)],
      ),
    ),
  )
}

{
  const r = raw(fullText)
  r.extraTop = 1
  r.project.extraProject = { dropped: true }
  r.project.spriteSets[0].extraSet = [1, 'two', null]
  r.project.spriteSets[0].sprites[0].extraSprite = { $bytes: 'AQID' }
  r.project.spriteSets[0].animations[0].extraAnim = { nested: { a: 1 } }
  r.project.charsets[0].extraCharset = 'kept'
  r.project.maps[0].extraMap = { $words: 'AQACAA==' }
  r.project.spriteOffset = { x: 33, y: 0 } // too far: dropped
  // only the last 50 strings are kept
  r.project.history = [
    1,
    ...Array.from({ length: 60 }, (_, i) => `version ${i}`),
    null,
    { a: 1 },
  ]
  ok('extras', pretty(r))
}

{
  const r = raw(fullText)
  const p = r.project
  p.program = null
  delete p.notes
  delete p.dateDesigned
  p.history = [null, 7] // no strings: no key
  p.palette = 'bogus'
  p.charsets[0].attributes = null
  delete p.charsets[1].screenColors
  delete p.charsets[1].attributes
  p.charsets[0].attributeNames = [
    'zero is always blank',
    '  Solid  ',
    'a very long attribute name that goes over',
    5,
    true,
    null,
    { a: 1 },
    [1, 2],
    '　wide spaces﻿',
    'x'.repeat(23) + '😀 cut in half',
  ]
  delete p.charsets[2].attributeNames
  delete p.maps[1].cellColors
  delete p.maps[1].blank
  delete p.maps[1].width
  delete p.maps[1].height
  delete p.spriteSets[1].animations
  delete p.spriteSets[0].sprites[2].expandX
  ok('nulls', pretty(r))
}

{
  // Numbers as JSON allows but JS reprints: 1.0, 10e-1, 2.50, -0, 1e21.
  let t = pretty(raw(fullText))
  t = t.replace('"multicolor1": 9', '"multicolor1": 9.0')
  t = t.replace('"multicolor2": 15', '"multicolor2": 150e-1')
  t = t.replace(
    '"speed": 6',
    '"speed": 2.50, "big": 1e21, "small": 1E-7, "neg": -0, "frac": 0.000001, "mid": 123456.789',
  )
  ok('numbers', t)
}

{
  let t = pretty(raw(fullText))
  t = t.replace(
    '"name": "Hero"',
    '"name": "H\\u0065r\\u00f6 \\/ \\ud83d\\ude00 lone \\ud800 end \\udc00\\ud800 \\b\\f\\u007f\\u2028"',
  )
  ok('escapes', t)
}

{
  // Duplicate keys: JSON.parse keeps the first position, the last value.
  let t = pretty(raw(fullText))
  t = t.replace(
    '"name": "Ship",',
    '"name": "First", "color": 3, "name": "Ship",',
  )
  ok('dupkeys', t)
}

{
  const r = raw(fullText)
  const m = r.project.maps[1]
  const words = Buffer.from(m.cells.$words, 'base64')
  m.cells = {
    $bytes: Buffer.from(words.filter((_, i) => i % 2 === 0)).toString('base64'),
  }
  r.project.charsets[0].data.$bytes = r.project.charsets[0].data.$bytes.replace(
    /=+$/,
    '',
  )
  ok('bytes-cells', pretty(r))
}

{
  const r = raw(fullText)
  r.project.maps.splice(0, 4)
  r.project.charsets[0].mode = 'unknown-mode'
  r.project.spriteSets[0].sprites[0].mode = 7
  r.project.id = 42
  r.project.name = ['a', null, ['b']]
  ok('odd-values', pretty(r))
}

// ---- files the app refuses

const mut = (f: (p: Raw) => void) => {
  const r = raw(fullText)
  f(r.project)
  return pretty(r)
}

err('not-json', '{"format": "c64pad-project", ')
err('not-project', '{"format": "something-else", "project": {}}')
err('no-project', '{"format": "c64pad-project"}')
err(
  'no-version',
  mut((p) => delete p.version),
)
err(
  'newer',
  mut((p) => (p.version = 6)),
)
err(
  'newer-frac',
  mut((p) => (p.version = 5.5)),
)
err(
  'sprite-colour',
  mut((p) => (p.spriteSets[0].sprites[0].color = 16)),
)
err(
  'sprite-data',
  mut((p) => (p.spriteSets[0].sprites[0].data = { $bytes: 'AAAA' })),
)
err(
  'set-mc',
  mut((p) => (p.spriteSets[0].multicolor1 = '3')),
)
err(
  'charset-size',
  mut(
    (p) =>
      (p.charsets[0].data = { $bytes: Buffer.alloc(2056).toString('base64') }),
  ),
)
err(
  'bitmap-size',
  mut(
    (p) =>
      (p.charsets[3].data = {
        $bytes: Buffer.alloc(1025 * 8).toString('base64'),
      }),
  ),
)
err(
  'char-colour',
  mut(
    (p) =>
      (p.charsets[0].colors = {
        $bytes: Buffer.alloc(256, 16).toString('base64'),
      }),
  ),
)
err(
  'attribute',
  mut(
    (p) =>
      (p.charsets[0].attributes = {
        $bytes: Buffer.alloc(256, 16).toString('base64'),
      }),
  ),
)
err(
  'ecm-background',
  mut((p) => (p.charsets[2].ecmBackgrounds = [1, 2, 99])),
)
err(
  'map-size',
  mut((p) => (p.maps[0].width = 1025)),
)
err(
  'map-cells',
  mut((p) => (p.maps[0].width = 47)),
)
err(
  'map-code',
  mut((p) => {
    const words = Buffer.from(p.maps[0].cells.$words, 'base64')
    words.writeUInt16LE(300, 0)
    p.maps[0].cells.$words = words.toString('base64')
  }),
)
err(
  'cell-colour',
  mut((p) => {
    const b = Buffer.from(p.maps[2].cellColors.$bytes, 'base64')
    b[5] = 20
    p.maps[2].cellColors.$bytes = b.toString('base64')
  }),
)
err(
  'blank',
  mut((p) => (p.maps[0].blank = 1024)),
)
err(
  'duplicate-id',
  mut((p) => (p.maps[0].id = p.charsets[0].id)),
)
err(
  'missing-charset',
  mut((p) => (p.maps[0].charsetId = 'nope')),
)
err(
  'bad-base64',
  mut((p) => (p.charsets[0].data.$bytes = 'A*AA')),
)
err(
  'odd-words',
  mut((p) => (p.maps[0].cells = { $words: 'AQI=' })),
)
err(
  'no-lists',
  mut((p) => delete p.maps),
)
err(
  'old-v4',
  mut((p) => (p.version = 4)),
  'old',
)
err(
  'old-v1',
  mut((p) => (p.version = 1)),
  'old',
)

writeFileSync(join(outDir, 'index.txt'), index.join('\n') + '\n')

// The Amiga's createProject must match the app's (ids aside).
idCounter = 0
writeFileSync(
  join(outDir, 'new-project.c64pad'),
  exportProjectFile(createProject({ name: 'New project' }, NOW)),
)

console.log(`${readdirSync(outDir).length} fixture files in ${outDir}`)

// ---- pixel operations (src/c64/bitmap.ts)
// bitmap-ops.txt: "op shape mode args in-hex out-hex", one per line.
{
  const bm = await import('@/c64/bitmap')
  const hex = (b: Uint8Array) => Buffer.from(b).toString('hex')
  const lines: Array<string> = []
  const shapes = [
    ['sprite', bm.SPRITE_SHAPE],
    ['char', bm.CHAR_SHAPE],
  ] as const
  const shifts = [
    [1, 0],
    [-1, 0],
    [0, 1],
    [0, -1],
    [3, -2],
    [-13, 25],
  ]
  for (const [shapeName, shape] of shapes) {
    const n = bm.byteLength(shape)
    for (const mode of ['hires', 'multicolor'] as const) {
      const w = bm.pixelWidth(shape, mode)
      const max = bm.maxPixelValue(mode)
      for (let seed = 1; seed <= 6; seed++) {
        // dense noise, and sparse noise with big areas for fills
        const bytes =
          seed % 2 ? noise(n, seed * 31) : noise(n, seed * 17, seed * 2)
        const add = (op: string, args: string, out: Uint8Array) =>
          lines.push(
            `${op} ${shapeName} ${mode} ${args} ${hex(bytes)} ${hex(out)}`,
          )
        add('fliph', '-', bm.flipHorizontal(bytes, shape, mode))
        add('flipv', '-', bm.flipVertical(bytes, shape, mode))
        add('invert', '-', bm.invert(bytes))
        for (const [dx, dy] of shifts) {
          add('shift', `${dx},${dy}`, bm.shift(bytes, shape, mode, dx, dy))
        }
        for (let k = 0; k < 5; k++) {
          const x = (seed * 5 + k * 7) % w
          const y = (seed * 3 + k * 11) % shape.rows
          const v = (seed + k) % (max + 1)
          add(
            'fill',
            `${x},${y},${v}`,
            bm.floodFill(bytes, shape, mode, x, y, v),
          )
          add('set', `${x},${y},${v}`, bm.setPixel(bytes, shape, mode, x, y, v))
        }
      }
    }
  }
  writeFileSync(join(outDir, 'bitmap-ops.txt'), lines.join('\n') + '\n')
}

// ---- sprite set editing (src/c64/sprite-set.ts, sprite.ts, project.ts)
// sprite-script.txt: one command per line, run on the full project.
// sprite-script.out: "=== <command>" then the result: the project's
// spriteSets as the file writes them, "error" when the app refuses, or the
// output of seq / render.
{
  const sp = await import('@/c64/sprite')
  const ss = await import('@/c64/sprite-set')
  const pr = await import('@/c64/project')
  const replacer = (_key: string, value: unknown) =>
    value instanceof Uint8Array
      ? { $bytes: Buffer.from(value).toString('base64') }
      : value
  const script = `
pixel 0 2 3 4 1
pixel 0 2 3 4 1
pixel 0 0 11 20 3
fill 0 0 5 5 2
fill 0 1 0 0 1
fliph 0 2
flipv 0 1
shift 0 3 -1 0
shift 0 3 2 -5
invert 0 4
clear 0 4
mode 0 2 hires
mode 0 2 hires
mode 0 1 multicolor
color 0 3 7
mc 0 1 4
mc 0 2 0
expand 0 0 expandX
expand 0 0 expandY
expand 0 2 expandX
name 0 2 Walk ✓ renamed
paste 0 4 1
add 0 2
add 0 1
dup 0 3
dup 0 0
dup 0 1
render 0 0 1
render 0 0 0
render 0 2 1
render 0 1 1
remove 0 3
remove 0 0
move 0 0 4
move 0 5 1
overlay 0 1 1
overlay 0 0 1
overlay 0 2 0
overlay 0 3 4
overlay 0 3 -1
addoverlay 0 3
addoverlay 0 3
addoverlay 0 4
seq 0 0
anim-add 0
anim-speed 0 1 25
anim-speed 0 1 0
anim-mode 0 1 pingpong
anim-frames 0 1 2,3,4,2
seq 0 1
anim-mode 0 1 loop
seq 0 1
remove 0 2
seq 0 1
seq 0 0
anim-remove 0 0
set-add
set-add
set-name 2 Sprites 5
set-add
set-dup 0
set-dup 1
add 1 0
dup 1 0
set-remove 2
anim-add 1
`
    .trim()
    .split('\n')
  writeFileSync(join(outDir, 'sprite-script.txt'), script.join('\n') + '\n')

  idCounter = 1000
  let p = importProjectFile(fileText(fullText))
  const out: Array<string> = []
  for (const line of script) {
    const [cmd, ...a] = line.split(' ')
    const s = Number(a[0])
    const n = a.map(Number)
    const set = () => p.spriteSets[s]
    const sprite = (i: number) => set().sprites[i]
    const onSet = (
      f: (x: (typeof p.spriteSets)[number]) => (typeof p.spriteSets)[number],
    ) => (p = pr.updateAsset(p, 'spriteSets', set().id, f))
    const onSprite = (
      i: number,
      f: (x: ReturnType<typeof sprite>) => ReturnType<typeof sprite>,
    ) => onSet((x) => ss.updateSprite(x, sprite(i).id, f))
    let result: string | null = null
    try {
      switch (cmd) {
        case 'pixel':
          onSprite(n[1], (x) => sp.setSpritePixel(x, n[2], n[3], n[4]))
          break
        case 'fill':
          onSprite(n[1], (x) => sp.fillSprite(x, n[2], n[3], n[4]))
          break
        case 'fliph':
          onSprite(n[1], sp.flipSpriteHorizontal)
          break
        case 'flipv':
          onSprite(n[1], sp.flipSpriteVertical)
          break
        case 'shift':
          onSprite(n[1], (x) => sp.shiftSprite(x, n[2], n[3]))
          break
        case 'invert':
          onSprite(n[1], sp.invertSprite)
          break
        case 'clear':
          onSprite(n[1], sp.clearSprite)
          break
        case 'mode':
          onSprite(n[1], (x) => sp.setSpriteMode(x, a[2] as 'hires'))
          break
        case 'color':
          onSprite(n[1], (x) => sp.setSpriteColor(x, n[2]))
          break
        case 'mc':
          onSet((x) =>
            ss.setMulticolors(x, {
              [n[1] === 1 ? 'multicolor1' : 'multicolor2']: n[2],
            }),
          )
          break
        case 'expand':
          onSprite(n[1], (x) => ({ ...x, [a[2]]: !x[a[2] as 'expandX'] }))
          break
        case 'name':
          onSprite(n[1], (x) => ({ ...x, name: a.slice(2).join(' ') }))
          break
        case 'paste': {
          const from = sprite(n[2])
          onSprite(n[1], (x) => ({
            ...x,
            data: from.data.slice(),
            mode: from.mode,
          }))
          break
        }
        case 'add':
          onSet((x) =>
            ss.addSprite(
              x,
              sp.createSprite({
                name: `Sprite ${x.sprites.length}`,
                mode: sprite(n[1]).mode,
              }),
            ),
          )
          break
        case 'dup':
          onSet((x) => ss.duplicateSprite(x, sprite(n[1]).id))
          break
        case 'remove':
          onSet((x) => ss.removeSprite(x, sprite(n[1]).id))
          break
        case 'move':
          onSet((x) => ss.moveSprite(x, n[1], n[2]))
          break
        case 'overlay':
          onSet((x) =>
            ss.setOverlay(
              x,
              sprite(n[1]).id,
              n[2] < 0 ? null : sprite(n[2]).id,
            ),
          )
          break
        case 'addoverlay':
          onSet((x) => ss.addOverlaySprite(x, sprite(n[1]).id).set)
          break
        case 'anim-add': {
          const id = crypto.randomUUID()
          onSet((x) =>
            ss.addAnimation(x, {
              id,
              name: `Animation ${x.animations.length + 1}`,
              frames: ss
                .frameSprites(x)
                .slice(0, 2)
                .map((f) => f.id),
            }),
          )
          break
        }
        case 'anim-speed':
          onSet((x) =>
            ss.updateAnimation(x, x.animations[n[1]].id, (an) => ({
              ...an,
              speed: n[2],
            })),
          )
          break
        case 'anim-mode':
          onSet((x) =>
            ss.updateAnimation(x, x.animations[n[1]].id, (an) => ({
              ...an,
              mode: a[2] as 'loop',
            })),
          )
          break
        case 'anim-frames':
          onSet((x) =>
            ss.updateAnimation(x, x.animations[n[1]].id, (an) => ({
              ...an,
              frames: a[2].split(',').map((i) => x.sprites[Number(i)].id),
            })),
          )
          break
        case 'anim-remove':
          onSet((x) => ss.removeAnimation(x, x.animations[n[1]].id))
          break
        case 'seq': {
          const anim = set().animations[n[1]]
          result = ss
            .animationSequence(anim)
            .map((id) => set().sprites.findIndex((x) => x.id === id))
            .join(',')
          break
        }
        case 'render':
          result = Array.from(
            ss.renderSprite(set(), sprite(n[1]), { withOverlay: n[2] === 1 }),
          ).join(',')
          break
        case 'set-add':
          p = pr.addAsset(
            p,
            'spriteSets',
            ss.createSpriteSet({
              name: (() => {
                let k = p.spriteSets.length + 1
                while (p.spriteSets.some((x) => x.name === `Sprites ${k}`)) k++
                return `Sprites ${k}`
              })(),
            }),
          )
          break
        case 'set-name':
          p = pr.renameAsset(p, 'spriteSets', set().id, a.slice(1).join(' '))
          break
        case 'set-dup':
          p = pr.duplicateAsset(p, 'spriteSets', set().id)
          break
        case 'set-remove':
          p = pr.removeSpriteSet(p, set().id)
          break
        default:
          throw new Error(`unknown command ${cmd}`)
      }
    } catch (e) {
      if (!(e instanceof ModelError || e instanceof RangeError)) throw e
      result = 'error'
    }
    out.push(`=== ${line}`)
    out.push(result ?? JSON.stringify(p.spriteSets, replacer, 2))
  }
  writeFileSync(join(outDir, 'sprite-script.out'), out.join('\n') + '\n')
}

// ---- charset editing (src/c64/charset.ts, charset-match.ts, project.ts)
// charset-script.txt: one command per line, run on the full project.
// charset-script.out: "=== <command>" then the result: "file <hash>", the
// FNV-1a hash of the whole project file (ids numbered #1, #2, ... in order
// of appearance, as the C test does), "error" when the app refuses, or the
// value a query command returns. "=== final" ends it with the whole file.
{
  const cs = await import('@/c64/charset')
  const cm = await import('@/c64/charset-match')
  const pr = await import('@/c64/project')
  const bm = await import('@/c64/bitmap')
  const { trimmedSize } = await import('@/editor/charset/bitmap-tiles')
  const { nextName } = await import('@/editor/project/asset-dialogs')
  const { setSlotColor } = await import('@/editor/charset/char-pens')
  type Charset = ReturnType<typeof cs.createCharset>

  const numberIds = (text: string) => {
    const seen = new Map<string, number>()
    return text.replace(
      /"([0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12})"/g,
      (_m, id: string) => {
        if (!seen.has(id)) seen.set(id, seen.size + 1)
        return `"${('#' + seen.get(id)).padEnd(36)}"`
      },
    )
  }
  const fnv = (text: string) => {
    let h = 0x811c9dc5
    for (const b of Buffer.from(text, 'utf8')) {
      h = Math.imul(h ^ b, 0x01000193) >>> 0
    }
    return h.toString(16).padStart(8, '0')
  }

  const script = `
count 0
count 1
count 2
count 3
pixel 0 5 3 4 1
pixel 0 5 3 4 0
pixel 0 5 7 7 1
pixel 3 900 1 2 2
fill 0 7 0 0 1
fill 3 5 1 1 3
fliph 1 9
flipv 0 3
shift 0 3 1 -2
shift 3 1000 -1 1
invert 2 10
invert 2 70
clear 0 1
rotate 0 2
rotate 3 2
rotate 1 0
rotate 1 1
rotate 1 2
rotate 1 3
mcflag 1 3 1
render 1 3 0
mcflag 1 3 0
render 1 3 0
rotate 1 3
mcflag 0 3 1
slot 0 4 char 9
slot 1 4 char 9
slot 1 4 char 5
slot 1 12 char 2
slot 3 7 screen1 2
slot 3 7 screen2 13
slot 2 0 ecm2 9
slot 2 0 ecm3 0
slot 0 0 background 1
slot 1 0 multicolor1 3
slot 1 0 multicolor2 14
slot 0 0 char 16
attr 0 1 15
attr 0 1 16
attr 2 63 4
attr 2 64 1
attrname 0 5 Spikes
attrname 0 0 x
attrname 0 6   padded name  
attrname 0 7 A very long attribute name over twenty-four
attrname 0 8 emoji 😀😀😀😀😀😀😀😀😀😀😀
attrname 0 3
label 0 0
label 0 3
label 0 9
label 0 5
label 0 8
copy 0 1 2
copy 3 1000 5
copy 2 0 64
swap 1 0 255
swap 2 0 70
paste 0 10 4
paste 1 11 200
render 0 4 0
render 1 3 0
render 1 6 0
render 2 5 2
render 2 5 0
render 3 7 0
look 1 3
look 1 6
look 3 900
mode 0 multicolor
mode 0 multicolor
render 0 4 0
mode 0 bitmap
mode 0 ecm
mode 0 hires
mode 1 bitmap
mode 3 hires
mode 2 multicolor
trimmed 3
trim 3
count 3
resize 3 512
resize 3 1024
resize 3 2000
resize 3 300
resize 3 1024
resize 0 512
fillall 0 upper
render 0 1 0
fillall 3 lower
fillall 2 none
cs-add blank -
cs-add upper -
cs-add lower My chars ✓
cs-add blank
cs-name 4 Renamed
cs-add blank -
cs-dup 0
names
count 7
cs-remove 1
cs-remove 5
cs-remove 2
cs-remove 2 2
cs-remove 2 0
names
switchmap 0 3
switchmap 0 0
switchmap 1 0
switchmap 3 1
names
cs-remove 2 0
cs-remove 0 0
cs-remove 1 0
cs-remove 3 1
names
`
    .trim()
    .split('\n')
  writeFileSync(join(outDir, 'charset-script.txt'), script.join('\n') + '\n')

  idCounter = 2000
  let p = importProjectFile(fileText(fullText))
  const out: Array<string> = []
  const slots: Record<string, string> = {
    background: 'background',
    multicolor1: 'multicolor1',
    multicolor2: 'multicolor2',
    char: 'char',
    screen1: 'screen1',
    screen2: 'screen2',
    ecm1: 'ecm1',
    ecm2: 'ecm2',
    ecm3: 'ecm3',
  }
  for (const line of script) {
    const [cmd, ...a] = line.split(' ')
    const n = a.map(Number)
    const c = () => p.charsets[n[0]]
    const on = (f: (x: Charset) => Charset) =>
      (p = pr.updateAsset(p, 'charsets', c().id, f))
    const bytesOp = (
      i: number,
      f: (b: Uint8Array, m: 'hires' | 'multicolor') => Uint8Array,
    ) =>
      on((x) =>
        cs.setCharBytes(x, i, f(cs.getCharBytes(x, i), cs.charPixelMode(x, i))),
      )
    let result: string | null = null
    try {
      switch (cmd) {
        case 'names':
          result = p.charsets.map((x) => x.name).join('|')
          break
        case 'count':
          result = `${cs.charsetSize(c())} ${cs.charCount(c())} ${cs.codeCount(c())}`
          break
        case 'pixel':
          on((x) => cs.setCharPixel(x, n[1], n[2], n[3], n[4]))
          break
        case 'fill':
          bytesOp(n[1], (b, m) =>
            bm.floodFill(b, bm.CHAR_SHAPE, m, n[2], n[3], n[4]),
          )
          break
        case 'fliph':
          on((x) => cs.flipCharHorizontal(x, n[1]))
          break
        case 'flipv':
          on((x) => cs.flipCharVertical(x, n[1]))
          break
        case 'shift':
          on((x) => cs.shiftChar(x, n[1], n[2], n[3]))
          break
        case 'invert':
          on((x) => cs.invertChar(x, n[1]))
          break
        case 'clear':
          on((x) => cs.clearChar(x, n[1]))
          break
        case 'rotate':
          on((x) => cs.rotateCharClockwise(x, n[1]))
          break
        case 'mcflag':
          on((x) => cs.setCharMulticolor(x, n[1], n[2] === 1))
          break
        case 'slot':
          on((x) => setSlotColor(x, n[1], slots[a[2]] as never, n[3]))
          break
        case 'attr':
          on((x) => cs.setCharAttribute(x, n[1], n[2]))
          break
        case 'attrname':
          on((x) => cs.setAttributeName(x, n[1], a.slice(2).join(' ')))
          break
        case 'label':
          result = cs.attributeLabel(c(), n[1])
          break
        case 'copy':
          on((x) => cs.copyChar(x, n[1], n[2]))
          break
        case 'swap':
          on((x) => cs.swapChars(x, n[1], n[2]))
          break
        case 'paste': {
          // the charset panel's Copy then Paste
          const from = c()
          const clip = {
            bytes: cs.getCharBytes(from, n[2]),
            color: from.colors[n[2]],
            attribute: from.attributes[n[2]],
          }
          on((x) => {
            const next = cs.setCharBytes(x, n[1], clip.bytes)
            const colors = next.colors.slice()
            colors[n[1]] = clip.color
            const attributes = next.attributes.slice()
            attributes[n[1]] = clip.attribute
            return { ...next, colors, attributes }
          })
          break
        }
        case 'render':
          result = Array.from(cs.renderChar(c(), n[1], n[2])).join(',')
          break
        case 'look':
          result = Array.from(cm.charLook(c(), n[1])).join(',')
          break
        case 'mode':
          on((x) => cs.setCharsetMode(x, a[1] as never))
          break
        case 'trimmed':
          result = String(trimmedSize(c(), pr.mapsUsingCharset(p, c().id)))
          break
        case 'trim':
          on((x) =>
            cs.resizeCharset(x, trimmedSize(x, pr.mapsUsingCharset(p, x.id))),
          )
          break
        case 'resize':
          on((x) => cs.resizeCharset(x, n[1]))
          break
        case 'fillall': {
          const set = a[1] === 'none' ? null : (a[1] as 'upper')
          on((x) => {
            const data = new Uint8Array(x.data.length)
            if (set) data.set(cs.petsciiData(set))
            return { ...x, data }
          })
          break
        }
        case 'cs-add': {
          const start = a[0] as 'blank' | PetsciiSet
          const text = a.slice(1).join(' ')
          const name =
            text === '-' ? nextName('Charset', p.charsets) : text.trim()
          if (!name) throw new ModelError('no name')
          p = pr.addAsset(
            p,
            'charsets',
            cs.createCharset({
              name,
              ...(start === 'blank' ? {} : { data: cs.petsciiData(start) }),
            }),
          )
          break
        }
        case 'cs-name':
          p = pr.renameAsset(p, 'charsets', c().id, a.slice(1).join(' '))
          break
        case 'cs-dup':
          p = pr.duplicateAsset(p, 'charsets', c().id)
          break
        case 'cs-remove': {
          const id = c().id
          if (a.length > 1) {
            const to = pick(p.charsets, n[1], 'charset')
            p = pr.removeCharset(cm.switchMapsToCharset(p, id, to.id), id)
          } else {
            p = pr.removeCharset(p, id)
          }
          break
        }
        case 'switchmap': {
          const map = p.maps[n[0]]
          const from = p.charsets.find((x) => x.id === map.charsetId)!
          const next = cm.switchMapCharset(map, from, p.charsets[n[1]]).map
          p = { ...p, maps: p.maps.map((m) => (m === map ? next : m)) }
          break
        }
        default:
          throw new Error(`unknown command ${cmd}`)
      }
    } catch (e) {
      if (!(e instanceof ModelError || e instanceof RangeError)) throw e
      result = 'error'
    }
    out.push(`=== ${line}`)
    out.push(result ?? `file ${fnv(numberIds(exportProjectFile(p)))}`)
  }
  out.push('=== final')
  out.push(numberIds(exportProjectFile(p)))
  writeFileSync(join(outDir, 'charset-script.out'), out.join('\n') + '\n')
}

// ---- map editing (src/c64/charmap.ts, project.ts, editor/map/map-shift.ts)
// map-script.txt / .out: as charset-script, with map commands.
{
  const cm = await import('@/c64/charmap')
  const pr = await import('@/c64/project')
  const { anchorOffset } = await import('@/editor/map/map-shift')
  const { nextName } = await import('@/editor/project/asset-dialogs')
  type Charmap = ReturnType<typeof cm.createCharmap>

  const numberIds = (text: string) => {
    const seen = new Map<string, number>()
    return text.replace(
      /"([0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12})"/g,
      (_m, id: string) => {
        if (!seen.has(id)) seen.set(id, seen.size + 1)
        return `"${('#' + seen.get(id)).padEnd(36)}"`
      },
    )
  }
  const fnv = (text: string) => {
    let h = 0x811c9dc5
    for (const b of Buffer.from(text, 'utf8')) {
      h = Math.imul(h ^ b, 0x01000193) >>> 0
    }
    return h.toString(16).padStart(8, '0')
  }

  const script = `
names
size 0
highest 0
fits 0
cell 0 0 0 5
cell 0 47 29 1023
cell 0 48 0 1
cell 0 0 30 1
cell 0 -1 0 1
cell 0 1 1 1024
get 0 47 29
get 0 48 0
highest 0
fits 0
cell 0 47 29 7
rect 0 2 3 5 4 9
rect 0 40 25 20 20 11
rect 0 -5 -5 7 7 12
rect 0 60 60 2 2 13
rect 0 0 0 2 2 1024
flood 0 3 4 200
flood 0 3 4 200
flood 0 0 0 0
flood 0 100 0 1
flood 3 500 1 77
flood 3 0 0 0
paste 0 0 0 6 6 30 20
paste 0 40 25 20 20 -3 -3
paste 0 50 50 4 4 0 0
paste 1 5 5 3 3 38 23
drop 0 10 3
drop 0 0 1
drop 0 29 1
drop 0 28 3
drop 0 5 0
insert 0 0 1
insert 0 5 0
insert 0 28 3
insert 0 27 3
insert 0 8 2
drop 0 20 4
insert 0 1 3
insert 0 29 1
insert 1 5 1
drop 2 4 2
insert 2 4 2
drop 2 4 2
insert 2 1 1
insert 2 9 30
drop 2 19 1
insert 2 19 1
resize 0 60 40 0
resize 0 60 40 8
resize 0 20 10 4
resize 0 20 10 8
resize 0 1 1 0
resize 0 0 5 0
resize 0 1025 5 0
resize 2 80 30 4
resize 2 50 10 2
resize 2 64 20 6
resize 3 1024 1024 0
resize 3 1024 3 5
blank 0 7
blank 0 1024
blank 0 7
resize 0 5 5 0
ccolor 0 1 1 3 5 2 2
ccolor 0 1 1 1 -1 1 1
get-cc 0 1 1 3
get-cc 0 1 1 1
ccolor 1 0 0 1 -1 40 25
ccolor 2 3 3 1 6 4 4
ccolor 2 3 3 2 -1 1 1
ccolor 2 62 18 3 16 1 1
ccolor 2 70 70 1 1 1 1
get-cc 2 3 3 1
get-cc 2 3 3 2
get-cc 2 0 0 1
get-cc 2 63 19 3
map-add Level 2|40 25 0
map-add -|10 10 3
map-add -|1 1 2
map-add  spaced  |5 5 1
map-add   |5 5 1
map-add -|1025 5 1
map-add -|0 5 1
map-add -|5 5 9
names
map-name 4 Renamed
map-dup 2
map-dup 7
names
map-remove 5
map-remove 0
map-remove 20
names
fits 1
cell 1 0 0 300
fits 1
cell 1 0 0 0
`
    .trim()
    .split('\n')
  writeFileSync(join(outDir, 'map-script.txt'), script.join('\n') + '\n')

  idCounter = 3000
  let p = importProjectFile(fileText(fullText))
  const out: Array<string> = []
  for (const line of script) {
    const [cmd, ...a] = line.split(' ')
    const n = a.map(Number)
    const m = () => {
      return pick(p.maps, n[0], 'map')
    }
    const on = (f: (x: Charmap) => Charmap) =>
      (p = pr.updateAsset(p, 'maps', m().id, f))
    let result: string | null = null
    try {
      switch (cmd) {
        case 'names':
          result = p.maps.map((x) => x.name).join('|')
          break
        case 'size':
          result = `${m().width} ${m().height}`
          break
        case 'highest':
          result = String(pr.highestCode(m()))
          break
        case 'fits': {
          const map = m()
          const cs = p.charsets.find((c) => c.id === map.charsetId)!
          result = pr.mapFitsCharset(map, cs) ? '1' : '0'
          break
        }
        case 'get':
          result = String(cm.getCell(m(), n[1], n[2]))
          break
        case 'cell':
          on((x) => cm.setCell(x, n[1], n[2], n[3]))
          break
        case 'rect':
          on((x) => cm.fillRect(x, n[1], n[2], n[3], n[4], n[5]))
          break
        case 'flood':
          on((x) => cm.floodFillMap(x, n[1], n[2], n[3]))
          break
        case 'paste':
          on((x) =>
            cm.pasteRegion(
              x,
              cm.copyRegion(x, n[1], n[2], n[3], n[4]),
              n[5],
              n[6],
            ),
          )
          break
        case 'drop':
          on((x) => cm.dropRows(x, n[1], n[2]))
          break
        case 'insert':
          on((x) => cm.insertRows(x, n[1], n[2]))
          break
        case 'resize':
          on((x) =>
            cm.resizeCharmap(x, n[1], n[2], {
              at: anchorOffset(n[3], x, { width: n[1], height: n[2] }),
            }),
          )
          break
        case 'blank':
          on((x) => cm.setMapBlank(x, n[1]))
          break
        case 'ccolor':
          on((x) =>
            cm.setCellColor(
              x,
              n[1],
              n[2],
              n[3] as never,
              n[4] < 0 ? null : n[4],
              n[5],
              n[6],
            ),
          )
          break
        case 'get-cc': {
          const c = cm.getCellColor(m(), n[1], n[2], n[3] as never)
          result = c === null ? '-1' : String(c)
          break
        }
        case 'map-add': {
          // map-add <name or ->|<width> <height> <charset index>
          const rest = line.slice('map-add '.length)
          const bar = rest.lastIndexOf('|')
          const text = rest.slice(0, bar)
          const [w, h, c] = rest
            .slice(bar + 1)
            .split(' ')
            .map(Number)
          const name = text === '-' ? nextName('Map', p.maps) : text.trim()
          if (!name) throw new ModelError('no name')
          const cs = pick(p.charsets, c, 'charset')
          p = pr.addAsset(
            p,
            'maps',
            cm.createCharmap({ name, width: w, height: h, charsetId: cs.id }),
          )
          break
        }
        case 'map-name':
          p = pr.renameAsset(p, 'maps', m().id, a.slice(1).join(' '))
          break
        case 'map-dup':
          p = pr.duplicateAsset(p, 'maps', m().id)
          break
        case 'map-remove':
          p = pr.removeMap(p, m().id)
          break
        default:
          throw new Error(`unknown command ${cmd}`)
      }
    } catch (e) {
      if (!(e instanceof ModelError || e instanceof RangeError)) throw e
      result = 'error'
    }
    out.push(`=== ${line}`)
    out.push(result ?? `file ${fnv(numberIds(exportProjectFile(p)))}`)
  }
  out.push('=== final')
  out.push(numberIds(exportProjectFile(p)))
  writeFileSync(join(outDir, 'map-script.out'), out.join('\n') + '\n')
}

// ---- exports: the app's own exporters on two projects, every format.
// export-index.txt has one line per output:
//   <project file>|<command>|<asset index>|<args...>|<output file>
// The Amiga runs the same command and must write exactly those bytes (and
// for .spd / .ctm, the warnings in <output>.warn).
{
  const sp = await import('@/export/sprites')
  const ch = await import('@/export/chars')
  const exportDir = join(outDir, 'export')
  mkdirSync(exportDir, { recursive: true })
  const lines: Array<string> = []
  let k = 0
  const out = (
    project: string,
    cmd: string,
    asset: number,
    args: Array<string | number>,
    data: Uint8Array | string,
    warnings?: Array<string>,
  ) => {
    const file = `${String(++k).padStart(3, '0')}-${cmd}`
    writeFileSync(
      join(exportDir, file),
      typeof data === 'string' ? Buffer.from(data) : data,
    )
    if (warnings)
      writeFileSync(
        join(exportDir, `${file}.warn`),
        warnings.map((w) => w + '\n').join(''),
      )
    lines.push([project, cmd, asset, ...args, file].join('|'))
  }

  const second = (() => {
    const s0 = createSprite({
      name: 'Base',
      mode: 'multicolor',
      data: noise(63, 40),
      color: 3,
    })
    const s1 = createSprite({
      name: 'Wide\nname',
      mode: 'hires',
      data: noise(63, 41),
      color: 12,
      expandX: true,
      expandY: true,
    })
    const s2 = createSprite({
      name: 'Over',
      mode: 'hires',
      data: noise(63, 42),
    })
    const s3 = createSprite({ name: 'Last', data: noise(63, 43), color: 15 })
    const base = { ...s0, overlayId: s2.id } // an overlay, but not on the next sprite
    const set = createSpriteSet({
      name: 'Hëro ☠ 2',
      multicolor1: 0,
      multicolor2: 1,
      sprites: [base, s1, s2, s3],
      animations: [
        {
          id: 'a1',
          name: 'Run',
          frames: [s0.id, s1.id],
          speed: 3,
          mode: 'loop',
        },
        {
          id: 'a2',
          name: 'Gap',
          frames: [s3.id, s1.id],
          speed: 9,
          mode: 'pingpong',
        },
      ],
    })
    const lone = createSpriteSet({
      name: '9 lives__x',
      sprites: [createSprite({ name: 'One', data: noise(63, 44) })],
    })
    // More than 8 hardware sprites: wide ones wrap past x 255 to a new row,
    // and overlays (one expanded on a base that is not) take two slots.
    const manySprites = Array.from({ length: 13 }, (_, n) =>
      createSprite({
        name: `M${n}`,
        mode: n % 2 ? 'multicolor' : 'hires',
        data: noise(63, 60 + n),
        color: (n + 2) % 16,
        expandX: n % 3 !== 2,
        expandY: n % 4 === 1,
      }),
    )
    for (const n of [3, 8])
      manySprites[n] = { ...manySprites[n], overlayId: manySprites[n + 1].id }
    manySprites[8] = { ...manySprites[8], expandX: false }
    const many = createSpriteSet({
      name: 'Many',
      multicolor1: 9,
      multicolor2: 13,
      sprites: manySprites,
    })
    const bits = createCharset({
      name: 'Bits',
      mode: 'bitmap',
      data: noise(256 * 8, 45),
      colors: noise(256, 46, 16),
      screenColors: noise(256, 47),
      attributeNames: ['', 'Wall', 'wall', '', 'Wall'],
    })
    const plain = createCharset({
      name: '  ',
      mode: 'multicolor',
      data: noise(2048, 48),
      colors: noise(256, 49, 16),
    })
    const cellColors = noise(40 * 25 * 3, 50, 16)
    for (let i = 0; i < cellColors.length; i += 3) cellColors[i] = 0xff
    const pic = createCharmap({
      name: 'Picture',
      charsetId: bits.id,
      width: 40,
      height: 25,
      cells: Uint16Array.from(noise(1000, 51)),
      cellColors,
    })
    const screen = createCharmap({
      name: 'Screen',
      charsetId: plain.id,
      width: 40,
      height: 25,
      cells: Uint16Array.from(noise(1000, 52)),
    })
    const strip = createCharmap({
      name: 'Strip',
      charsetId: plain.id,
      width: 90,
      height: 3,
      cells: Uint16Array.from(noise(270, 53)),
    })
    return createProject(
      {
        name: 'Exports',
        spriteSets: [set, lone, many],
        charsets: [bits, plain],
        maps: [pic, screen, strip],
      },
      NOW,
    )
  })()
  writeFileSync(join(outDir, 'exports.c64pad'), exportProjectFile(second))

  const projects: Array<[string, typeof full]> = [
    ['full.out.c64pad', full],
    ['exports.c64pad', second],
  ]
  for (const [file, p] of projects) {
    p.spriteSets.forEach((set, i) => {
      if (set.sprites.length) {
        const last = set.sprites.length - 1
        for (const pad of ['zero', 'attributes'] as const) {
          const range = { from: 0, to: last }
          out(
            file,
            'sprites-bin',
            i,
            [0, last, pad],
            sp.exportSpritesBin(set, range, pad),
          )
          out(
            file,
            'sprites-asm',
            i,
            [0, last, pad, 6, p.name],
            sp.exportSpritesKickAss(set, { range, pad, projectName: p.name }),
          )
        }
        for (const range of [
          { from: 0, to: last },
          { from: last, to: last },
          { from: Math.min(2, last), to: last },
        ]) {
          out(
            file,
            'sprites-program',
            i,
            [range.from, range.to, 'P-sprites.bin', 11, p.name],
            sp.spritesBinsProgram(set, 'P-sprites.bin', {
              range,
              projectName: p.name,
              background: 11,
            }),
          )
        }
        const mid = { from: Math.min(1, last), to: last }
        out(
          file,
          'sprites-bin',
          i,
          [mid.from, mid.to, 'attributes'],
          sp.exportSpritesBin(set, mid, 'attributes'),
        )
        out(
          file,
          'sprites-asm',
          i,
          [mid.from, mid.to, 'zero', 0, ''],
          sp.exportSpritesKickAss(set, {
            range: mid,
            pad: 'zero',
            projectName: '',
            background: 0,
          }),
        )
        out(
          file,
          'sprites-import',
          i,
          [mid.from, mid.to, 'my sprites.bin'],
          sp.spritesImport(set, 'my sprites.bin', { range: mid }),
        )
      }
      for (const bg of [0, 6]) {
        const r = sp.exportSpritesSpd(set, bg)
        out(file, 'sprites-spd', i, [bg], r.bytes, r.warnings)
      }
    })
    p.charsets.forEach((cs, i) => {
      out(file, 'charset-bin', i, [], ch.exportCharsetBin(cs))
      out(file, 'charset-colours', i, [], ch.exportCharColors(cs))
      out(file, 'charset-screen', i, [], ch.exportCharScreenColors(cs))
      out(file, 'charset-attributes', i, [], ch.exportCharAttributes(cs))
      out(
        file,
        'charset-asm',
        i,
        [p.name],
        ch.exportCharsetKickAss(cs, { projectName: p.name }),
      )
      const combos: Array<[string, string, string, string]> = [
        ['c.bin', 'col.bin', 'scr.bin', 'att.bin'],
        ['c.bin', '', '', ''],
        ['', 'col.bin', '', 'att.bin'],
        ['', '', 'scr.bin', ''],
        ['', '', '', ''],
      ]
      for (const [c, col, scr, att] of combos) {
        out(
          file,
          'charset-import',
          i,
          [c, col, scr, att],
          ch.charsetBinsImport(cs, {
            chars: c || undefined,
            colours: col || undefined,
            screen: scr || undefined,
            attributes: att || undefined,
          }),
        )
        out(
          file,
          'charset-program',
          i,
          [c, col, scr, att, p.name],
          ch.charsetBinsProgram(
            cs,
            {
              chars: c || undefined,
              colours: col || undefined,
              screen: scr || undefined,
              attributes: att || undefined,
            },
            { projectName: p.name },
          ),
        )
      }
    })
    p.maps.forEach((map, i) => {
      const cs = p.charsets.find((c) => c.id === map.charsetId)!
      out(file, 'map-low', i, [], ch.exportMapLow(map))
      out(file, 'map-high', i, [], ch.exportMapHigh(map))
      out(file, 'map-colours', i, [], ch.exportMapColors(map, cs))
      if (cs.mode === 'bitmap')
        out(file, 'map-screen', i, [], ch.exportMapScreenRam(map, cs))
      out(file, 'map-attributes', i, [], ch.exportMapAttributes(map, cs))
      for (const [colours, attributes, charset] of [
        [1, 0, 1],
        [0, 1, 0],
        [1, 1, 0],
      ]) {
        out(
          file,
          'map-asm',
          i,
          [colours, attributes, charset, p.name],
          ch.exportMapKickAss(map, cs, {
            projectName: p.name,
            colours: !!colours,
            attributes: !!attributes,
            charset: !!charset,
          }),
        )
      }
      const combos: Array<Array<string>> = [
        ['m.bin', 'h.bin', 'col.bin', 'scr.bin', 'att.bin', 'cs.bin'],
        ['m.bin', '', '', '', '', ''],
        ['m.bin', '', '', '', '', 'cs.bin'],
        ['', '', 'col.bin', '', '', ''],
        ['', '', '', 'scr.bin', 'att.bin', 'cs.bin'],
      ]
      for (const [m, h, col, scr, att, chars] of combos) {
        out(
          file,
          'map-program',
          i,
          [m, h, col, scr, att, chars, p.name],
          ch.mapBinsProgram(
            map,
            cs,
            {
              map: m || undefined,
              mapHigh: h || undefined,
              colours: col || undefined,
              screen: scr || undefined,
              attributes: att || undefined,
              charsetChars: chars || undefined,
            },
            { projectName: p.name },
          ),
        )
        out(
          file,
          'map-import',
          i,
          [m, h, col, scr, att],
          ch.mapBinsImport(map, cs, {
            map: m || undefined,
            mapHigh: h || undefined,
            colours: col || undefined,
            screen: scr || undefined,
            attributes: att || undefined,
          }),
        )
      }
      if (cs.mode === 'bitmap') {
        for (const [x, y] of [
          [0, 0],
          [5, 3],
          [100, 100],
        ]) {
          out(file, 'koala', i, [x, y], ch.exportKoala(map, cs, { x, y }))
        }
      }
      const ctm = ch.exportCharpadCtm(map, cs)
      out(file, 'ctm', i, [], ctm.bytes, ctm.warnings)
    })
  }
  // Run on C64: the viewer programs. A case the app refuses (it throws) is
  // written as <command>-err with no bytes: the C must return -1.
  {
    const sv = await import('@/emulator/sprite-viewer')
    const cv = await import('@/emulator/charmap-viewer')
    const run = (
      file: string,
      cmd: string,
      asset: number,
      args: Array<string | number>,
      make: () => Uint8Array,
    ) => {
      let bytes: Uint8Array | null = null
      try {
        bytes = make()
      } catch {
        bytes = null
      }
      if (bytes) out(file, cmd, asset, args, bytes)
      else out(file, `${cmd}-err`, asset, args, '')
    }
    // More placed sprites, and pictures, than the viewers have room for.
    const crowded = (() => {
      const sets = [0, 1].map((which) =>
        createSpriteSet({
          name: `Crowd ${which}`,
          multicolor1: 3 + which,
          multicolor2: 7 + which,
          sprites: Array.from({ length: 70 }, (_, i) =>
            createSprite({
              color: i % 16,
              mode: i % 3 ? 'multicolor' : 'hires',
              data: noise(63, 100 * which + i),
              expandX: i % 5 === 0,
              expandY: i % 7 === 0,
            }),
          ).map((s, i, a) =>
            i % 10 === 4 ? { ...s, overlayId: a[i + 1].id } : s,
          ),
        }),
      )
      const text = createCharset({ name: 'Text', mode: 'multicolor' })
      const tiles = createCharset({ name: 'Tiles', mode: 'bitmap' })
      const where = noise(600, 77)
      const mapOf = (
        charsetId: string,
        width: number,
        height: number,
        n: number,
      ) =>
        createCharmap({
          charsetId,
          width,
          height,
          sprites: Array.from({ length: n }, (_, i) => {
            const set = sets[where[i] % 3 ? 1 : 0]
            return {
              id: `crowd-${i}`,
              setId: set.id,
              spriteId: set.sprites[(i * 11) % 70].id,
              x: where[i + 200] % width,
              y: (where[i + 400] * 5) % height,
            }
          }),
        })
      return createProject(
        {
          name: 'Crowded',
          spriteOffset: { x: -11, y: 5 },
          spriteSets: sets,
          charsets: [text, tiles],
          maps: [
            mapOf(text.id, 40, 256, 200),
            mapOf(text.id, 300, 300, 150),
            mapOf(tiles.id, 40, 100, 60),
          ],
        },
        NOW,
      )
    })()
    writeFileSync(join(outDir, 'crowded.c64pad'), exportProjectFile(crowded))
    for (const [file, p] of [
      ...projects,
      ['crowded.c64pad', crowded] as (typeof projects)[number],
    ]) {
      p.spriteSets.forEach((set, i) => {
        const picks = [...new Set([0, 1, set.sprites.length - 1, 200])]
        for (const sel of picks) {
          for (let a = -1; a < set.animations.length; a++) {
            for (const bg of [6, 1]) {
              run(file, 'run-sprites', i, [sel, a, bg], () =>
                sv.buildViewerPrg(
                  sv.spriteSetShowcase(set, {
                    selectedId: set.sprites[sel]?.id ?? 'none',
                    animationId: a >= 0 ? set.animations[a].id : null,
                    background: bg,
                  }),
                ),
              )
            }
          }
        }
      })
      p.charsets.forEach((cs, i) => {
        run(file, 'run-charset', i, [], () => cv.charsetViewerPrg(cs).prg)
      })
      p.maps.forEach((map, i) => {
        const cs = p.charsets.find((c) => c.id === map.charsetId)!
        const starts: Array<[number, number, number]> = [
          [0, 0, 0],
          [1, 0, 0],
          [1, 5, 3],
          [1, 100, 100],
          [1, -3, 2],
        ]
        for (const [has, x, y] of starts) {
          run(file, 'run-map', i, [has, x, y], () => {
            const r = cv.mapViewerPrg(map, cs, has ? { x, y } : undefined, p)
            // rows, firstRow and leftOut ride along at the end, after the program
            const tail = new TextEncoder().encode(
              `|${r.rows}|${r.firstRow}|${r.leftOut}`,
            )
            const all = new Uint8Array(r.prg.length + tail.length)
            all.set(r.prg)
            all.set(tail, r.prg.length)
            return all
          })
        }
      })
    }
  }
  writeFileSync(join(outDir, 'export-index.txt'), lines.join('\n') + '\n')
}

// ---- imports: CharPad .ctm and Koala files read, converted and built by the
// app's own code. import-index.txt has one line per case:
//   <ctm|koala>|<input file>|<file name>|<add map 0/1>|<case>
// <case>.plan is the plan as text, and when it can be built, <case>.out.c64pad
// is full.out.c64pad with the import added (ids numbered).
{
  const { parseCtm } = await import('@/import/charpad/parse')
  const { convertCtm, ctmBaseName } = await import('@/import/charpad/convert')
  const { parseKoala, convertKoala, koalaBaseName } =
    await import('@/import/koala/koala')
  const { writeCtm } = await import('@/import/charpad/test-writer')
  const { koalaFile } = await import('@/import/koala/test-writer')
  const { ImportFileError } = await import('@/import/charset-import')
  const { uniqueName } = await import('@/import/aseprite/convert')
  const { addAsset } = await import('@/c64/project')
  const ch = await import('@/export/chars')
  const importDir = join(outDir, 'import')
  mkdirSync(importDir, { recursive: true })
  const numberIds = (text: string) => {
    const seen = new Map<string, number>()
    return text.replace(
      /"([0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12})"/g,
      (_m, id: string) => {
        if (!seen.has(id)) seen.set(id, seen.size + 1)
        return `"${('#' + seen.get(id)).padEnd(36)}"`
      },
    )
  }
  const lines: Array<string> = []
  let k = 0
  const add = (
    kind: 'ctm' | 'koala',
    fileName: string,
    bytes: Uint8Array,
    addMap = true,
  ) => {
    const name = String(++k).padStart(3, '0')
    writeFileSync(join(importDir, `${name}.in`), bytes)
    lines.push([kind, `${name}.in`, fileName, addMap ? 1 : 0, name].join('|'))
    const plan: Array<string> = []
    let built: string | null = null
    try {
      const read =
        kind === 'ctm'
          ? (() => {
              const doc = parseCtm(bytes)
              return {
                description: `CharPad file version ${doc.version}`,
                plan: convertCtm(doc),
              }
            })()
          : { description: '', plan: convertKoala(parseKoala(bytes)) }
      const p = read.plan
      plan.push(`description ${read.description}`)
      for (const f of p.facts) plan.push(`fact ${f}`)
      for (const n of p.notes) plan.push(`note ${n}`)
      if (p.error) plan.push(`error ${p.error}`)
      plan.push(
        `mode ${p.mode} chars ${p.chars} map ${p.map ? `${p.map.width}x${p.map.height}` : 'none'}`,
      )
      if (!p.error) {
        const base = (kind === 'ctm' ? ctmBaseName : koalaBaseName)(fileName)
        const names = {
          charset: uniqueName(base, full.charsets),
          map: uniqueName(base, full.maps),
        }
        const { charset, map } = p.build(names)
        let next = addAsset(full, 'charsets', charset)
        if (addMap && map) next = addAsset(next, 'maps', map)
        built = numberIds(exportProjectFile(next))
      }
    } catch (e) {
      if (!(e instanceof ImportFileError)) throw e
      plan.push(`error ${e.message}`)
    }
    writeFileSync(join(importDir, `${name}.plan`), plan.join('\n') + '\n')
    if (built) writeFileSync(join(importDir, `${name}.out.c64pad`), built)
  }

  const chars = (n: number, seed: number) =>
    Array.from({ length: n }, (_, i) => [...noise(8, seed + i)])
  const cells = (n: number, max: number, seed: number) =>
    [...noise(n, seed, 256)].map((v, i) => (v + i) % max)

  add(
    'ctm',
    'level1.ctm',
    writeCtm({
      version: 5,
      colouring: 0,
      base: [5, 0, 0],
      chars: chars(3, 100),
      map: { width: 4, height: 2, cells: cells(8, 3, 1) },
    }),
  )
  add(
    'ctm',
    'Multi.CTM',
    writeCtm({
      version: 5,
      mode: 1,
      chars: chars(20, 200),
      colours: chars(20, 300).map((c) => [c[0] & 15]),
      materials: [...noise(20, 4, 16)],
      map: { width: 10, height: 3, cells: cells(30, 20, 2) },
    }),
  )
  add(
    'ctm',
    'v6.ctm',
    writeCtm({
      version: 6,
      mode: 1,
      registers: [0, 9, 10, 0],
      chars: chars(256, 400),
      colours: chars(256, 500).map((c) => [c[0] & 15]),
      map: { width: 40, height: 25, cells: cells(1000, 256, 3) },
    }),
  )
  add(
    'ctm',
    'Font.ctm',
    writeCtm({
      version: 7,
      mode: 2,
      registers: [0, 1, 2, 3],
      chars: chars(64, 600),
      colours: chars(64, 700).map((c) => [c[0] & 15]),
      materials: [...noise(64, 5, 16)],
      map: { width: 8, height: 8, cells: cells(64, 256, 4) },
    }),
    false,
  )
  add(
    'ctm',
    'tiles.ctm',
    writeCtm({
      version: 7,
      tiles: true,
      chars: chars(2, 1),
      map: { width: 1, height: 1, cells: [0] },
    }),
  )
  add(
    'ctm',
    'big.ctm',
    writeCtm({
      version: 8,
      mode: 4,
      chars: chars(300, 800),
      colours: chars(300, 900).map((c) => [c[0] & 15, c[1] & 15, c[2] & 15]),
      map: {
        width: 30,
        height: 10,
        cells: cells(300, 300, 5).map((v, i) => (i === 7 ? 299 : v)),
      },
    }),
  )
  add(
    'ctm',
    'hiresbmp.ctm',
    writeCtm({
      version: 8,
      mode: 3,
      chars: chars(12, 1000),
      colours: Array.from({ length: 12 }, (_, i) => [
        i % 4 === 0 ? 2 : 6,
        i & 15,
      ]),
      map: { width: 6, height: 2, cells: cells(12, 12, 6) },
    }),
  )
  add(
    'ctm',
    'nomap.ctm',
    writeCtm({
      version: 9,
      colouring: 0,
      base: [3, 0, 0],
      chars: chars(5, 1100),
      map: { width: 0, height: 0, cells: [] },
    }),
  )
  {
    // CharPad 2.8's prototype V8: 4 header colours, 4 bytes per char.
    const v = writeCtm({
      version: 8,
      mode: 4,
      chars: chars(4, 1200),
      colours: chars(4, 1300).map((c) => [
        c[0] & 15,
        c[1] & 15,
        c[2] & 15,
        c[3] & 15,
      ]),
      map: { width: 2, height: 2, cells: [0, 1, 2, 3] },
    })
    const out = new Uint8Array(v.length + 1)
    out.set(v.subarray(0, 14))
    out[14] = 7
    out.set(v.subarray(14), 15)
    add('ctm', 'proto.ctm', out)
  }
  {
    const v7 = writeCtm({
      version: 7,
      chars: chars(10, 1400),
      map: { width: 5, height: 5, cells: cells(25, 10, 7) },
    })
    add('ctm', 'cut.ctm', v7.slice(0, 50))
    const bad = v7.slice()
    bad[14] = 0xb5
    add('ctm', 'marker.ctm', bad)
  }
  add('ctm', 'notctm.ctm', Uint8Array.from([1, 2, 3, 4, 5]))
  add('ctm', 'old.ctm', Uint8Array.from([0x43, 0x54, 0x4d, 4, 0, 0]))
  add('ctm', 'new.ctm', Uint8Array.from([0x43, 0x54, 0x4d, 10, 0, 0]))
  add(
    'ctm',
    'mode3v7.ctm',
    writeCtm({
      version: 7,
      mode: 3,
      chars: chars(1, 1),
      map: { width: 1, height: 1, cells: [0] },
    }),
  )
  add(
    'ctm',
    'mode7.ctm',
    writeCtm({
      version: 8,
      mode: 7,
      chars: chars(1, 1),
      map: { width: 1, height: 1, cells: [0] },
    }),
  )
  add(
    'ctm',
    'colouring5.ctm',
    writeCtm({
      version: 7,
      colouring: 5,
      chars: chars(1, 1),
      map: { width: 1, height: 1, cells: [0] },
    }),
  )
  add(
    'ctm',
    'high.ctm',
    writeCtm({
      version: 7,
      chars: chars(3, 1500),
      map: { width: 2, height: 1, cells: [1, 300] },
    }),
  )
  add(
    'ctm',
    'wide.ctm',
    writeCtm({
      version: 7,
      chars: chars(1, 1600),
      map: { width: 1100, height: 1, cells: new Array(1100).fill(0) },
    }),
  )
  // The app's own .ctm exports, read back.
  full.maps.forEach((map, i) => {
    const cs = full.charsets.find((c) => c.id === map.charsetId)!
    add(
      'ctm',
      `export ${i}.ctm`,
      ch.exportCharpadCtm(map, cs).bytes,
      i % 2 === 0,
    )
  })
  add('koala', 'picture.kla', koalaFile(300))
  add('koala', 'All different.KOA', koalaFile(1000))
  add('koala', 'raw.koa', koalaFile(5, false))
  add('koala', 'short.kla', new Uint8Array(5000))
  {
    const map = full.maps[2]
    const cs = full.charsets.find((c) => c.id === map.charsetId)!
    add('koala', 'Title.kla', ch.exportKoala(map, cs, { x: 3, y: 0 }))
  }
  writeFileSync(join(outDir, 'import-index.txt'), lines.join('\n') + '\n')
}

// ---- tracing (src/editor/tracing/placement.ts, char-tracing.ts)
// tracing.txt: one case a line, "<inputs> => <what the app gives>". Maps
// are named by their index in tracing.c64pad, pins as ch:map:x:y.
{
  const pl = await import('@/editor/tracing/placement')
  const ct = await import('@/editor/tracing/char-tracing')
  const { setCell } = await import('@/c64/charmap')
  const lines: Array<string> = []
  const sizes = ['one', 'width', 'height', 'fit', 'stretch', 'custom'] as const
  const images = [
    [24, 21],
    [320, 200],
    [17, 333],
    [1, 1],
    [640, 512],
  ]
  const targets = [
    [24, 21],
    [320, 200],
    [8, 8],
    [2048, 64],
  ]
  const crops = [
    { top: 0, bottom: 0, left: 0, right: 0 },
    { top: 3, bottom: 5, left: 7, right: 2 },
    { top: 900, bottom: 900, left: 900, right: 900 },
    { top: -4, bottom: 1, left: 0, right: 1000 },
  ]
  let k = 0
  for (const [iw, ih] of images)
    for (const [tw, th] of targets)
      for (const size of sizes) {
        const crop = crops[k % crops.length]
        const settings = {
          ...pl.DEFAULT_TRACING,
          crop,
          size,
          customPercent: [100, 250, 33, 0][k % 4],
          anchor: k % 9,
          nudge: { x: (k % 7) - 3, y: (k % 5) * 2 - 4 },
        }
        k++
        const p = pl.placeTracing(
          { width: iw, height: ih },
          { width: tw, height: th },
          settings,
        )
        const input = [
          iw,
          ih,
          tw,
          th,
          crop.top,
          crop.bottom,
          crop.left,
          crop.right,
          size,
          settings.customPercent,
          settings.anchor,
          settings.nudge.x,
          settings.nudge.y,
        ]
        lines.push(
          `place ${input.join(' ')} => ${[p.source.x, p.source.y, p.source.width, p.source.height, p.target.x, p.target.y, p.target.width, p.target.height, p.scaleX, p.scaleY].join(' ')}`,
        )
        const sc = pl.sizeCheck(
          { width: iw, height: ih },
          { width: tw, height: th },
          crop,
        )
        lines.push(
          `size ${[iw, ih, tw, th, crop.top, crop.bottom, crop.left, crop.right].join(' ')} => ${[sc.width, sc.height, sc.wider, sc.taller].join(' ')}`,
        )
        const [dx, dy] = [(k % 3) * 8, (k % 4) * 8]
        const f = pl.followShift(
          settings,
          { width: iw, height: ih },
          { width: tw, height: th },
          { width: tw + dx + 8, height: th + dy },
          dx,
          dy,
        )
        lines.push(
          `follow ${input.join(' ')} ${tw + dx + 8} ${th + dy} ${dx} ${dy} => ${f.nudge.x} ${f.nudge.y}`,
        )
      }

  // Char tracing on three maps of one charset.
  const tcs = createCharset({ name: 'Traced' })
  let a = createCharmap({ charsetId: tcs.id, name: 'A', width: 6, height: 4 })
  let b = createCharmap({ charsetId: tcs.id, name: 'B', width: 3, height: 3 })
  let c = createCharmap({ charsetId: tcs.id, name: 'C', width: 40, height: 30 })
  const codes = noise(24, 90, 6)
  codes.forEach(
    (v, i) => (a = setCell(a, i % 6, Math.floor(i / 6), v + 64 * (i % 3))),
  )
  b = { ...b, blank: 2 }
  noise(9, 91, 4).forEach(
    (v, i) => (b = setCell(b, i % 3, Math.floor(i / 3), v)),
  )
  for (let i = 0; i < 1200; i++) c = setCell(c, i % 40, Math.floor(i / 40), 1)
  const maps = [a, b, c]
  const tp = createProject({ name: 'Tracing', charsets: [tcs], maps }, NOW)
  writeFileSync(join(outDir, 'tracing.c64pad'), exportProjectFile(tp))
  const mapIndex = (id: string) => maps.findIndex((m) => m.id === id)
  const pinsText = (prefs: {
    pins: Record<number, { mapId: string; x: number; y: number }>
  }) =>
    Object.entries(prefs.pins)
      .map(([ch, s]) => `${ch}:${mapIndex(s.mapId)}:${s.x}:${s.y}`)
      .join(',') || '-'
  const pinsOf = (text: string) => {
    const pins: Record<number, { mapId: string; x: number; y: number }> = {}
    if (text !== '-')
      for (const p of text.split(',')) {
        const [ch, m, x, y] = p.split(':').map(Number)
        pins[ch] = { mapId: maps[m].id, x, y }
      }
    return { ...ct.DEFAULT_CHAR_TRACING, pins }
  }
  const lists = ['0,1,2', '1', '2,0', '1,0']
  for (const list of lists)
    for (const ch of [0, 1, 2, 3, 5, 65])
      for (const ecm of [false, true])
        for (const pin of ['-', '0:1:1', '0:9:0', '2:3:29', '1:0:0']) {
          const ms = list.split(',').map((i) => maps[Number(i)])
          const spot =
            pin === '-'
              ? undefined
              : (() => {
                  const [m, x, y] = pin.split(':').map(Number)
                  return { mapId: maps[m].id, x, y }
                })()
          const src = ct.traceSources(ms, ch, ecm, spot)
          lines.push(
            `sources ${list} ${ch} ${ecm ? 1 : 0} ${pin} => ${src.length} ${src
              .slice(0, 6)
              .map(
                (s) => `${mapIndex(s.mapId)}:${s.x}:${s.y}:${s.pinned ? 1 : 0}`,
              )
              .join(
                ',',
              )} ${src.length ? `${mapIndex(src[src.length - 1].mapId)}:${src[src.length - 1].x}:${src[src.length - 1].y}` : '-'}`,
          )
        }
  const pinSets = ['-', '1:0:2:3,5:1:0:0,7:0:5:0,9:2:39:29', '3:0:0:3,4:0:1:1']
  for (const pins of pinSets) {
    for (const [m, dx, dy, w, h] of [
      [0, 1, 0, 7, 4],
      [0, -2, 1, 6, 5],
      [1, 0, -1, 3, 2],
      [2, 0, 0, 40, 30],
    ]) {
      const r = ct.shiftPins(pinsOf(pins), maps[m].id, dx, dy, w, h)
      lines.push(`shift ${pins} ${m} ${dx} ${dy} ${w} ${h} => ${pinsText(r)}`)
    }
    for (const [m, y, count, undo] of [
      [0, 1, 2, 0],
      [0, 0, 1, 1],
      [0, 2, 1, 1],
      [2, 10, 5, 0],
    ]) {
      const r = ct.dropPinRows(pinsOf(pins), maps[m].id, y, count, undo === 1)
      lines.push(`drop ${pins} ${m} ${y} ${count} ${undo} => ${pinsText(r)}`)
    }
    for (const [m, x, y, ecm] of [
      [0, 0, 0, 0],
      [0, 4, 2, 1],
      [1, 1, 1, 0],
    ]) {
      const brush = {
        width: 3,
        height: 2,
        cells: Uint16Array.of(2, 65, 1, 2, 7, 129),
      }
      const r = ct.pinBrush(pinsOf(pins), maps[m], brush, x, y, ecm === 1)
      lines.push(
        `brush ${pins} ${m} ${x} ${y} ${ecm} => ${pinsText(r.prefs)} ${r.pinned.join(',') || '-'}`,
      )
    }
  }
  writeFileSync(join(outDir, 'tracing.txt'), lines.join('\n') + '\n')
}
