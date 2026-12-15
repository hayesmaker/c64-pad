import { useMemo, useState } from 'react'
import { IS_PRO, RUN_ON_C64 } from '@/edition'
import { proGate, showProDialog } from '@/components/pro'
import { Download, Play } from 'lucide-react'
import { COLOR_NAMES } from '@/c64/palette'
import {
  exportSpritesBin,
  exportSpritesKickAss,
  exportSpritesSpd,
  renderSpriteSheet,
  spritesBinsProgram,
  spritesImport,
} from '@/export/sprites'
import { IndexedCanvas } from '@/components/c64/indexed-canvas'
import { Field } from '@/components/worksheet/field'
import { Button } from '@/components/ui/button'
import { Input } from '@/components/ui/input'
import {
  Dialog,
  DialogContent,
  DialogDescription,
  DialogFooter,
  DialogHeader,
  DialogTitle,
} from '@/components/ui/dialog'
import { indexedImageToPng } from '@/platform/png'
import { usePalette } from '@/components/c64/palette-context'
import { safeFileName, saveFile } from '@/platform/save-file'
import { zipFiles } from '@/platform/zip'
import { AsmCode } from '../asm-code'
import { AsmStyleToggle } from '../chars-export'
import { ImportCode } from '../import-code'
import { Segmented } from '../segmented'
import type { AsmStyle } from '../chars-export'
import type { PadByte, SpriteRange } from '@/export/sprites'
import type { C64Color } from '@/c64/palette'
import type { Project } from '@/c64/project'
import type { SpriteSet } from '@/c64/sprite-set'

type Format = 'bin' | 'asm' | 'spd' | 'png'
type RangeChoice = 'all' | 'current' | 'custom'
type Tab = 'run' | 'export'

/** The tab used last, kept while the app runs. */
let lastTab: Tab = RUN_ON_C64 && IS_PRO ? 'run' : 'export'

const FORMATS: ReadonlyArray<{
  value: Format
  label: string
  about: string
  /** Pro: named in the Free edition's dialog */
  pro?: string
}> = [
  {
    value: 'asm',
    label: 'KickAss',
    pro: 'KickAss export',
    about:
      'A KickAssembler program that shows the sprites (8 at a time): labelled .byte rows with a picture of each row.',
  },
  {
    value: 'bin',
    label: '.bin',
    about:
      'Raw bytes, 64 per sprite, ready for KickAssembler’s .import binary.',
  },
  {
    value: 'spd',
    label: 'SpritePad',
    pro: 'SpritePad export',
    about:
      'SpritePad .spd (version 1, readable by every SpritePad). Whole set.',
  },
  {
    value: 'png',
    label: 'PNG',
    pro: 'PNG export',
    about: 'An image of the sprites for sharing.',
  },
]

