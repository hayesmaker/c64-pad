import { useEffect, useMemo, useRef, useState } from 'react'
import {
  addMapSprite,
  mapSpriteAt,
  mapSprites,
  moveMapSprite,
  placedSprite,
  removeMapSprite,
  spriteFootprint,
} from '@/c64/map-sprites'
import { newId } from '@/c64/ids'
import { SPRITE_HEIGHT } from '@/c64/sprite'
import {
  SPRITE_RENDER_WIDTH,
  frameSprites,
  renderSprite,
} from '@/c64/sprite-set'
import { usePalette } from '@/components/c64/palette-context'
import type { Charmap } from '@/c64/charmap'
import type { MapSprite } from '@/c64/map-sprites'
import type { Rgb } from '@/c64/palette'
import { NO_OFFSET } from '@/c64/project'
import type { Project, SpriteOffset } from '@/c64/project'
import type { Sprite } from '@/c64/sprite'
import type { SpriteSet } from '@/c64/sprite-set'
import type { MapHistory } from './use-map-strokes'

/** Which sprite the Place sprites tool places. */
export type SpriteChoice = Pick<MapSprite, 'setId' | 'spriteId'>

/** Sprite last chosen per project, kept while the app runs. */
const lastChoice = new Map<string, SpriteChoice>()

/** A placed sprite, ready to draw over the map. */
export interface PlacedImage {
  id: string
  x: number
  y: number
  /** Its size in map pixels, and how far down its cells it starts. */
  width: number
  height: number
  top: number
  /** The project's offset: moves the picture only, not its cells. */
  offset: SpriteOffset
  /** Null: the sprite was deleted. */
  image: HTMLCanvasElement | null
}

/** The sprite (with its overlay) at 24 × 21, transparent around it. */
function spriteImage(set: SpriteSet, sprite: Sprite, rgb: ReadonlyArray<Rgb>) {
  const canvas = document.createElement('canvas')
  canvas.width = SPRITE_RENDER_WIDTH
  canvas.height = SPRITE_HEIGHT
  const ctx = canvas.getContext('2d')
  if (!ctx) return canvas
  const image = ctx.createImageData(canvas.width, canvas.height)
  renderSprite(set, sprite).forEach((c, i) => {
    if (c >= 0) image.data.set([...rgb[c], 255], i * 4)
  })
  ctx.putImageData(image, 0, 0)
  return canvas
}

/**
 * The Place sprites tool: the chosen sprite, the selected placed one, and
 * what a stroke does. A tap on a free cell places the chosen sprite there,
 * a tap on a placed one selects it, and dragging moves either.
 */
export function useMapSprites(
  project: Project,
  map: Charmap,
  history: MapHistory,
) {
  const [choiceState, setChoiceState] = useState<SpriteChoice | null>(
    () => lastChoice.get(project.id) ?? null,
  )
  const valid = choiceState && placedSprite(project, choiceState)
  // Nothing chosen yet, or it was deleted: the first sprite there is.
  const firstSet = project.spriteSets.find((s) => frameSprites(s).length > 0)
  const choice: SpriteChoice | null = valid
    ? choiceState
    : firstSet
      ? { setId: firstSet.id, spriteId: frameSprites(firstSet)[0].id }
      : null

  const [selectedId, setSelectedId] = useState<string | null>(null)
  const selected = mapSprites(map).find((s) => s.id === selectedId) ?? null

  const strokeId = useRef(0)
  const drag = useRef<{
    id: string
    /** From the sprite's top-left cell to the finger. */
    dx: number
    dy: number
    group: string
  } | null>(null)

  const onStrokeStart = (x: number, y: number) => {
    const group = `place-${++strokeId.current}`
    const hit = mapSpriteAt(project, map, x, y)
    if (hit) {
      setSelectedId(hit.id)
      drag.current = { id: hit.id, dx: x - hit.x, dy: y - hit.y, group }
      return
    }
    if (!choice) return
    const id = newId()
    history.change((m) => addMapSprite(m, { id, ...choice, x, y }), group)
    setSelectedId(id)
    drag.current = { id, dx: 0, dy: 0, group }
  }

  const onStrokeMove = (x: number, y: number) => {
    const d = drag.current
    if (!d) return
    history.change((m) => moveMapSprite(m, d.id, x - d.dx, y - d.dy), d.group)
  }

  const stop = () => {
    drag.current = null
  }

  const { rgb } = usePalette()
  const placed = map.sprites
  const { spriteSets, spriteOffset: offset = NO_OFFSET } = project
  const images = useMemo<Array<PlacedImage>>(() => {
    const drawn = new Map<string, HTMLCanvasElement>()
    return (placed ?? []).map((s) => {
      const found = placedSprite({ spriteSets }, s)
      const key = `${s.setId}:${s.spriteId}`
      if (found && !drawn.has(key))
        drawn.set(key, spriteImage(found.set, found.sprite, rgb))
      const { width, height, top } = spriteFootprint(found?.sprite ?? null)
      const { id, x, y } = s
      const image = drawn.get(key) ?? null
      return { id, x, y, width, height, top, offset, image }
    })
  }, [placed, spriteSets, offset, rgb])

  return {
    choice,
    choose: (next: SpriteChoice) => {
      lastChoice.set(project.id, next)
      setChoiceState(next)
      setSelectedId(null)
    },
    selected,
    deselect: () => setSelectedId(null),
    remove: () => {
      if (selected) history.change((m) => removeMapSprite(m, selected.id))
      setSelectedId(null)
    },
    /** Every placed sprite, to draw. */
    images,
    onStrokeStart,
    onStrokeMove,
    stop,
  }
}

/** Delete or Backspace calls `remove` while `on` (not while typing). */
export function useDeleteKey(on: boolean, remove: () => void) {
  const live = useRef(remove)
  live.current = remove
  useEffect(() => {
    if (!on) return
    const onKey = (e: KeyboardEvent) => {
      if (e.key !== 'Delete' && e.key !== 'Backspace') return
      if (
        e.target instanceof HTMLInputElement ||
        e.target instanceof HTMLTextAreaElement
      )
        return
      e.preventDefault()
      live.current()
    }
    window.addEventListener('keydown', onKey)
    return () => window.removeEventListener('keydown', onKey)
  }, [on])
}
