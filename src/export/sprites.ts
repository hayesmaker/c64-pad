import { SPRITE_SHAPE, readPixels } from '@/c64/bitmap'
import { COLOR_NAMES } from '@/c64/palette'
import { SPRITE_BYTES, SPRITE_HEIGHT, SPRITE_STRIDE } from '@/c64/sprite'
import { SPRITE_RENDER_WIDTH, renderSprite } from '@/c64/sprite-set'
import { asm, fillCall, kickAssProgram, oneLine } from './kickass-program'
import type { C64Color } from '@/c64/palette'
import type { IndexedImage } from '@/c64/render'
import type { Sprite } from '@/c64/sprite'
import type { SpriteSet } from '@/c64/sprite-set'

/** Inclusive range of sprite indices to export. */
export interface SpriteRange {
  from: number
  to: number
}

export function fullRange(set: SpriteSet): SpriteRange {
  return { from: 0, to: set.sprites.length - 1 }
}

function spritesIn(set: SpriteSet, range: SpriteRange): Array<Sprite> {
  const { from, to } = range
  if (
    !Number.isInteger(from) ||
    !Number.isInteger(to) ||
    from < 0 ||
    to < from ||
    to >= set.sprites.length
  ) {
    throw new RangeError(
      `Sprite range ${from}-${to} outside 0-${set.sprites.length - 1}`,
    )
  }
  return set.sprites.slice(from, to + 1)
}

/**
 * SpritePad-style attribute byte (also used as byte 64 of a sprite block):
 * bits 0-3 colour, bit 4 overlay (next sprite is drawn over this one),
 * bit 5 expand X, bit 6 expand Y, bit 7 multicolour.
 */
export function spriteAttributeByte(
  sprite: Sprite,
  overlayIsNext = false,
): number {
  return (
    (sprite.color & 0x0f) |
    (overlayIsNext ? 0x10 : 0) |
    (sprite.expandX ? 0x20 : 0) |
    (sprite.expandY ? 0x40 : 0) |
    (sprite.mode === 'multicolor' ? 0x80 : 0)
  )
}

/** Does sprite i have the sprite right after it as its overlay? */
function overlaysNext(set: SpriteSet, i: number): boolean {
  const next = set.sprites.at(i + 1)
  return !!next && set.sprites[i].overlayId === next.id
}

export type PadByte = 'zero' | 'attributes'

/**
 * Raw sprite data, 64 bytes per sprite as it sits in memory: 63 bytes of
 * pixels plus a 64th byte that is 0 or the SpritePad attribute byte.
 */
export function exportSpritesBin(
  set: SpriteSet,
  range: SpriteRange = fullRange(set),
  pad: PadByte = 'zero',
): Uint8Array {
  const sprites = spritesIn(set, range)
  const out = new Uint8Array(sprites.length * SPRITE_STRIDE)
  sprites.forEach((sprite, i) => {
    out.set(sprite.data, i * SPRITE_STRIDE)
    if (pad === 'attributes') {
      out[i * SPRITE_STRIDE + SPRITE_BYTES] = spriteAttributeByte(
        sprite,
        overlaysNext(set, range.from + i),
      )
    }
  })
  return out
}

/** A KickAssembler-safe identifier from a display name. */
export function asmLabel(name: string, fallback = 'data'): string {
  const label = name
    .trim()
    .toLowerCase()
    .replace(/[^a-z0-9_]+/g, '_')
    .replace(/^_+|_+$/g, '')
  return !label ? fallback : /^[0-9]/.test(label) ? `_${label}` : label
}

const hex = (n: number) => '$' + n.toString(16).padStart(2, '0')

/** A row of a sprite as text: hires '#'/'.', multicolour '1','2','3'/'.' doubled. */
function rowPicture(sprite: Sprite, pixels: Uint8Array, y: number): string {
  if (sprite.mode === 'hires') {
    return Array.from(pixels.slice(y * 24, y * 24 + 24), (p) =>
      p ? '#' : '.',
    ).join('')
  }
  return Array.from(pixels.slice(y * 12, y * 12 + 12), (p) =>
    (p ? String(p) : '.').repeat(2),
  ).join('')
}

/**
 * KickAssembler source: one label per sprite, 64 bytes each (63 data + pad),
 * with a picture of each row in the comments and the colours as constants.
 */
