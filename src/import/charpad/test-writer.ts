/**
 * Writes small CharPad .ctm files in each version for tests (no tiles unless
 * `tiles` is set, which only sets the flag).
 */
export interface CtmSpec {
  version: 5 | 6 | 7 | 8 | 9
  /** 0 hires, 1 multicolour, 2 ECM, 3 hires bitmap, 4 multicolour bitmap. */
  mode?: number
  /** 0 global, 1 per tile, 2 per char. */
  colouring?: number
  registers?: [number, number, number, number]
  /** Global colours: text [colour]; bitmap [ram, low, high] as CharPad stores them. */
  base?: [number, number, number]
  /** 8 bytes per char. */
  chars: Array<Array<number>>
  /** Per char, as stored: text [colour]; hires bitmap [paper, ink]; MC bitmap [ram, 10, 01]. */
  colours?: Array<Array<number>>
  materials?: Array<number>
  map: { width: number; height: number; cells: Array<number> }
  tiles?: boolean
}

export function writeCtm(spec: CtmSpec): Uint8Array {
  const {
    version,
    mode = 0,
    colouring = 2,
    registers = [6, 11, 12, 2],
    base = [14, 0, 0],
    chars,
    materials = chars.map(() => 0),
  } = spec
  const colours = spec.colours ?? chars.map(() => [base[0]])
  const out: Array<number> = [0x43, 0x54, 0x4d, version]
  const word = (n: number) => [n & 0xff, n >> 8]
  const charBytes = chars.flat()
  const attributes = chars.map((_, i) => (materials[i] << 4) | colours[i][0])
  const mapWords = spec.map.cells.flatMap(word)
  const mapSize = [...word(spec.map.width), ...word(spec.map.height)]
  let block = 0
  const addBlock = (data: Array<number>) =>
    out.push(0xda, 0xb0 | block++, ...data)

  if (version === 5) {
    const flags = (spec.tiles ? 1 : 0) | (mode === 1 ? 4 : 0)
    out.push(...registers.slice(0, 3), base[0], colouring, flags)
    out.push(...word(chars.length - 1), 0, 0, 1, 1, ...mapSize)
    out.push(...charBytes, ...attributes, ...mapWords)
    return Uint8Array.from(out)
  }
  if (version === 6) {
    const flags = (mode === 1 ? 1 : 0) | (spec.tiles ? 2 : 0)
    out.push(...registers.slice(0, 3), base[0], colouring, flags)
  } else if (version === 7) {
    out.push(...registers, base[0], colouring, mode, spec.tiles ? 1 : 0)
  } else {
    out.push(mode, colouring, spec.tiles ? 1 : 0)
    if (version === 9) out.push(10, 0, 10, 0, 0x40)
    out.push(...registers, ...base)
  }
  addBlock([...word(chars.length - 1), ...charBytes])
  if (version <= 7) {
    addBlock(attributes)
  } else {
    addBlock(materials)
    if (colouring === 2) addBlock(colours.flat())
  }
  addBlock([...mapSize, ...mapWords])
  return Uint8Array.from(out)
}
