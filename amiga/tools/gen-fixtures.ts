// Writes amiga/tests/fixtures from the app's own project code, so the Amiga
// port is tested against exactly what the TypeScript app reads and writes.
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
  const textMap = createCharmap({
    name: 'Level 1',
    charsetId: text.id,
    width: 48,
    height: 30,
    blank: 32,
    cells: Uint16Array.from(noise(48 * 30, 12)),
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
  ok('extras', pretty(r))
}

{
  const r = raw(fullText)
  const p = r.project
  p.program = null
  delete p.notes
  delete p.dateDesigned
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
          onSprite(n[1], (x) => sp.setSpriteColor(x, n[2] as never))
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