export function exportSpritesKickAss(
  set: SpriteSet,
  {
    range = fullRange(set),
    pad = 'zero',
    projectName = '',
    background = 6,
  }: {
    range?: SpriteRange
    pad?: PadByte
    projectName?: string
    /** The screen behind the sprites. */
    background?: C64Color
  } = {},
): string {
  return kickAssProgram(
    projectName,
    showSprites(set, range, background),
    spritesSource(set, range, pad, projectName),
    SPRITES_PLACE,
  )
}

/**
 * The KickAss tab's ".bin imports": a program that imports the sprites .bin
 * (made by exportSpritesBin with the same range) and shows them.
 */
export function spritesBinsProgram(
  set: SpriteSet,
  fileName: string,
  {
    range = fullRange(set),
    projectName = '',
    background = 6,
  }: { range?: SpriteRange; projectName?: string; background?: C64Color } = {},
): string {
  return kickAssProgram(
    projectName,
    showSprites(set, range, background),
    spritesImport(set, fileName, { range, program: true })
      .replace(/\n$/, '')
      .split('\n'),
    SPRITES_PLACE,
  )
}

/** Sprites go where the VIC sees them: $2000-$3fff, 128 at most. */
const SPRITES_PLACE = {
  at: '$2000',
  end: '$4000',
  tooFar:
    'The sprites run past $3FFF, where the VIC (bank 0) can not see them: export 128 at most',
}

/**
 * Code that shows up to 8 sprites of the range side by side, with their
 * colours, modes and expansion; an overlay sits on the sprite under it.
 */
function showSprites(
  set: SpriteSet,
  range: SpriteRange,
  background: C64Color,
): { about: string; lines: Array<string> } {
  spritesIn(set, range)
  const prefix = asmLabel(set.name, 'sprites')
  // Sprites to show, an overlay with its base (on top: the lower slot).
  const groups: Array<Array<number>> = []
  let slotsUsed = 0
  for (let i = range.from; i <= range.to; i++) {
    const group = overlaysNext(set, i) && i + 1 <= range.to ? [i + 1, i] : [i]
    if (slotsUsed + group.length > 8) break
    groups.push(group)
    slotsUsed += group.length
    i += group.length - 1
  }
  const slots: Array<{ index: number; x: number; y: number }> = []
  let x = 32
  let y = 70
  let rowHeight = 0
  for (const group of groups) {
    // An overlay may be expanded when its base is not: room for both.
    const w = group.some((i) => set.sprites[i].expandX) ? 48 : 24
    const h = group.some((i) => set.sprites[i].expandY) ? 42 : 21
    if (x + w > 344) {
      x = 32
      y += rowHeight + 12
      rowHeight = 0
    }
    for (const index of group) slots.push({ index, x, y })
    x += w + 16
    rowHeight = Math.max(rowHeight, h)
  }
  /** A bit per slot (slot 0 in bit 0) where `on` holds. */
  const bits = (on: (slot: { index: number; x: number }) => boolean) =>
    '%' +
    Array.from({ length: 8 }, (_, k) => {
      const slot = slots.at(7 - k)
      return slot && on(slot) ? '1' : '0'
    }).join('')
  const sprite = (index: number) => set.sprites[index]
  const shown = slots.map((s) => s.index).sort((a, b) => a - b)
  const all = shown.length === range.to - range.from + 1
  const lines = [
    ...asm(
      'sei',
      `lda #${background}  // background`,
      'sta $d020',
      'sta $d021',
      `lda #${set.multicolor1}  // multicolour 1`,
      'sta $d025',
      `lda #${set.multicolor2}  // multicolour 2`,
      'sta $d026',
    ),
    ...fillCall('$0400', 1000, 32, 'clear the screen'),
  ]
  slots.forEach((slot, k) => {
    lines.push(
      ...asm(
        `lda #(${prefix}_${slot.index} & $3fff) / 64  // sprite ${slot.index}`,
        `sta $07f8 + ${k}`,
        `lda #${sprite(slot.index).color}  // its colour`,
        `sta $d027 + ${k}`,
        `lda #${slot.x & 0xff}`,
        `sta $d000 + ${k * 2}`,
        `lda #${slot.y}`,
        `sta $d001 + ${k * 2}`,
      ),
    )
  })
  lines.push(
    ...asm(
      `lda #${bits((slot) => slot.x > 255)}  // x 256 and up`,
      'sta $d010',
      `lda #${bits((slot) => sprite(slot.index).mode === 'multicolor')}  // multicolour`,
      'sta $d01c',
      `lda #${bits((slot) => sprite(slot.index).expandX)}  // expand X`,
      'sta $d01d',
      `lda #${bits((slot) => sprite(slot.index).expandY)}  // expand Y`,
      'sta $d017',
      `lda #${bits(() => true)}  // on`,
      'sta $d015',
    ),
  )
  return {
    about: all
      ? `sprite${shown.length === 1 ? '' : 's'} ${range.from}${range.to > range.from ? `-${range.to}` : ''}`
      : `sprites ${shown[0]}-${shown[shown.length - 1]} (8 hardware sprites at a time)`,
    lines,
  }
}

