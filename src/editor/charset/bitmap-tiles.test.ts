import { describe, expect, it } from 'vitest'
import { createCharmap } from '@/c64/charmap'
import { createCharset, setCharBytes } from '@/c64/charset'
import { trimmedSize } from './bitmap-tiles'

const big = (tiles: number) =>
  createCharset({ mode: 'bitmap', data: new Uint8Array(tiles * 8) })

describe('trimmedSize', () => {
  it('keeps tiles with pixels and tiles maps use, 256 at least', () => {
    expect(trimmedSize(big(768), [])).toBe(256)
    const drawn = setCharBytes(big(768), 400, new Uint8Array(8).fill(1))
    expect(trimmedSize(drawn, [])).toBe(401)
    const map = createCharmap({
      charsetId: '',
      cells: Uint16Array.from({ length: 1000 }, (_, i) => (i === 5 ? 600 : 0)),
    })
    expect(trimmedSize(drawn, [map])).toBe(601)
    expect(trimmedSize(big(768), [{ ...map, blank: 700 }])).toBe(701)
  })
})
