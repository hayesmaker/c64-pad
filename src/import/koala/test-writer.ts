/** Koala test files (tests only). */

/** A Koala file using `patterns` different cells, coloured by position. */
export function koalaFile(patterns: number, withLoadAddress = true) {
  const out = new Uint8Array(10003)
  out[0] = 0x00
  out[1] = 0x60
  for (let i = 0; i < 1000; i++) {
    const p = i % patterns
    for (let b = 0; b < 8; b++) {
      out[2 + i * 8 + b] = b === 0 ? p & 0xff : b === 1 ? p >> 8 : 0x1b * b
    }
    // Mostly one colour set per pattern, some cells different.
    const odd = i % 7 === 0
    out[8002 + i] = odd ? 0x2a : ((p & 15) << 4) | ((p + 1) & 15)
    out[9002 + i] = odd ? 5 : (p + 2) & 15
  }
  out[10002] = 6
  return withLoadAddress ? out : out.slice(2)
}