/** Run the sprites on the C64, or export them as files. */
export function RunExportSpritesDialog({
  project,
  set,
  currentIndex,
  background,
  runSummary,
  onRun,
  onClose,
}: {
  project: Project
  set: SpriteSet
  currentIndex: number
  /** Editor background: used for PNG/SPD background when not transparent. */
  background: C64Color | null
  /** What Run will show, in a sentence. */
  runSummary: string
  onRun: () => void
  onClose: () => void
}) {
  const [tab, setTabState] = useState<Tab>(RUN_ON_C64 ? lastTab : 'export')
  const setTab = (t: Tab) => {
    lastTab = t
    setTabState(t)
  }
  const last = set.sprites.length - 1
  const [format, setFormat] = useState<Format>(IS_PRO ? 'asm' : 'bin')
  const [asmStyle, setAsmStyle] = useState<AsmStyle>('bins')
  const [rangeChoice, setRangeChoice] = useState<RangeChoice>('all')
  const [from, setFrom] = useState('0')
  const [to, setTo] = useState(String(last))
  const [pad, setPad] = useState<PadByte>('zero')
  const [scale, setScale] = useState(4)
  const palette = usePalette()
  const [columns, setColumns] = useState(Math.min(8, set.sprites.length))
  const [pngBackground, setPngBackground] = useState<'transparent' | 'screen'>(
    'transparent',
  )
  const [error, setError] = useState<string | null>(null)
  const [saving, setSaving] = useState(false)

  const range: SpriteRange | null = useMemo(() => {
    if (rangeChoice === 'all') return { from: 0, to: last }
    if (rangeChoice === 'current')
      return { from: currentIndex, to: currentIndex }
    const f = Number(from)
    const t = Number(to)
    return Number.isInteger(f) &&
      Number.isInteger(t) &&
      f >= 0 &&
      t >= f &&
      t <= last
      ? { from: f, to: t }
      : null
  }, [rangeChoice, from, to, last, currentIndex])

  const screenColor: C64Color = background ?? 6
  const spd = useMemo(
    () => (format === 'spd' ? exportSpritesSpd(set, screenColor) : null),
    [format, set, screenColor],
  )
  const baseName = `${safeFileName(project.name)}-${safeFileName(set.name)}`
  const asm = useMemo(() => {
    if (format !== 'asm' || !range) return null
    const options = {
      range,
      projectName: project.name,
      background: screenColor,
    }
    return asmStyle === 'bins'
      ? spritesBinsProgram(set, `${baseName}.bin`, options)
      : exportSpritesKickAss(set, { ...options, pad })
  }, [format, asmStyle, set, range, pad, project.name, screenColor, baseName])
  const sheet = useMemo(
    () =>
      format === 'png' && range
        ? renderSpriteSheet(set, { range, columns })
        : null,
    [format, set, range, columns],
  )

  const count = range ? range.to - range.from + 1 : 0

  const save = async () => {
    const pro = IS_PRO
      ? undefined
      : FORMATS.find((f) => f.value === format)?.pro
    if (pro) {
      showProDialog(pro)
      return
    }
    setError(null)
    setSaving(true)
    try {
      let saved = false
      if (format === 'spd' && spd) {
        saved = await saveFile(`${baseName}.spd`, spd.bytes)
      } else if (range) {
        if (format === 'bin')
          saved = await saveFile(
            `${baseName}.bin`,
            exportSpritesBin(set, range, pad),
          )
        if (format === 'asm' && asm)
          saved =
            asmStyle === 'bins'
              ? await saveFile(
                  `${baseName}.zip`,
                  zipFiles([
                    { name: `${baseName}.asm`, data: asm },
                    {
                      name: `${baseName}.bin`,
                      data: exportSpritesBin(set, range, pad),
                    },
                  ]),
                  'application/zip',
                )
              : await saveFile(`${baseName}.asm`, asm, 'text/plain')
        if (format === 'png' && sheet) {
          const png = await indexedImageToPng(sheet, {
            scale,
            background: pngBackground === 'screen' ? screenColor : null,
            palette: palette.id,
          })
          saved = await saveFile(`${baseName}.png`, png, 'image/png')
        }
      }
      // Cancelled the Android picker: stay open to try again.
      if (saved) onClose()
    } catch (e) {
      setError((e as Error).message)
    } finally {
      setSaving(false)
    }
  }

  const about =
    format === 'asm' && asmStyle === 'bins'
      ? 'A KickAssembler program that imports the sprites .bin and shows the sprites (8 at a time). Saved as a .zip with the .bin, ready to assemble.'
      : FORMATS.find((f) => f.value === format)?.about

  return (
    <Dialog open onOpenChange={(open) => !open && onClose()}>
      <DialogContent
        className="max-w-[640px] sm:max-w-[640px]"
        onOpenAutoFocus={(e) => e.preventDefault()}
      >
        <DialogHeader>
          <DialogTitle>
            {RUN_ON_C64 ? 'Run & export' : 'Export'} · {set.name}
          </DialogTitle>
          <DialogDescription className="sr-only">
            Run the sprites on the built-in C64, or export them as files.
          </DialogDescription>
        </DialogHeader>

        {RUN_ON_C64 && (
          <Segmented
            label="Run or export"
            value={tab}
            options={[
              { value: 'run', label: 'Run on C64', pro: true },
              { value: 'export', label: 'Export files' },
            ]}
            onChange={setTab}
          />
        )}

        {tab === 'run' && (
          <>
            <div className="flex flex-col gap-2 text-sm">
              <p>{runSummary}</p>
              <p className="text-muted-foreground">
                Runs in c64-ready, the C64 emulator built into C64-Pad. From
                there you can save the .prg to load in VICE or on real hardware.
              </p>
            </div>
            <DialogFooter>
              <Button variant="outline" onClick={onClose}>
                Cancel
              </Button>
              <Button
                onClick={proGate('Run on C64', () => {
                  onClose()
                  onRun()
                })}
              >
                <Play aria-hidden="true" /> Run
              </Button>
            </DialogFooter>
          </>
        )}

        {tab === 'export' && (
          <>
            <p className="text-sm text-muted-foreground">{about}</p>
            <Segmented
              label="Format"
              value={format}
              options={FORMATS.map(({ value, label, pro }) => ({
                value,
                label,
                pro: !!pro,
              }))}
              onChange={setFormat}
            />

            {format !== 'spd' && (
              <div className="flex flex-col gap-2">
                <span className="text-xs text-muted-foreground">Sprites</span>
                <div className="flex items-center gap-3">
                  <div className="w-[300px]">
                    <Segmented
                      label="Sprite range"
                      size="sm"
                      value={rangeChoice}
                      options={[
                        { value: 'all', label: `All (${set.sprites.length})` },
                        {
                          value: 'current',
                          label: `Current (#${currentIndex})`,
                        },
                        { value: 'custom', label: 'Range' },
                      ]}
                      onChange={setRangeChoice}
                    />
                  </div>
                  {rangeChoice === 'custom' && (
                    <div className="flex items-center gap-2 text-sm">
                      <Input
                        aria-label="First sprite"
                        inputMode="numeric"
                        className="w-16"
                        value={from}
                        onChange={(e) => setFrom(e.target.value)}
                      />
                      to
                      <Input
                        aria-label="Last sprite"
                        inputMode="numeric"
                        className="w-16"
                        value={to}
                        onChange={(e) => setTo(e.target.value)}
                      />
                    </div>
                  )}
                </div>
                {!range && (
                  <p className="text-sm text-destructive">
                    Choose sprites between 0 and {last}.
                  </p>
                )}
              </div>
            )}

            {(format === 'bin' || format === 'asm') && (
              <div className="flex flex-col gap-2">
                <span className="text-xs text-muted-foreground">
                  64th byte of each sprite
                </span>
                <div className="w-[300px]">
                  <Segmented
                    label="64th byte"
                    size="sm"
                    value={pad}
                    options={[
                      { value: 'zero', label: 'Zero pad' },
                      { value: 'attributes', label: 'SpritePad attributes' },
                    ]}
                    onChange={setPad}
                  />
                </div>
              </div>
            )}

            {format === 'bin' && range && (
              <ImportCode
                code={() => spritesImport(set, `${baseName}.bin`, { range })}
              />
            )}

            {format === 'asm' && (
              <AsmStyleToggle value={asmStyle} onChange={setAsmStyle} />
            )}

            {format === 'asm' && asm && <AsmCode text={asm} maxLines={40} />}

            {format === 'spd' && spd && (
              <div className="flex flex-col gap-1 text-sm">
                <p>
                  {set.sprites.length} sprites, {set.animations.length}{' '}
                  animation(s). Screen colour {COLOR_NAMES[screenColor]} (the
                  editor background).
                </p>
                {spd.warnings.map((w) => (
                  <p key={w} className="text-destructive">
                    {w}
                  </p>
                ))}
              </div>
            )}

            {format === 'png' && sheet && (
              <div className="flex gap-4">
                <div className="flex flex-col gap-3">
                  <Field label={`Scale: ${scale}×`}>
                    <input
                      type="range"
                      min={1}
                      max={8}
                      value={scale}
                      onChange={(e) => setScale(Number(e.target.value))}
                      className="h-8 w-48 accent-primary"
                    />
                  </Field>
                  <Field label={`Columns: ${columns}`}>
                    <input
                      type="range"
                      min={1}
                      max={Math.max(1, count)}
                      value={columns}
                      onChange={(e) => setColumns(Number(e.target.value))}
                      className="h-8 w-48 accent-primary"
                    />
                  </Field>
                  <div className="w-48">
                    <Segmented
                      label="PNG background"
                      size="sm"
                      value={pngBackground}
                      options={[
                        { value: 'transparent', label: 'Transparent' },
                        { value: 'screen', label: COLOR_NAMES[screenColor] },
                      ]}
                      onChange={setPngBackground}
                    />
                  </div>
                </div>
                <div
                  className="flex max-h-48 min-w-0 flex-1 items-center justify-center overflow-auto rounded-lg border border-rule-soft p-2"
                  style={{
                    background:
                      pngBackground === 'screen'
                        ? palette.hex[screenColor]
                        : 'repeating-conic-gradient(var(--checker-a) 0% 25%, var(--checker-b) 0% 50%) 0 0 / 12px 12px',
                  }}
                >
                  <IndexedCanvas
                    image={sheet}
                    label="PNG preview"
                    style={{
                      width: sheet.width * Math.min(scale, 4),
                      maxWidth: '100%',
                    }}
                  />
                </div>
              </div>
            )}

            {error && <p className="text-sm text-destructive">{error}</p>}

            <DialogFooter>
              <span className="mr-auto self-center font-mono text-xs text-muted-foreground">
                {format === 'spd'
                  ? `${baseName}.spd · ${spd?.bytes.length ?? 0} bytes`
                  : format === 'asm' && asmStyle === 'bins'
                    ? `${baseName}.zip · .asm + .bin · ${count} sprite(s)`
                    : `${baseName}.${format} · ${count} sprite(s)${format === 'bin' ? ` · ${count * 64} bytes` : ''}`}
              </span>
              <Button variant="outline" onClick={onClose}>
                Cancel
              </Button>
              <Button
                disabled={saving || (format !== 'spd' && !range)}
                onClick={() => void save()}
              >
                <Download aria-hidden="true" />
                {saving ? 'Saving…' : 'Save'}
              </Button>
            </DialogFooter>
          </>
        )}
      </DialogContent>
    </Dialog>
  )
}
