import { useMemo, useState } from 'react'
import { copySprites, withOverlayPartners } from '@/c64/copy-sprites'
import { addAsset } from '@/c64/project'
import { createSpriteSet, findSprite, frameSprites } from '@/c64/sprite-set'
import { overFreeLimit } from '@/components/pro'
import { showToast } from '@/components/toast'
import { Button } from '@/components/ui/button'
import {
  Dialog,
  DialogContent,
  DialogDescription,
  DialogFooter,
  DialogHeader,
  DialogTitle,
} from '@/components/ui/dialog'
import {
  Select,
  SelectContent,
  SelectItem,
  SelectTrigger,
  SelectValue,
} from '@/components/ui/select'
import { Field } from '@/components/worksheet/field'
import { cn } from '@/lib/utils'
import { changeAsset } from '../asset-history'
import { nextName } from '../project/asset-dialogs'
import { Thumb } from './sprite-strip'
import type { Project } from '@/c64/project'
import type { SpriteSet } from '@/c64/sprite-set'
import type { ProjectSession } from '@/storage/session'

const NEW_SET = 'new'

/**
 * Copy sprites and animations of `set` to another set of the project. The
 * dialog shows them as they'll look there. Undo is in the other set.
 */
export function CopySpritesDialog({
  session,
  project,
  set,
  initialId,
  onCopied,
  onClose,
}: {
  session: ProjectSession
  project: Project
  set: SpriteSet
  /** The sprite to start with (an overlay pair's base). */
  initialId: string
  /** The set copied to, and the first copy in it. */
  onCopied: (setId: string, spriteId: string) => void
  onClose: () => void
}) {
  const others = project.spriteSets.filter((s) => s.id !== set.id)
  const [targetId, setTargetId] = useState(others.at(0)?.id ?? NEW_SET)
  const [picked, setPicked] = useState<ReadonlySet<string>>(
    new Set([initialId]),
  )
  const [animations, setAnimations] = useState<ReadonlySet<string>>(new Set())

  /** A new set takes this one's multicolours, so everything fits. */
  const newSet = useMemo(
    () =>
      createSpriteSet({
        name: nextName('Sprites', project.spriteSets),
        multicolor1: set.multicolor1,
        multicolor2: set.multicolor2,
        sprites: [],
      }),
    [project.spriteSets, set.multicolor1, set.multicolor2],
  )
  const target = others.find((s) => s.id === targetId) ?? newSet

  const choices = frameSprites(set)
  /** Ticked animations need their frames: those can't be left out. */
  const needed = new Set(
    withOverlayPartners(
      set,
      set.animations
        .filter((a) => animations.has(a.id))
        .flatMap((a) => a.frames),
    ).map((s) => s.id),
  )
  const ids = choices
    .map((s) => s.id)
    .filter((id) => picked.has(id) || needed.has(id))
  const result = copySprites(set, target, ids, [...animations])
  const count = result.added.length

  /** Every choice as the target would show it. */
  const looks = useMemo(
    () =>
      copySprites(
        set,
        { ...target, sprites: [] },
        choices.map((s) => s.id),
      ),
    // `choices` follows `set`
    // eslint-disable-next-line react-hooks/exhaustive-deps
    [set, target],
  )
  const looksOf = new Map(
    frameSprites(looks.set).map((s, i) => [choices[i].id, s]),
  )

  const toggle = (
    from: ReadonlySet<string>,
    id: string,
    save: (next: ReadonlySet<string>) => void,
  ) => {
    const next = new Set(from)
    if (!next.delete(id)) next.add(id)
    save(next)
  }

  const copy = () => {
    if (target === newSet) {
      if (overFreeLimit(project.spriteSets.length, 'sprite sets')) return
      session.update((p) => addAsset(p, 'spriteSets', result.set))
    } else {
      changeAsset(session, 'spriteSets', target.id, () => result.set)
    }
    showToast(
      `Copied ${count} ${count === 1 ? 'sprite' : 'sprites'} to ${target.name}`,
    )
    onCopied(target.id, result.added[0])
    onClose()
  }

  return (
    <Dialog open onOpenChange={(open) => !open && onClose()}>
      <DialogContent
        className="max-h-[90dvh] overflow-auto sm:max-w-[600px]"
        onOpenAutoFocus={(e) => e.preventDefault()}
      >
        <DialogHeader>
          <DialogTitle>Copy to another set</DialogTitle>
          <DialogDescription>
            Tap the sprites to copy from {set.name}. Overlays go with their
            sprite.
          </DialogDescription>
        </DialogHeader>

        <Field label="Copy to">
          <Select
            value={target === newSet ? NEW_SET : target.id}
            onValueChange={setTargetId}
          >
            <SelectTrigger className="w-full" aria-label="Copy to">
              <SelectValue />
            </SelectTrigger>
            <SelectContent>
              {others.map((s) => (
                <SelectItem key={s.id} value={s.id}>
                  {s.name}
                </SelectItem>
              ))}
              <SelectItem value={NEW_SET}>
                New sprite set ({newSet.name})
              </SelectItem>
            </SelectContent>
          </Select>
        </Field>

        <div className="flex flex-col gap-1.5">
          <div className="flex items-center gap-2">
            <span className="flex-1 text-xs text-muted-foreground">
              Sprites, as they'll look in {target.name}
            </span>
            <Button
              variant="outline"
              size="sm"
              onClick={() => setPicked(new Set(choices.map((s) => s.id)))}
            >
              All
            </Button>
            <Button
              variant="outline"
              size="sm"
              onClick={() => {
                setPicked(new Set())
                setAnimations(new Set())
              }}
            >
              None
            </Button>
          </div>
          <ul className="flex max-h-[40dvh] flex-wrap gap-1.5 overflow-y-auto p-[3px]">
            {choices.map((sprite) => {
              const i = set.sprites.indexOf(sprite)
              const on = ids.includes(sprite.id)
              return (
                <li key={sprite.id}>
                  <button
                    type="button"
                    aria-label={`Sprite ${i}, ${sprite.name}`}
                    aria-pressed={on}
                    disabled={needed.has(sprite.id)}
                    onClick={() => toggle(picked, sprite.id, setPicked)}
                    className={cn(
                      'relative flex h-12 w-16 items-center justify-center rounded-lg border bg-c64-screen',
                      on
                        ? 'border-primary ring-2 ring-primary'
                        : 'border-rule opacity-60',
                    )}
                  >
                    <Thumb set={looks.set} sprite={looksOf.get(sprite.id)!} />
                    <span className="absolute bottom-0 left-1 font-mono text-[10px] text-white">
                      {i}
                    </span>
                    {sprite.overlayId && (
                      <span className="absolute top-0 right-1 font-mono text-[9px] text-white">
                        +
                        {set.sprites.indexOf(
                          findSprite(set, sprite.overlayId)!,
                        )}
                      </span>
                    )}
                  </button>
                </li>
              )
            })}
          </ul>
        </div>

        {set.animations.length > 0 && (
          <fieldset className="flex flex-col gap-1">
            <legend className="mb-1 text-xs text-muted-foreground">
              Animations (with all their frames)
            </legend>
            {set.animations.map((a) => (
              <label key={a.id} className="flex items-center gap-2 text-sm">
                <input
                  type="checkbox"
                  className="size-4 accent-primary"
                  checked={animations.has(a.id)}
                  onChange={() => toggle(animations, a.id, setAnimations)}
                />
                {a.name}
              </label>
            ))}
          </fieldset>
        )}

        {result.recoloured.length > 0 && (
          <p role="status" className="text-sm text-destructive">
            {target.name} has other multicolours, so{' '}
            {result.recoloured.length === 1
              ? `“${result.recoloured[0].name}” changes`
              : `${result.recoloured.length} sprites change`}{' '}
            colour there. A new sprite set keeps them as they are.
          </p>
        )}

        <DialogFooter>
          <Button variant="outline" onClick={onClose}>
            Cancel
          </Button>
          <Button disabled={count === 0} onClick={copy}>
            Copy{count > 0 && ` ${count} ${count === 1 ? 'sprite' : 'sprites'}`}
          </Button>
        </DialogFooter>
      </DialogContent>
    </Dialog>
  )
}
