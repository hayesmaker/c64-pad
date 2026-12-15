/**
 * What the ".bin imports" KickAss exports save: the program and every .bin
 * it imports (the app puts them in one .zip, the Amiga in one drawer).
 */
import {
  exportCharAttributes,
  exportCharColors,
  exportCharScreenColors,
  exportCharsetBin,
  exportMapAttributes,
  exportMapBin,
  exportMapColors,
  exportMapHigh,
  exportMapScreenRam,
  hasAttributes,
  wideTiles,
} from './chars'
import type { Charmap } from '@/c64/charmap'
import type { Charset } from '@/c64/charset'

export const CHARS_EXTENSION = '-chars.bin'
/** A map's tile numbers when its charset has more than 256 tiles. */
export const MAP_LO = '-map-lo.bin'
export const MAP_HI = '-map-hi.bin'

/** A .bin the KickAss ".bin imports" source imports, by its table. */
export interface BinFile {
  table: string
  name: string
  data: () => Uint8Array
}

/** A charset's .bins, as the KickAss tab imports them. */
export function charsetBins(
  charset: Charset,
  fileName: string,
): Array<BinFile> {
  const file = (ext: string) => `${fileName}${ext}`
  const bins: Array<BinFile> = [
    {
      table: 'chars',
      name: file(CHARS_EXTENSION),
      data: () => exportCharsetBin(charset),
    },
    {
      table: 'colours',
      name: file('-colours.bin'),
      data: () => exportCharColors(charset),
    },
  ]
  if (charset.mode === 'bitmap')
    bins.push({
      table: 'screen',
      name: file('-screen.bin'),
      data: () => exportCharScreenColors(charset),
    })
  if (hasAttributes(charset))
    bins.push({
      table: 'attributes',
      name: file('-attributes.bin'),
      data: () => exportCharAttributes(charset),
    })
  return bins
}

/** A map's .bins, as the KickAss tab imports them. */
export function mapBins(
  map: Charmap,
  charset: Charset,
  fileName: string,
  {
    colours,
    attributes,
    charsetFile,
  }: {
    colours: boolean
    attributes: boolean
    /** The charset's file name, to bring its chars along. */
    charsetFile?: string
  },
): Array<BinFile> {
  const wide = wideTiles(charset)
  const bitmap = charset.mode === 'bitmap'
  const file = (ext: string) => `${fileName}${ext}`
  const bins: Array<BinFile> = [
    {
      table: 'map',
      name: file(wide ? MAP_LO : '-map.bin'),
      data: () => exportMapBin(map),
    },
  ]
  if (wide)
    bins.push({
      table: 'mapHigh',
      name: file(MAP_HI),
      data: () => exportMapHigh(map),
    })
  if (colours) {
    bins.push({
      table: 'colours',
      name: file('-colours.bin'),
      data: () => exportMapColors(map, charset),
    })
    if (bitmap)
      bins.push({
        table: 'screen',
        name: file('-screen.bin'),
        data: () => exportMapScreenRam(map, charset),
      })
  }
  if (attributes)
    bins.push({
      table: 'attributes',
      name: file('-attributes.bin'),
      data: () => exportMapAttributes(map, charset),
    })
  if (charsetFile !== undefined)
    bins.push({
      table: 'charsetChars',
      name: `${charsetFile}${CHARS_EXTENSION}`,
      data: () => exportCharsetBin(charset),
    })
  return bins
}

/** The table names the bins programs take, with their file names. */
export const binNames = (bins: ReadonlyArray<BinFile>) =>
  Object.fromEntries(bins.map((b) => [b.table, b.name]))

/** The files to save: the program first, then its .bins. */
export function kickAssBundle(
  fileName: string,
  asm: string,
  bins: ReadonlyArray<BinFile>,
): Array<{ name: string; data: string | Uint8Array }> {
  return [
    { name: `${fileName}.asm`, data: asm },
    ...bins.map((b) => ({ name: b.name, data: b.data() })),
  ]
}
