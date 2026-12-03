import type { Charmap } from '@/c64/charmap'
import type { Charset, CharsetMode } from '@/c64/charset'

/** A file that can't be read, with a message for the user. */
export class ImportFileError extends Error {}

/**
 * What a file (CharPad project, Koala picture…) becomes: a charset and maybe
 * a screen map, before they get names and ids.
 */
export interface CharsetImport {
  /** Why it can't be imported (nothing can be built then). */
  error?: string
  /** What the file holds, one ✓ line each. */
  facts: Array<string>
  /** Changes on the way in, worth knowing. */
  notes: Array<string>
  mode: CharsetMode
  /** Chars that come in (at most 256; 1024 in a bitmap charset). */
  chars: number
  /** The map's size, or null when there's none. */
  map: { width: number; height: number } | null
  build: (names: { charset: string; map: string }) => {
    charset: Charset
    map: Charmap | null
  }
}

/** A CharsetImport that can't be built, saying why. */
export function failedImport(
  plan: Omit<CharsetImport, 'build' | 'error'>,
  error: string,
): CharsetImport {
  return {
    ...plan,
    error,
    build: () => {
      throw new Error(error)
    },
  }
}

/** Usable chars in the charset's mode, for the preview. */
export function shownChars(plan: CharsetImport): number {
  return plan.mode === 'ecm' ? Math.min(plan.chars, 64) : plan.chars
}
