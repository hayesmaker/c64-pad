import { useMemo, useState } from 'react'
import {
  normalizeAngle,
  rotateSprites,
  rotationCrops,
} from '@/c64/rotate-sprite'
import { SPRITE_HEIGHT } from '@/c64/sprite'
import { SPRITE_RENDER_WIDTH, findSprite, renderSprite } from '@/c64/sprite-set'
import { IndexedCanvas } from '@/components/c64/indexed-canvas'
import { usePalette } from '@/components/c64/palette-context'
import { Button } from '@/components/ui/button'
import {
  Dialog,
  DialogContent,
  DialogDescription,
  DialogFooter,
  DialogHeader,
  DialogTitle,
} from '@/components/ui/dialog'
import { Field } from '@/components/worksheet/field'
import type { C64Color } from '@/c64/palette'
import type { Sprite } from '@/c64/sprite'
import type { SpriteSet } from '@/c64/sprite-set'

const STEPS = [-90, -45, -15, 15, 45, 90]

/**
 * Turn the selected sprite by any angle, seeing the result first. The angle
 * always applies to the drawing as it was, so trying a few loses nothing.
 */
export function RotateDialog({
  set,
  sprite,
  pair,
  background,
  onRotate,
  onClose,
}: {
  set: SpriteSet
  /** The selected sprite: the layer being edited. */
  sprite: Sprite
  /** Both layers, when it's half of an overlay pair. */
  pair: { base: Sprite; overlay: Sprite } | null
  background: C64Color | null
  onRotate: (change: (set: SpriteSet) => SpriteSet) => void
  onClose: () => void
}) {
  const [angle, setAngle] = useState(90)
  const [both, setBoth] = useState(true)
  const targets = pair && both ? [pair.base, pair.overlay] : [sprite]
  const ids = targets.map((s) => s.id)
  const shown = pair?.base ?? sprite
  const turned = useMemo(
    () => rotateSprites(set, ids, angle),
    // eslint-disable-next-line react-hooks/exhaustive-deps
    [set, ids.join(), angle],
  )
  const crops = targets.some((s) => rotationCrops(s, angle))

  return (
    <Dialog open onOpenChange={(open) => !open && onClose()}>
      <DialogContent
        className="max-h-[95dvh] overflow-auto sm:max-w-[460px]"
        onOpenAutoFocus={(e) => e.preventDefault()}
      >
        <DialogHeader>
          <DialogTitle>Rotate sprite</DialogTitle>
          <DialogDescription>
            Turns the drawing clockwise about the middle of the sprite.
          </DialogDescription>
        </DialogHeader>

        <div className="flex justify-center gap-4">
          <Picture
            label="Now"
            set={set}
            sprite={shown}
            background={background}
          />
          <Picture
            label="Rotated"
            set={turned}
            sprite={findSprite(turned, shown.id)!}
            background={background}
          />
        </div>

        <Field label={`Angle: ${angle}°`}>
          <input
            type="range"
            aria-label="Angle"
            min={0}
            max={359}
            value={angle}
            onChange={(e) => setAngle(Number(e.target.value))}
            className="h-10 w-full accent-primary"
          />
        </Field>
        <div className="grid grid-cols-6 gap-1.5">
          {STEPS.map((step) => (
            <Button
              key={step}
              variant="outline"
              size="sm"
              className="px-0 font-mono"
              aria-label={`Turn ${Math.abs(step)}° ${step < 0 ? 'left' : 'right'}`}
              onClick={() => setAngle((a) => normalizeAngle(a + step))}
            >
              {step < 0 ? '−' : '+'}
              {Math.abs(step)}°
            </Button>
          ))}
        </div>

        {pair && (
          <label className="flex items-center gap-2 text-sm">
            <input
              type="checkbox"
              className="size-4 accent-primary"
              checked={both}
              onChange={(e) => setBoth(e.target.checked)}
            />
            Rotate the overlay and its sprite together
          </label>
        )}
        {/* Always there, so the buttons don't move while the slider does. */}
        <p role="status" className="min-h-5 text-sm text-destructive">
          {crops && 'Part of the drawing goes off the edge and is lost.'}
        </p>

        <DialogFooter>
          <Button variant="outline" onClick={onClose}>
            Cancel
          </Button>
          <Button
            disabled={angle === 0}
            onClick={() => {
              onRotate((s) => rotateSprites(s, ids, angle))
              onClose()
            }}
          >
            Rotate
          </Button>
        </DialogFooter>
      </DialogContent>
    </Dialog>
  )
}

function Picture({
  label,
  set,
  sprite,
  background,
}: {
  label: string
  set: SpriteSet
  sprite: Sprite
  background: C64Color | null
}) {
  const palette = usePalette()
  const image = useMemo(
    () => ({
      width: SPRITE_RENDER_WIDTH,
      height: SPRITE_HEIGHT,
      pixels: renderSprite(set, sprite),
    }),
    [set, sprite],
  )
  return (
    <figure className="flex flex-col gap-1">
      <figcaption className="text-xs text-muted-foreground">{label}</figcaption>
      <div
        className="rounded-lg border-[5px] border-c64-border"
        style={{ background: palette.hex[background ?? 6] }}
      >
        <IndexedCanvas
          image={image}
          label={`${label} preview`}
          style={{
            width: SPRITE_RENDER_WIDTH * 7,
            height: SPRITE_HEIGHT * 7,
          }}
        />
      </div>
    </figure>
  )
}
