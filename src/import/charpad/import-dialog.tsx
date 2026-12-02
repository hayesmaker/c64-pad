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
import { uniqueName } from '../aseprite/convert'
import { CharpadError, parseCtm } from './parse'
import {
  DISPLAY_MODE_LABELS,
  convertCtm,
  ctmBaseName,
  shownChars,
} from './convert'
import type { Project } from '@/c64/project'
import type { CtmDoc } from './parse'

/** A picked file: parsed, or why it couldn't be read. */
type CtmFile =
  | { fileName: string; doc: CtmDoc; error?: undefined }
  | { fileName: string; doc?: undefined; error: string }

/**
 * Importing a CharPad project: `pick()` opens the file picker (call it in a
 * tap), then the import dialog. Render `element` somewhere on the page.
 */
export function useCharpadImport({
  project,
  onImport,
}: {
  project: Project
  onImport: (change: (p: Project) => Project) => void
}) {
  const input = useRef<HTMLInputElement>(null)
  const [file, setFile] = useState<CtmFile | null>(null)

  const open = async (picked: File) => {
    const fileName = picked.name
    try {
      const doc = parseCtm(new Uint8Array(await picked.arrayBuffer()))
      setFile({ fileName, doc })
    } catch (e) {
      const message =
        e instanceof CharpadError
          ? e.message
          : `Couldn't read the file (${(e as Error).message})`
      setFile({ fileName, error: message })
    }
  }

  const element = (
    <>
      <input
        ref={input}
        type="file"
        data-import="charpad"
        // Android's picker has no MIME type for .ctm: accept anything there.
        accept={Capacitor.isNativePlatform() ? undefined : '.ctm'}
        className="hidden"
        onChange={(e) => {
          const picked = e.target.files?.[0]
          e.target.value = ''
          if (picked) void open(picked)
        }}
      />
      {file && (
        <ImportCharpadDialog
          file={file}
          project={project}
          onOpenChange={(isOpen) => !isOpen && setFile(null)}
          onImport={onImport}
        />
      )}
    </>
  )

  return { pick: () => input.current?.click(), element }
}

/**
 * Import a CharPad project (.ctm) as a new charset and a screen map using
 * it, in the file's display mode and colours. Nothing in the project is
 * replaced.
 */
function ImportCharpadDialog({
  file,
  project,
  onImport,
  onOpenChange,
}: {
  file: CtmFile
  project: Project
  onImport: (change: (p: Project) => Project) => void
  onOpenChange: (open: boolean) => void
}) {
  return (
    <Dialog open onOpenChange={onOpenChange}>
      <DialogContent className="max-h-[92dvh] overflow-y-auto sm:max-w-2xl">
        <DialogHeader>
          <DialogTitle>Import CharPad project</DialogTitle>
          <DialogDescription>
            {file.fileName}
            {file.doc && ` · CharPad file version ${file.doc.version}`}
          </DialogDescription>
        </DialogHeader>
        {file.doc ? (
          <ImportBody
            fileName={file.fileName}
            doc={file.doc}
            project={project}
            onImport={(change) => {
              onImport(change)
              onOpenChange(false)
            }}
            onCancel={() => onOpenChange(false)}
          />
        ) : (
          <>
            <CheckLine ok={false}>{file.error}</CheckLine>
            <DialogFooter>
              <Button variant="outline" onClick={() => onOpenChange(false)}>
                Close
              </Button>
            </DialogFooter>
          </>
        )}
      </DialogContent>
    </Dialog>
  )
}

function ImportBody({
  fileName,
  doc,
  project,
  onImport,
  onCancel,
}: {
  fileName: string
  doc: CtmDoc
  project: Project
  onImport: (change: (p: Project) => Project) => void
  onCancel: () => void
}) {
  const [addMap, setAddMap] = useState(true)
  const result = useMemo(() => convertCtm(doc), [doc])
  const base = ctmBaseName(fileName)
  const charsetName = uniqueName(base, project.charsets)
  const mapName = uniqueName(base, project.maps)
  const preview = useMemo(() => {
    if (result.error) return null
    const { charset, map } = result.build({ charset: '', map: '' })
    return {
      charset,
      sheet: renderCharsetSheet(charset, 16, shownChars(result)),
      screen:
        map &&
        renderCharmap(map, charset, {
          x: 0,
          y: 0,
          width: Math.min(map.width, SCREEN_WIDTH),
          height: Math.min(map.height, SCREEN_HEIGHT),
        }),
    }
  }, [result])

  const { width, height } = doc.map
  const registers = preview && registerLine(preview.charset)

  const runImport = () => {
    if (result.error) return
    onImport((p) => {
      const { charset, map } = result.build({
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
          <li>
            <CheckLine ok>{DISPLAY_MODE_LABELS[doc.displayMode]}</CheckLine>
          </li>
          <li>
            <CheckLine ok>
              {doc.charCount} chars, coloured{' '}
              {doc.colouring === 'char' ? 'per char' : 'globally'}
            </CheckLine>
          </li>
          {result.hasMap && (
            <li>
              <CheckLine ok>
                Map of {width}×{height} chars
              </CheckLine>
            </li>
          )}
          {result.error && (
            <li>
              <CheckLine ok={false}>{result.error}</CheckLine>
            </li>
          )}
        </ul>
        {result.notes.length > 0 && (
          <ul className="flex flex-col gap-1">
            {result.notes.map((n) => (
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
            {registers && <p>{registers}</p>}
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
              Charset “{charsetName}” ({result.chars} chars)
            </CheckLine>
            {result.hasMap && (
              <label className="flex items-center gap-2.5">
                <input
                  type="checkbox"
                  className="size-5 accent-primary"
                  checked={addMap}
                  onChange={(e) => setAddMap(e.target.checked)}
                />
                Screen map “{mapName}” ({width}×{height}) using it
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
        <Button disabled={!!result.error} onClick={runImport}>
          Import
        </Button>
      </DialogFooter>
    </div>
  )
}

/** The colour registers the charset's mode uses, in words. */
function registerLine(cs: {
  mode: string
  background: number
  multicolor1: number
  multicolor2: number
  ecmBackgrounds: readonly [number, number, number]
}) {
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
