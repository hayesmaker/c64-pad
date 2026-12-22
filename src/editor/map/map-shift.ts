import { useEffect, useRef } from 'react'
import { dropRows, insertRows, resizeCharmap } from '@/c64/charmap'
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

/**
 * Row drops and inserts, kept like `shifts` so pins can follow through undo
 * and redo.
 */
const drops = new WeakMap<
  Charmap,
  { from: Charmap; y: number; count: number; insert: boolean }
>()

export interface RowDrop {
  y: number
  count: number
  /** The other way: places are made for rows (a drop undone, or an insert). */
  undo: boolean
}

/** Drop rows y..y + count - 1; the rows above move down (see dropRows). */
export function dropMapRows(map: Charmap, y: number, count: number): Charmap {
  const next = dropRows(map, y, count)
  drops.set(next, { from: map, y, count, insert: false })
  return next
}

/** Insert blank rows y..y + count - 1; the rows move up (see insertRows). */
export function insertMapRows(map: Charmap, y: number, count: number): Charmap {
  const next = insertRows(map, y, count)
  drops.set(next, { from: map, y, count, insert: true })
  return next
}

/** The row drop (or insert) going from `prev` to `next`, either way. */
export function rowDropBetween(prev: Charmap, next: Charmap): RowDrop | null {
  const forward = drops.get(next)
  if (forward?.from === prev) return { ...pick(forward), undo: forward.insert }
  const back = drops.get(prev)
  if (back?.from === next) return { ...pick(back), undo: !back.insert }
  return null
}

const pick = ({ y, count }: { y: number; count: number }) => ({ y, count })

/**
 * Calls `onShift` when the shown map's content moves (resize, undo, redo),
 * and `onDrop` when rows are dropped or inserted (or that undone or redone).
 */
export function useMapShift(
  map: Charmap,
  onShift: (shift: { dx: number; dy: number }, from: Charmap) => void,
  onDrop?: (drop: RowDrop) => void,
) {
  const last = useRef(map)
  const handlers = useRef({ onShift, onDrop })
  handlers.current = { onShift, onDrop }
  useEffect(() => {
    const prev = last.current
    last.current = map
    if (prev === map) return
    const shift = shiftBetween(prev, map)
    if (shift) handlers.current.onShift(shift, prev)
    const drop = rowDropBetween(prev, map)
    if (drop) handlers.current.onDrop?.(drop)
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
