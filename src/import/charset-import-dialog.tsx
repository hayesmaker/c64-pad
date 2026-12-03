import { useMemo, useRef, useState } from 'react'
import { Capacitor } from '@capacitor/core'
import { addAsset } from '@/c64/project'
import { COLOR_NAMES } from '@/c64/palette'
import { renderCharmap, renderCharsetSheet } from '@/c64/render'
import { SCREEN_HEIGHT, SCREEN_WIDTH } from '@/c64/charmap'
import { IndexedCanvas } from '@/components/c64/indexed-canvas'
import { PaletteScope } from '@/components/c64/palette-context'
import { CheckLine, Note, ReportSection } from '@/components/report'
import { Button } from '@/components/ui/button'
import {
  Dialog,
  DialogContent,
  DialogDescription,
  DialogFooter,
  DialogHeader,
  DialogTitle,
} from '@/components/ui/dialog'
import { uniqueName } from './aseprite/convert'
import { ImportFileError, shownChars } from './charset-import'
import type { Charset } from '@/c64/charset'
import type { Project } from '@/c64/project'
import type { CharsetImport } from './charset-import'

/** A file read for import: what it becomes, or why it can't be read. */
export interface ReadFile {
  /** Shown under the title, after the file name. */
  description?: string
  plan: CharsetImport
}

type Picked =
  | { fileName: string; read: ReadFile; error?: undefined }
  | { fileName: string; read?: undefined; error: string }

/**
 * Importing a file as a charset and screen map: `pick()` opens the file
 * picker (call it in a tap), then the import dialog. Render `element`
 * somewhere on the page. `read` throws an ImportFileError when the file
 * can't be used.
 */
export function useCharsetFileImport({
  id,
  title,
  accept,
  baseName,
  read,
  project,
  onImport,
}: {
  /** Marks the file input (`data-import`). */
  id: string
  title: string
  /** File extensions, e.g. '.kla,.koa'. */
  accept: string
  /** The name for the new assets, from the file name. */
  baseName: (fileName: string) => string
  read: (bytes: Uint8Array) => ReadFile
  project: Project
  onImport: (change: (p: Project) => Project) => void
}) {
  const input = useRef<HTMLInputElement>(null)
  const [file, setFile] = useState<Picked | null>(null)

  const open = async (picked: File) => {
    const fileName = picked.name
    try {
      setFile({
        fileName,
        read: read(new Uint8Array(await picked.arrayBuffer())),
      })
    } catch (e) {
      const message =
        e instanceof ImportFileError
          ? e.message
          : `Couldn't read the file (${(e as Error).message})`
      setFile({ fileName, error: message })
    }
  }

  const close = () => setFile(null)
  const element = (
    <>
      <input
        ref={input}
        type="file"
        data-import={id}
        // Android's picker has no MIME types for these: accept anything there.
        accept={Capacitor.isNativePlatform() ? undefined : accept}
        className="hidden"
        onChange={(e) => {
          const picked = e.target.files?.[0]
          e.target.value = ''
          if (picked) void open(picked)
        }}
      />
      {file && (
        <Dialog open onOpenChange={(isOpen) => !isOpen && close()}>
          <DialogContent className="max-h-[92dvh] overflow-y-auto sm:max-w-2xl">
            <DialogHeader>
              <DialogTitle>{title}</DialogTitle>
              <DialogDescription>
                {file.fileName}
                {file.read?.description && ` · ${file.read.description}`}
              </DialogDescription>
            </DialogHeader>
            {file.read ? (
              <ImportBody
                base={baseName(file.fileName)}
                plan={file.read.plan}
                project={project}
                onImport={(change) => {
                  onImport(change)
                  close()
                }}
                onCancel={close}
              />
            ) : (
              <>
                <CheckLine ok={false}>{file.error}</CheckLine>
                <DialogFooter>
                  <Button variant="outline" onClick={close}>
                    Close
                  </Button>
                </DialogFooter>
              </>
            )}
          </DialogContent>
        </Dialog>
      )}
    </>
  )

  return { pick: () => input.current?.click(), element }
}