/** The sprites as .byte rows with labels and colours (the data part). */
function spritesSource(
  set: SpriteSet,
  range: SpriteRange,
  pad: PadByte,
  projectName: string,
): Array<string> {
  const sprites = spritesIn(set, range)
  const prefix = asmLabel(set.name, 'sprites')
  const lines: Array<string> = []
  const colour = (c: C64Color) => `${c} // ${COLOR_NAMES[c]}`
  lines.push(
    `// Sprite set "${oneLine(set.name)}"${projectName ? ` from project "${oneLine(projectName)}"` : ''}`,
    `// ${sprites.length} sprite(s), sprites ${range.from}-${range.to}, 64 bytes each (63 data + 1 ${pad === 'zero' ? 'zero pad' : 'attribute byte'}).`,
    '// Generated by C64-Pad. Place on a 64-byte boundary so sprite pointers = address / 64.',
    '',
    `.label ${prefix}_mc1 = ${colour(set.multicolor1)} ($d025)`,
    `.label ${prefix}_mc2 = ${colour(set.multicolor2)} ($d026)`,
  )
  sprites.forEach((sprite, i) => {
    lines.push(
      `.label ${prefix}_${range.from + i}_color = ${colour(sprite.color)} ($d027+n)`,
    )
  })
  lines.push('', '.align $40', `${prefix}:`)
  sprites.forEach((sprite, i) => {
    const index = range.from + i
    const pixels = readPixels(sprite.data, SPRITE_SHAPE, sprite.mode)
    lines.push(
      '',
      `// Sprite ${index} "${oneLine(sprite.name)}": ${sprite.mode === 'multicolor' ? 'multicolour' : 'hires'}${sprite.expandX ? ', expand X' : ''}${sprite.expandY ? ', expand Y' : ''}`,
      `${prefix}_${index}:`,
    )
    for (let y = 0; y < SPRITE_HEIGHT; y++) {
      const bytes = Array.from(sprite.data.slice(y * 3, y * 3 + 3), hex).join(
        ', ',
      )
      lines.push(`  .byte ${bytes}  // ${rowPicture(sprite, pixels, y)}`)
    }
    const last =
      pad === 'zero' ? 0 : spriteAttributeByte(sprite, overlaysNext(set, index))
    lines.push(
      `  .byte ${hex(last)}  // ${pad === 'zero' ? 'pad' : 'attributes'}`,
    )
  })
  return lines
}

/**
 * KickAssembler lines that pull in a sprites .bin (made by exportSpritesBin)
 * with `.import binary`: colours and a label per sprite.
 */
export function spritesImport(
  set: SpriteSet,
  fileName: string,
  {
    range = fullRange(set),
    program = false,
  }: { range?: SpriteRange; program?: boolean } = {},
): string {
  const sprites = spritesIn(set, range)
  const prefix = asmLabel(set.name, 'sprites')
  const colour = (c: C64Color) => `${c} // ${COLOR_NAMES[c]}`
  return [
    `// Sprite set "${oneLine(set.name)}": sprites ${range.from}-${range.to}, 64 bytes each`,
    `.label ${prefix}_count = ${sprites.length}`,
    `.label ${prefix}_mc1 = ${colour(set.multicolor1)} ($d025)`,
    `.label ${prefix}_mc2 = ${colour(set.multicolor2)} ($d026)`,
    ...sprites.map(
      (sprite, i) =>
        `.label ${prefix}_${range.from + i}_color = ${colour(sprite.color)} ($d027+n)`,
    ),
    '',
    '// Sprite pointers are address / 64, so keep it on a 64-byte boundary',
    '.align $40',
    `${prefix}:`,
    `    .import binary "${fileName}"`,
    ...sprites.map(
      (sprite, i) =>
        `.label ${prefix}_${range.from + i} = ${prefix} + ${i * SPRITE_STRIDE}  // ${sprite.name.replace(/[\r\n]/g, ' ')}`,
    ),
    '',
    ...(program
      ? []
      : [
          `// Show sprite ${range.from} as sprite 0 (screen at $0400, VIC bank 0):`,
          `//     lda #(${prefix}_${range.from} & $3fff) / 64`,
          '//     sta $07f8',
          '',
        ]),
  ].join('\n')
}

