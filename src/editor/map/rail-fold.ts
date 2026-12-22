import type { MapTool } from './use-map-strokes'

/** Rail buttons that can fold into the "More tools" menu. */
export type Foldable =
  'attributes' | 'grid' | 'pin' | 'blank' | 'pan' | 'sprite'

/** What folds first when the rail is too tall for the screen. */
const FOLD_ORDER: ReadonlyArray<Foldable> = [
  'attributes',
  'grid',
  'pin',
  'blank',
  'pan',
  'sprite',
]

/** A tool button and the gap after it, and the line before the toggles. */
const BUTTON = 44
const GAP = 4
const LINE = 13

/**
 * The buttons to fold so the rail fits in `height` px (its header space
 * taken off). Small screens always fold them all.
 */
export function foldRail(
  tools: ReadonlyArray<MapTool>,
  height: number,
  compact: boolean,
): Set<Foldable> {
  if (compact) return new Set(FOLD_ORDER)
  const folded = new Set<Foldable>()
  // The tools, the blank char, grid, attributes and zoom.
  const all = tools.length + 4
  const needs = () => {
    const more = folded.size > 0 ? 1 : 0
    const line = folded.has('grid') && folded.has('attributes') ? 0 : LINE
    return (all - folded.size + more) * BUTTON - GAP + line
  }
  // 0: not measured yet.
  if (height <= 0) return folded
  for (const next of FOLD_ORDER) {
    if (needs() <= height) break
    folded.add(next)
  }
  return folded
}
