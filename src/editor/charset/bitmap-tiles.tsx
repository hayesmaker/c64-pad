import { ProBadge, proGate } from '@/components/pro'
import {
  CHARSET_SIZE,
  CHAR_BYTES,
  MAX_BITMAP_TILES,
  charsetSize,
  resizeCharset,
} from '@/c64/charset'
import { highestCode } from '@/c64/project'
import { Button } from '@/components/ui/button'
import type { Charmap } from '@/c64/charmap'
import type { Charset } from '@/c64/charset'

/** Tiles added at a time. */
const STEP = 256

/**
 * The fewest tiles the charset can shrink to without losing anything: past
 * the last tile with pixels and the last code a map uses (256 at least).
 */
export function trimmedSize(cs: Charset, maps: ReadonlyArray<Charmap>): number {
  let last = -1
  for (const map of maps) last = Math.max(last, highestCode(map))
  for (let i = charsetSize(cs) - 1; i > last; i--) {
    if (cs.data.subarray(i * CHAR_BYTES, (i + 1) * CHAR_BYTES).some(Boolean)) {
      last = i
      break
    }
  }
  return Math.max(CHARSET_SIZE, last + 1)
}

/**
 * Bitmap charsets: how many tiles there are, with buttons to add 256 more
 * (up to 1024) or drop the empty, unused ones at the end.
 */
export function BitmapTiles({
  charset,
  maps,
  onChange,
}: {
  charset: Charset
  /** Maps using the charset. */
  maps: ReadonlyArray<Charmap>
  onChange: (fn: (cs: Charset) => Charset) => void
}) {
  const size = charsetSize(charset)
  const trimmed = trimmedSize(charset, maps)
  return (
    <div className="flex flex-col gap-[3px]">
      <span className="text-xs text-muted-foreground">
        {size} tiles · up to {MAX_BITMAP_TILES}
      </span>
      <div className="grid grid-cols-2 gap-1.5">
        <Button
          variant="outline"
          size="sm"
          disabled={size >= MAX_BITMAP_TILES}
          onClick={proGate('Bitmap charsets past 256 tiles', () =>
            onChange((cs) =>
              resizeCharset(
                cs,
                Math.min(MAX_BITMAP_TILES, charsetSize(cs) + STEP),
              ),
            ),
          )}
        >
          Add {STEP}
          <ProBadge />
        </Button>
        <Button
          variant="outline"
          size="sm"
          disabled={trimmed >= size}
          title="Remove the empty tiles at the end that no map uses"
          onClick={() =>
            onChange((cs) => resizeCharset(cs, trimmedSize(cs, maps)))
          }
        >
          Trim empty
        </Button>
      </div>
    </div>
  )
}
