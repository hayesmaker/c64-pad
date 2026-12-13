/**
 * KickAssembler programs made by the exports: BasicUpstart, the code that
 * shows what was exported, small fill and copy routines, then the data.
 */

/** A name for a `//` comment: line breaks would end the comment. */
export const oneLine = (name: string) => name.replace(/[\r\n]/g, ' ')

/** Where the data starts: after the screen, charset and bitmap. */
export const PROGRAM_DATA = '$4000'

/** Lines of code (indented) and labels (not). */
export const asm = (...lines: Array<string>) =>
  lines.map((l) => (l.endsWith(':') || l.startsWith('!') ? l : `        ${l}`))

export const setPtr = (zp: string, value: string) =>
  asm(`lda #<${value}`, `sta ${zp}`, `lda #>${value}`, `sta ${zp} + 1`)

export const addPtr = (zp: string, n: number) =>
  asm(
    'clc',
    `lda ${zp}`,
    `adc #<${n}`,
    `sta ${zp}`,
    `lda ${zp} + 1`,
    `adc #>${n}`,
    `sta ${zp} + 1`,
  )

/** Calls fill: n bytes of value from address. */
export const fillCall = (
  address: string,
  n: number,
  value: number,
  about: string,
) => [
  ...setPtr('dst', address),
  ...setPtr('len', String(n)),
  ...asm(`lda #${value}`, `jsr fill${about ? `  // ${about}` : ''}`),
]

/** Calls copy: n bytes from label to address. */
export const copyCall = (
  from: string,
  address: string,
  n: number,
  about: string,
) => [
  ...setPtr('src', from),
  ...setPtr('dst', address),
  ...setPtr('len', String(n)),
  ...asm(`jsr copy  // ${about}`),
]

/** The whole program: header, BasicUpstart, the code, then the data. */
export function kickAssProgram(
  projectName: string,
  show: { about: string; lines: Array<string> },
  data: Array<string>,
  place: {
    /** Where the data goes. */
    at: string
    /** The first address it must not reach, and why. */
    end: string
    tooFar: string
  } = {
    at: PROGRAM_DATA,
    end: '$d000',
    tooFar:
      'The data runs past $CFFF: too much to load into a C64 with this program',
  },
): string {
  return [
    `// ${oneLine(projectName)} · made with C64-Pad`,
    `// A KickAssembler program: assemble and run it to see ${show.about}.`,
    '//     java -jar KickAss.jar <this file>',
    `// The code is at $0810, the data from ${place.at}; the screen is at $0400.`,
    '',
    '.const src = $f7  // zero page pointers',
    '.const dst = $f9',
    '.const csrc = $fb',
    '.const cdst = $fd',
    '.const len = $22',
    '.const tile = $24',
    '.const bmp = $26',
    '.const hsrc = $28',
    '.const ssrc = $2a',
    '.const count = $2c',
    '.const col = $2d',
    '',
    'BasicUpstart2(start)',
    '',
    '* = $0810 "Code"',
    'start:',
    ...show.lines,
    'done:',
    ...asm('jmp done  // stay on this screen'),
    '',
    '// Fills len bytes from dst with A.',
    'fill:',
    ...asm('ldy #0', 'ldx len + 1', 'beq fillRest'),
    'fillPage:',
    ...asm(
      'sta (dst),y',
      'iny',
      'bne fillPage',
      'inc dst + 1',
      'dex',
      'bne fillPage',
    ),
    'fillRest:',
    ...asm('ldx len', 'beq fillDone'),
    'fillByte:',
    ...asm('sta (dst),y', 'iny', 'dex', 'bne fillByte'),
    'fillDone:',
    ...asm('rts'),
    '',
    '// Copies len bytes from src to dst.',
    'copy:',
    ...asm('ldy #0', 'ldx len + 1', 'beq copyRest'),
    'copyPage:',
    ...asm(
      'lda (src),y',
      'sta (dst),y',
      'iny',
      'bne copyPage',
      'inc src + 1',
      'inc dst + 1',
      'dex',
      'bne copyPage',
    ),
    'copyRest:',
    ...asm('ldx len', 'beq copyDone'),
    'copyByte:',
    ...asm('lda (src),y', 'sta (dst),y', 'iny', 'dex', 'bne copyByte'),
    'copyDone:',
    ...asm('rts'),
    '',
    `* = ${place.at} "Data"`,
    ...data,
    '',
    `.errorif * > ${place.end}, "${place.tooFar}"`,
    '',
  ].join('\n')
}
