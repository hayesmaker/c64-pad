import { execFileSync, spawnSync } from 'node:child_process'
import { mkdtempSync, readFileSync, writeFileSync } from 'node:fs'
import { tmpdir } from 'node:os'
import { join } from 'node:path'
import { describe, expect, it } from 'vitest'
import { crc32, zipFiles } from './zip'

const hasUnzip = spawnSync('unzip', ['-v']).status === 0

describe('zipFiles', () => {
  it('computes the standard CRC-32', () => {
    expect(crc32(new TextEncoder().encode('123456789'))).toBe(0xcbf43926)
  })

  it.skipIf(!hasUnzip)('writes a zip that unzip reads back', () => {
    const bin = Uint8Array.from({ length: 300 }, (_, i) => i & 0xff)
    const zip = zipFiles([
      { name: 'Game-Ships.asm', data: '// ships · made with C64-Pad\n' },
      { name: 'Game-Ships.bin', data: bin },
    ])
    const dir = mkdtempSync(join(tmpdir(), 'zip-'))
    writeFileSync(join(dir, 'out.zip'), zip)
    execFileSync('unzip', ['-q', 'out.zip'], { cwd: dir })
    expect(readFileSync(join(dir, 'Game-Ships.asm'), 'utf8')).toBe(
      '// ships · made with C64-Pad\n',
    )
    expect([...readFileSync(join(dir, 'Game-Ships.bin'))]).toEqual([...bin])
  })
})