export interface SpdResult {
  bytes: Uint8Array
  /** Things SPD V1 can't store, which were left out. */
  warnings: Array<string>
}

/**
 * SpritePad SPD V1 (SpritePad 2.0; read by all later SpritePad releases):
 * "SPD", version 1, sprites-1, animations-1, $d021, $d025, $d026, then 64
 * bytes per sprite (byte 64 = attributes), then four animation lists
 * (from frame, to frame, timer, attributes: bit 4 ping-pong, bit 7 enabled).
 */
export function exportSpritesSpd(
  set: SpriteSet,
  background: C64Color = 0,
): SpdResult {
  const warnings: Array<string> = []
  if (set.sprites.length > 256)
    throw new RangeError('SPD files hold at most 256 sprites')

  set.sprites.forEach((sprite, i) => {
    if (sprite.overlayId && !overlaysNext(set, i)) {
      warnings.push(
        `Sprite ${i} "${sprite.name}": SPD only stores an overlay on the very next sprite; this overlay was left out.`,
      )
    }
  })

  const animations: Array<{
    from: number
    to: number
    speed: number
    pingpong: boolean
  }> = []
  for (const anim of set.animations) {
    const indices = anim.frames.map((id) =>
      set.sprites.findIndex((s) => s.id === id),
    )
    const contiguous =
      indices.length > 0 &&
      indices.every((v, k) => v >= 0 && v === indices[0] + k)
    if (!contiguous) {
      warnings.push(
        `Animation "${anim.name}": SPD only stores a run of consecutive sprites (e.g. 4-7); it was left out.`,
      )
      continue
    }
    animations.push({
      from: indices[0],
      to: indices[indices.length - 1],
      speed: anim.speed,
      pingpong: anim.mode === 'pingpong',
    })
  }
  if (animations.length > 256)
    throw new RangeError('SPD files hold at most 256 animations')
  // The header stores count-1, so a file always has at least one animation;
  // with none to save, write a single disabled one.
  const enabled = animations.length > 0
  const anims = enabled
    ? animations
    : [{ from: 0, to: 0, speed: 1, pingpong: false }]

  const n = set.sprites.length
  const a = anims.length
  const bytes = new Uint8Array(9 + 64 * n + 4 * a)
  bytes.set([
    0x53,
    0x50,
    0x44,
    1,
    n - 1,
    a - 1,
    background,
    set.multicolor1,
    set.multicolor2,
  ])
  set.sprites.forEach((sprite, i) => {
    const at = 9 + i * 64
    bytes.set(sprite.data, at)
    bytes[at + 63] = spriteAttributeByte(sprite, overlaysNext(set, i))
  })
  const base = 9 + 64 * n
  anims.forEach((anim, k) => {
    bytes[base + k] = anim.from
    bytes[base + a + k] = anim.to
    bytes[base + 2 * a + k] = anim.speed
    bytes[base + 3 * a + k] = (anim.pingpong ? 0x10 : 0) | (enabled ? 0x80 : 0)
  })
  return { bytes, warnings }
}

/**
 * Sprites laid out in a grid as an indexed image (for PNG export). Each cell
 * is 24×21; expand flags are ignored. -1 = transparent.
 */
export function renderSpriteSheet(
  set: SpriteSet,
  {
    range = fullRange(set),
    columns = 8,
    gap = 0,
  }: { range?: SpriteRange; columns?: number; gap?: number } = {},
): IndexedImage {
  const sprites = spritesIn(set, range)
  const cols = Math.max(1, Math.min(columns, sprites.length))
  const rows = Math.ceil(sprites.length / cols)
  const width = cols * SPRITE_RENDER_WIDTH + (cols - 1) * gap
  const height = rows * SPRITE_HEIGHT + (rows - 1) * gap
  const pixels = new Int8Array(width * height).fill(-1)
  sprites.forEach((sprite, i) => {
    const img = renderSprite(set, sprite)
    const ox = (i % cols) * (SPRITE_RENDER_WIDTH + gap)
    const oy = Math.floor(i / cols) * (SPRITE_HEIGHT + gap)
    for (let y = 0; y < SPRITE_HEIGHT; y++) {
      for (let x = 0; x < SPRITE_RENDER_WIDTH; x++) {
        pixels[(oy + y) * width + ox + x] = img[y * SPRITE_RENDER_WIDTH + x]
      }
    }
  })
  return { width, height, pixels }
}