/**
 * What the file holds, a preview, and what it adds: a new charset and a
 * screen map using it. Nothing in the project is replaced.
 */
function ImportBody({
  base,
  plan,
  project,
  onImport,
  onCancel,
}: {
  base: string
  plan: CharsetImport
  project: Project
  onImport: (change: (p: Project) => Project) => void
  onCancel: () => void
}) {
  const [addMap, setAddMap] = useState(true)
  const charsetName = uniqueName(base, project.charsets)
  const mapName = uniqueName(base, project.maps)
  const preview = useMemo(() => {
    if (plan.error) return null
    const { charset, map } = plan.build({ charset: '', map: '' })
    return {
      charset,
      sheet: renderCharsetSheet(charset, 16, shownChars(plan)),
      screen:
        map &&
        renderCharmap(map, charset, {
          x: 0,
          y: 0,
          width: Math.min(map.width, SCREEN_WIDTH),
          height: Math.min(map.height, SCREEN_HEIGHT),
        }),
    }
  }, [plan])

  const runImport = () => {
    if (plan.error) return
    onImport((p) => {
      const { charset, map } = plan.build({
        charset: uniqueName(base, p.charsets),
        map: uniqueName(base, p.maps),
      })
      let next = addAsset(p, 'charsets', charset)
      if (addMap && map) next = addAsset(next, 'maps', map)
      return next
    })
  }

  return (
    <div className="flex flex-col gap-5 text-sm">
      <ReportSection title="File">
        <ul className="flex flex-col gap-1">
          {plan.facts.map((f) => (
            <li key={f}>
              <CheckLine ok>{f}</CheckLine>
            </li>
          ))}
          {plan.error && (
            <li>
              <CheckLine ok={false}>{plan.error}</CheckLine>
            </li>
          )}
        </ul>
        {plan.notes.length > 0 && (
          <ul className="flex flex-col gap-1">
            {plan.notes.map((n) => (
              <li key={n}>
                <Note>{n}</Note>
              </li>
            ))}
          </ul>
        )}
      </ReportSection>

      {preview && (
        <>
          <ReportSection title="Preview">
            <p>{registerLine(preview.charset)}</p>
            <PaletteScope id={project.palette}>
              <IndexedCanvas
                image={preview.sheet}
                label="Preview of the imported charset"
                className="w-full max-w-[384px] rounded-sm border border-rule"
              />
              {preview.screen && (
                <IndexedCanvas
                  image={preview.screen}
                  label="Preview of the map's first screen"
                  className="w-full max-w-[480px] rounded-sm border border-rule"
                />
              )}
            </PaletteScope>
          </ReportSection>

          <ReportSection title="Adds to the project">
            <CheckLine ok>
              Charset “{charsetName}” ({plan.chars} chars)
            </CheckLine>
            {plan.map && (
              <label className="flex items-center gap-2.5">
                <input
                  type="checkbox"
                  className="size-5 accent-primary"
                  checked={addMap}
                  onChange={(e) => setAddMap(e.target.checked)}
                />
                Screen map “{mapName}” ({plan.map.width}×{plan.map.height})
                using it
              </label>
            )}
            <p className="text-xs text-muted-foreground">
              Existing charsets and maps are not changed.
            </p>
          </ReportSection>
        </>
      )}

      <DialogFooter>
        <Button variant="outline" onClick={onCancel}>
          Cancel
        </Button>
        <Button disabled={!!plan.error} onClick={runImport}>
          Import
        </Button>
      </DialogFooter>
    </div>
  )
}

/** The colour registers the charset's mode uses, in words. */
function registerLine(cs: Charset) {
  const name = (c: number) => COLOR_NAMES[c]
  switch (cs.mode) {
    case 'multicolor':
      return `Background ${name(cs.background)}, MC1 ${name(cs.multicolor1)}, MC2 ${name(cs.multicolor2)}.`
    case 'ecm':
      return `Backgrounds ${[cs.background, ...cs.ecmBackgrounds].map(name).join(', ')}.`
    default:
      return `Background ${name(cs.background)}.`
  }
}
