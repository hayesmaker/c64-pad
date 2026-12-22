import { useState } from 'react'
import { Trash2, X } from 'lucide-react'
import { mapSprites, placedSprite } from '@/c64/map-sprites'
import { NO_OFFSET } from '@/c64/project'
import { frameSprites } from '@/c64/sprite-set'
import { Note } from '@/components/report'
import { Field } from '@/components/worksheet/field'
import { Button } from '@/components/ui/button'
import {
  Select,
  SelectContent,
  SelectItem,
  SelectTrigger,
  SelectValue,
} from '@/components/ui/select'
import { cn } from '@/lib/utils'
import { Stepper } from '../stepper'
import { Thumb } from '../sprite/sprite-strip'
import type { Charmap } from '@/c64/charmap'
import type { MapSprite } from '@/c64/map-sprites'
import type { Project, SpriteOffset } from '@/c64/project'
import type { SpriteChoice } from './use-map-sprites'

/** The sprites to place on the map, a set at a time. */
export function SpritePicker({
  project,
  map,
  choice,
  onChoose,
  onOffset,
  showAlways,
  onShowAlways,
}: {
  project: Project
  map: Charmap
  /** Null: the project has no sprites. */
  choice: SpriteChoice | null
  onChoose: (choice: SpriteChoice) => void
  /** Change the project's offset for placed sprites. */
  onOffset: (offset: SpriteOffset) => void
  /** Show placed sprites with the other tools too. */
  showAlways: boolean
  onShowAlways: (show: boolean) => void
}) {
  // Looking through another set doesn't change the sprite being placed.
  const [browsing, setBrowsing] = useState<string | null>(null)
  const set =
    project.spriteSets.find((s) => s.id === browsing) ??
    project.spriteSets.find((s) => s.id === choice?.setId) ??
    project.spriteSets.at(0)
  const placed = mapSprites(map)
  const offset = project.spriteOffset ?? NO_OFFSET
  const missing = placed.filter((s) => !placedSprite(project, s)).length
  return (
    <>
      {set ? (
        <>
          <Field label="Sprite set">
            <Select value={set.id} onValueChange={setBrowsing}>
              <SelectTrigger className="w-full" aria-label="Sprite set">
                <SelectValue />
              </SelectTrigger>
              <SelectContent>
                {project.spriteSets.map((s) => (
                  <SelectItem key={s.id} value={s.id}>
                    {s.name}
                  </SelectItem>
                ))}
              </SelectContent>
            </Select>
          </Field>
          <div className="flex flex-col gap-1">
            <span className="text-xs text-muted-foreground">
              Sprites · tap one, then the map
            </span>
            <div
              role="group"
              aria-label="Sprites to place"
              className="grid grid-cols-4 gap-1"
            >
              {frameSprites(set).map((sprite) => {
                const chosen =
                  choice?.setId === set.id && choice.spriteId === sprite.id
                return (
                  <button
                    key={sprite.id}
                    type="button"
                    aria-pressed={chosen}
                    aria-label={`Place ${sprite.name}`}
                    title={sprite.name}
                    onClick={() =>
                      onChoose({ setId: set.id, spriteId: sprite.id })
                    }
                    className={cn(
                      'flex min-w-0 flex-col items-center gap-0.5 rounded-lg border p-1',
                      chosen
                        ? 'border-primary bg-accent ring-1 ring-primary ring-inset'
                        : 'border-rule-soft hover:bg-muted',
                    )}
                  >
                    <Thumb set={set} sprite={sprite} />
                    <span className="w-full truncate text-center text-[10px] text-muted-foreground">
                      {sprite.name}
                    </span>
                  </button>
                )
              })}
            </div>
          </div>
        </>
      ) : (
        <Note>This project has no sprites yet: draw one first.</Note>
      )}
      <p className="text-xs text-muted-foreground">
        {placed.length === 0
          ? 'No sprites on this map yet.'
          : `${placed.length} on this map. Tap one to select it, drag to move it.`}
      </p>
      {missing > 0 && (
        <Note>
          {missing} placed sprite{missing === 1 ? ' was' : 's were'} deleted
          from the project: shown as a crossed box.
        </Note>
      )}
      <div
        className="flex flex-col gap-1"
        title="Moves the picture of every placed sprite, on all the project's maps, to line them up as your game does. Their x, y stay the same. 0, 0: feet on the row under them."
      >
        <span className="text-xs text-muted-foreground">
          Sprite offset (px) · all maps
        </span>
        <div className="grid grid-cols-[auto_1fr_auto_1fr] items-center gap-1.5">
          <span className="text-[11px] text-muted-foreground">x</span>
          <Stepper
            label="Sprite offset x"
            value={offset.x}
            onChange={(x) => onOffset({ ...offset, x })}
          />
          <span className="text-[11px] text-muted-foreground">y</span>
          <Stepper
            label="Sprite offset y"
            value={offset.y}
            onChange={(y) => onOffset({ ...offset, y })}
          />
        </div>
      </div>
      <label className="flex items-center gap-2 text-xs">
        <input
          type="checkbox"
          className="size-4 accent-primary"
          checked={showAlways}
          onChange={(e) => onShowAlways(e.target.checked)}
        />
        Show with the other tools too
      </label>
    </>
  )
}

/** The selected placed sprite: what, where, and Remove. */
export function PlacedSpriteActions({
  project,
  placed,
  onRemove,
  onDeselect,
}: {
  project: Project
  placed: MapSprite
  onRemove: () => void
  onDeselect: () => void
}) {
  const name = placedSprite(project, placed)?.sprite.name ?? 'Deleted sprite'
  return (
    <div
      role="toolbar"
      aria-label="Placed sprite"
      className="absolute bottom-2 left-2 flex max-w-[calc(100%-1rem)] animate-in items-center gap-1.5 rounded-lg border border-rule bg-paper/95 p-1 pl-2.5 shadow-[0_4px_16px_var(--shadow)] duration-150 fade-in slide-in-from-bottom-1"
    >
      <span className="max-w-40 truncate text-xs">{name}</span>
      <span className="font-mono text-[11px] whitespace-nowrap text-muted-foreground">
        x {placed.x}, y {placed.y}
      </span>
      <Button size="sm" variant="outline" onClick={onRemove}>
        <Trash2 aria-hidden="true" /> Remove
      </Button>
      <Button
        size="icon"
        variant="ghost"
        className="size-8"
        aria-label="Deselect"
        onClick={onDeselect}
      >
        <X aria-hidden="true" />
      </Button>
    </div>
  )
}
