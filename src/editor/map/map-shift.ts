import { useEffect, useRef } from 'react'
import { resizeCharmap } from '@/c64/charmap'
import type { Charmap } from '@/c64/charmap'

/**
 * Resizes that moved a map's content (cells added or cut at the start).
 * What's placed on the map but kept outside it (tracing paper, char pins,
 * the view) follows the content, also through undo and redo: those swap
 * these same map objects back and forth.
 */
const shifts = new WeakMap<Charmap, { from: Charmap; dx: number; dy: number }>()

/** Resize with the old top-left cell landing at `at` (default 0, 0). */
export function resizeMap(
  map: Charmap,
  width: number,
  height: number,
  at = { x: 0, y: 0 },
): Charmap {
  const next = resizeCharmap(map, width, height, { at })
  if (at.x !== 0 || at.y !== 0) {
    shifts.set(next, { from: map, dx: at.x, dy: at.y })
  }
  return next
}

/** How far the content moved, in cells, going from `prev` to `next`. */
export function shiftBetween(
  prev: Charmap,
  next: Charmap,
): { dx: number; dy: number } | null {
  const forward = shifts.get(next)
  if (forward?.from === prev) return { dx: forward.dx, dy: forward.dy }
  const back = shifts.get(prev)
  if (back?.from === next) return { dx: 0 - back.dx, dy: 0 - back.dy }
  return null
}

/** Calls `onShift` when the shown map's content moves (resize, undo, redo). */
export function useMapShift(
  map: Charmap,
  onShift: (shift: { dx: number; dy: number }, from: Charmap) => void,
) {
  const last = useRef(map)
  const handler = useRef(onShift)
  handler.current = onShift
  useEffect(() => {
    const prev = last.current
    last.current = map
    if (prev === map) return
    const shift = shiftBetween(prev, map)
    if (shift) handler.current(shift, prev)
  }, [map])
}

/**
 * Where the old top-left cell lands when a `from`-sized map becomes `to`
 * with its content kept at `anchor` (0-8, top left to bottom right).
 */
export function anchorOffset(
  anchor: number,
  from: { width: number; height: number },
  to: { width: number; height: number },
): { x: number; y: number } {
  const ax = anchor % 3
  const ay = Math.floor(anchor / 3)
  return {
    // + 0: no -0 when nothing moves.
    x: Math.floor(((to.width - from.width) * ax) / 2) + 0,
    y: Math.floor(((to.height - from.height) * ay) / 2) + 0,
  }
}
