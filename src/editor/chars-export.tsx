import { useMemo, useState } from 'react'
import { IS_PRO } from '@/edition'
import { showProDialog } from '@/components/pro'
import { Download } from 'lucide-react'
import { renderCharsetSheet } from '@/c64/render'
import {
  charsetBinsImport,
  charsetBinsProgram,
  exportCharAttributes,
  exportCharColors,
  exportCharScreenColors,
  exportCharpadCtm,
  exportCharsetBin,
  exportKoala,
  exportCharsetKickAss,
  exportMapAttributes,
  exportMapBin,
  exportMapColors,
  exportMapHigh,
  exportMapKickAss,
  exportMapScreenRam,
  hasAttributes,
  mapBinsImport,
  mapBinsProgram,
  renderMapImage,
  wideTiles,
} from '@/export/chars'
import { IndexedCanvas } from '@/components/c64/indexed-canvas'
import { Field } from '@/components/worksheet/field'
import { Button } from '@/components/ui/button'
import { DialogFooter } from '@/components/ui/dialog'
import { indexedImageToPng } from '@/platform/png'
import { usePalette } from '@/components/c64/palette-context'
import { safeFileName, saveFile } from '@/platform/save-file'
import { zipFiles } from '@/platform/zip'
import {
  CHARS_EXTENSION,
  MAP_HI,
  MAP_LO,
  binNames,
  charsetBins,
  kickAssBundle,
  mapBins,
} from '@/export/kickass-bundle'
import type { BinFile } from '@/export/kickass-bundle'
import { AsmCode } from './asm-code'
import { ImportCode } from './import-code'
import { Segmented } from './segmented'
import type { IndexedImage } from '@/c64/render'
import type { Charmap } from '@/c64/charmap'
import type { Charset } from '@/c64/charset'
import type { Project } from '@/c64/project'

/** Largest PNG side we make: big maps are capped at a lower scale. */
const MAX_PNG_SIDE = 8192

interface Output {
  /** File name without the project / asset prefix. */
  extension: string
  data: () => Uint8Array | string | Promise<Uint8Array>
  mime?: string
  size: string
}

/** The Pro formats (named in the Free edition's dialog). */
const CHARSET_PRO: Partial<Record<string, string>> = {
  asm: 'KickAss export',
  png: 'PNG export',
}
const MAP_PRO: Partial<Record<string, string>> = {
  asm: 'KickAss export',
  koala: 'Koala export',
  ctm: 'CharPad export',
  png: 'PNG export',
}

function SaveFooter({
  fileName,
  output,
  pro,
  onClose,
}: {
  fileName: string
  output: Output | null
  /** A Pro format (Free edition): its name, and Save explains instead */
  pro?: string
  onClose: () => void
}) {
  const [saving, setSaving] = useState(false)
  const [error, setError] = useState<string | null>(null)
  return (
    <>
      {error && <p className="text-sm text-destructive">{error}</p>}
      <DialogFooter>
        <span className="mr-auto self-center font-mono text-xs text-muted-foreground">
          {output ? `${fileName}${output.extension} · ${output.size}` : ''}
        </span>
        <Button variant="outline" onClick={onClose}>
          Cancel
        </Button>
        <Button
          disabled={saving || !output}
          onClick={() => {
            if (!output) return
            if (pro) {
              showProDialog(pro)
              return
            }
            setSaving(true)
            setError(null)
            void (async () => {
              try {
                const saved = await saveFile(
                  `${fileName}${output.extension}`,
                  await output.data(),
                  output.mime,
                )
                // Cancelled the Android picker: stay open to try again.
                if (saved) onClose()
              } catch (e) {
                setError((e as Error).message)
              } finally {
                setSaving(false)
              }
            })()
          }}
        >
          <Download aria-hidden="true" />
          {saving ? 'Saving…' : 'Save'}
        </Button>
      </DialogFooter>
    </>
  )
}

function PngOptions({
  image,
  scale,
  maxScale,
  onScale,
}: {
  image: IndexedImage
  scale: number
  maxScale: number
  onScale: (scale: number) => void
}) {
  return (
    <div className="flex gap-4">
      <Field label={`Scale: ${scale}×`}>
        <input
          type="range"
          min={1}
          max={maxScale}
          value={scale}
          onChange={(e) => onScale(Number(e.target.value))}
          className="h-8 w-40 accent-primary"
        />
      </Field>
      <div className="flex max-h-48 min-w-0 flex-1 items-start justify-center overflow-auto rounded-lg border border-rule-soft p-2">
        <IndexedCanvas
          image={image}
          label="PNG preview"
          style={{ width: Math.min(image.width * 2, 400), maxWidth: '100%' }}
        />
      </div>
    </div>
  )
}

const bytes = (n: number) => `${n} bytes`

/** Export tab of the Character Worksheet. */
export function CharsetExportPanel({
  project,
  charset,
  onClose,
}: {
  project: Project
  charset: Charset
  onClose: () => void
}) {
  type Format = 'chars' | 'colours' | 'screen' | 'attributes' | 'asm' | 'png'
  const [format, setFormat] = useState<Format>(IS_PRO ? 'asm' : 'chars')
  const [asmStyle, setAsmStyle] = useState<AsmStyle>('bins')
  const bitmap = charset.mode === 'bitmap'
  const [scale, setScale] = useState(4)
  const palette = usePalette().id
  const sheet = useMemo(() => renderCharsetSheet(charset), [charset])
  const fileName = charsetFileName(project, charset)
  const asm = useMemo(() => {
    if (format !== 'asm') return ''
    if (asmStyle === 'bytes')
      return exportCharsetKickAss(charset, { projectName: project.name })
    return charsetBinsProgram(
      charset,
      binNames(charsetBins(charset, fileName)),
      { projectName: project.name },
    )
  }, [format, asmStyle, charset, project, fileName])
  const charsBin = exportCharsetBin(charset)
  const tables = exportCharColors(charset).length
  const lastTile = tables - 1
  const about: Record<Format, string> = {
    chars: `The charset as the VIC reads it, 8 bytes per char${charset.mode === 'ecm' ? ' (ECM: the 64 shapes)' : ''}. Load it on a $800 boundary.`,
    colours: bitmap
      ? `Colour RAM value (the colour of 11) for each tile 0-${lastTile}: a lookup table for filling $D800.`
      : 'Colour RAM value for each screen code 0-255 (multicolour chars have bit 3 set): a lookup table for filling $D800.',
    screen: `Screen RAM value for each tile 0-${lastTile}: the colour of 01 in the high nibble, of 10 in the low one.`,
    attributes: `Attribute (0-15, 0 = none) for each ${bitmap ? 'tile' : 'screen code'} 0-${lastTile}: a lookup table for game code (solid, ladder, …).`,
    asm:
      asmStyle === 'bytes'
        ? `A KickAssembler program that shows the charset: its register values, chars and colours${hasAttributes(charset) ? ', attributes and attribute names' : ''} as data.`
        : 'A KickAssembler program that imports the .bin files and shows the charset. Saved as a .zip with the .bin files, ready to assemble.',
    png: 'An image of the whole charset, 16 chars per row.',
  }
  const outputs: Record<Format, Output> = {
    chars: {
      extension: CHARS_EXTENSION,
      data: () => charsBin,
      size: bytes(charsBin.length),
    },
    colours: {
      extension: '-colours.bin',
      data: () => exportCharColors(charset),
      size: bytes(tables),
    },
    screen: {
      extension: '-screen.bin',
      data: () => exportCharScreenColors(charset),
      size: bytes(tables),
    },
    attributes: {
      extension: '-attributes.bin',
      data: () => exportCharAttributes(charset),
      size: bytes(tables),
    },
    asm:
      asmStyle === 'bins'
        ? zipOutput(fileName, asm, charsetBins(charset, fileName))
        : {
            extension: '.asm',
            data: () => asm,
            mime: 'text/plain',
            size: `${asm.split('\n').length} lines`,
          },
    png: {
      extension: '.png',
      data: () => indexedImageToPng(sheet, { scale, palette }),
      mime: 'image/png',
      size: `${sheet.width * scale}×${sheet.height * scale} px`,
    },
  }
  return (
    <>
      <p className="text-sm text-muted-foreground">{about[format]}</p>
      <Segmented
        label="Format"
        value={format}
        options={[
          { value: 'asm', label: 'KickAss', pro: true },
          { value: 'chars', label: 'Chars .bin' },
          { value: 'colours', label: 'Colours' },
          ...(bitmap ? [{ value: 'screen' as const, label: 'Screen' }] : []),
          { value: 'attributes', label: 'Attributes' },
          { value: 'png', label: 'PNG', pro: true },
        ]}
        onChange={setFormat}
      />
      {format === 'asm' && (
        <>
          <AsmStyleToggle value={asmStyle} onChange={setAsmStyle} />
          <AsmPreview text={asm} />
        </>
      )}
      {(format === 'chars' ||
        format === 'colours' ||
        format === 'screen' ||
        format === 'attributes') && (
        // Imports this tab's .bin only; the KickAss tab imports them all.
        <ImportCode
          code={() =>
            charsetBinsImport(charset, {
              [format]: `${fileName}${outputs[format].extension}`,
            })
          }
        />
      )}
      {format === 'png' && (
        <PngOptions
          image={sheet}
          scale={scale}
          maxScale={8}
          onScale={setScale}
        />
      )}
      <SaveFooter
        fileName={fileName}
        output={outputs[format]}
        pro={IS_PRO ? undefined : CHARSET_PRO[format]}
        onClose={onClose}
      />
    </>
  )
}

export type AsmStyle = 'bytes' | 'bins'

/** The KickAss program and the .bins it imports, as one .zip. */
function zipOutput(
  fileName: string,
  asm: string,
  bins: ReadonlyArray<BinFile>,
): Output {
  return {
    extension: '.zip',
    data: () => zipFiles(kickAssBundle(fileName, asm, bins)),
    mime: 'application/zip',
    size: `.asm + ${bins.length} .bin file${bins.length === 1 ? '' : 's'}`,
  }
}

const charsetFileName = (project: Project, charset: Charset) =>
  `${safeFileName(project.name)}-${safeFileName(charset.name)}`

/** KickAss tab: the data as .byte rows, or .import binary of the .bins. */
export function AsmStyleToggle({
  value,
  onChange,
}: {
  value: AsmStyle
  onChange: (style: AsmStyle) => void
}) {
  return (
    <div className="w-[260px]">
      <Segmented
        label="KickAss source"
        size="sm"
        value={value}
        options={[
          { value: 'bytes', label: 'Raw bytes' },
          { value: 'bins', label: '.bin imports' },
        ]}
        onChange={onChange}
      />
    </div>
  )
}

function AsmPreview({ text }: { text: string }) {
  return <AsmCode text={text} maxLines={40} />
}

/** Export tab of the Screen Worksheet. */
export function MapExportPanel({
  project,
  map,
  charset,
  start,
  onClose,
}: {
  project: Project
  map: Charmap
  charset: Charset
  /** Bitmap: the screen a Koala picture shows (its top-left cell). */
  start?: { x: number; y: number }
  onClose: () => void
}) {
  type Format =
    | 'map'
    | 'mapHigh'
    | 'colours'
    | 'screen'
    | 'koala'
    | 'attributes'
    | 'asm'
    | 'ctm'
    | 'png'
  const [format, setFormat] = useState<Format>(IS_PRO ? 'asm' : 'map')
  const [asmStyle, setAsmStyle] = useState<AsmStyle>('bins')
  const bitmap = charset.mode === 'bitmap'
  const wide = wideTiles(charset)
  const big = map.width > 40 || map.height > 25
  const [withColours, setWithColours] = useState(true)
  const [withCharset, setWithCharset] = useState(true)
  const [withAttributes, setWithAttributes] = useState(() =>
    hasAttributes(charset),
  )
  const maxScale = Math.max(
    1,
    Math.min(
      4,
      Math.floor(MAX_PNG_SIDE / (8 * Math.max(map.width, map.height))),
    ),
  )
  const [scale, setScale] = useState(Math.min(2, maxScale))
  const palette = usePalette().id
  const image = useMemo(
    () => (format === 'png' ? renderMapImage(map, charset) : null),
    [format, map, charset],
  )
  const fileName = `${safeFileName(project.name)}-${safeFileName(map.name)}`
  // The .bins the KickAss tab's ".bin imports" imports (and the zip holds).
  const bins = useMemo(
    () =>
      mapBins(map, charset, fileName, {
        colours: withColours,
        attributes: withAttributes,
        charsetFile: withCharset
          ? charsetFileName(project, charset)
          : undefined,
      }),
    [map, charset, project, fileName, withColours, withAttributes, withCharset],
  )
  const asm = useMemo(() => {
    if (format !== 'asm') return ''
    if (asmStyle === 'bytes')
      return exportMapKickAss(map, charset, {
        projectName: project.name,
        colours: withColours,
        attributes: withAttributes,
        charset: withCharset,
      })
    return mapBinsProgram(map, charset, binNames(bins), {
      projectName: project.name,
    })
  }, [
    format,
    asmStyle,
    map,
    charset,
    project,
    bins,
    withColours,
    withAttributes,
    withCharset,
  ])
  const ctm = useMemo(
    () => (format === 'ctm' ? exportCharpadCtm(map, charset) : null),
    [format, map, charset],
  )
  const cells = map.width * map.height
  const about: Record<Format, string> = {
    map: wide
      ? `The low byte of each cell's tile number, row by row (${map.width} per row). The charset has more than 256 tiles: save Map hi too; tile = lo + hi × 256.`
      : bitmap
        ? `Tile (char) numbers, one byte per cell, row by row (${map.width} per row).`
        : `Screen codes, one byte per cell, row by row (${map.width} per row).`,
    mapHigh: `The high byte of each cell's tile number (0-3), row by row like Map lo; tile = lo + hi × 256.`,
    colours: bitmap
      ? 'Colour RAM (the colour of 11) for every cell, its own or its tile’s. Copy a screen’s worth to $D800.'
      : 'Colour RAM for every cell, from each char’s colour. Copy a screen’s worth to $D800.',
    screen:
      'Screen RAM for every cell, its own colours or its tile’s: 01 in the high nibble, 10 in the low one.',
    koala: `A Koala Painter picture (.kla, 10003 bytes): bitmap, screen and colour RAM${big ? ` of the screen in view (from column ${start?.x ?? 0}, row ${start?.y ?? 0})` : ''}.`,
    attributes:
      'Attribute (0-15, 0 = none) for every cell, from each char’s attribute, row by row like the map.',
    asm:
      asmStyle === 'bytes'
        ? 'A KickAssembler program that shows the map’s top left screen: its size and rows as data, with its colour RAM, attributes and charset if you like.'
        : 'A KickAssembler program that imports the .bin files (with the charset’s chars) and shows the map’s top left screen. Saved as a .zip with the .bin files, ready to assemble.',
    ctm: wide
      ? 'A CharPad project (.ctm version 8, multicolour bitmap) with every tile, its colours and material (attribute), and this map.'
      : 'A CharPad project (.ctm version 7) with the charset, a colour and material (attribute) per char and this map. Opens in CharPad 2.8 and later.',
    png: 'An image of the whole map.',
  }
  const outputs: Record<Format, Output | null> = {
    map: {
      extension: wide ? MAP_LO : '-map.bin',
      data: () => exportMapBin(map),
      size: bytes(cells),
    },
    mapHigh: {
      extension: MAP_HI,
      data: () => exportMapHigh(map),
      size: bytes(cells),
    },
    colours: {
      extension: '-colours.bin',
      data: () => exportMapColors(map, charset),
      size: bytes(cells),
    },
    screen: {
      extension: '-screen.bin',
      data: () => exportMapScreenRam(map, charset),
      size: bytes(cells),
    },
    koala: {
      extension: '.kla',
      data: () => exportKoala(map, charset, start),
      size: bytes(10003),
    },
    attributes: {
      extension: '-attributes.bin',
      data: () => exportMapAttributes(map, charset),
      size: bytes(cells),
    },
    asm:
      asmStyle === 'bins'
        ? zipOutput(fileName, asm, bins)
        : {
            extension: '.asm',
            data: () => asm,
            mime: 'text/plain',
            size: `${asm.split('\n').length} lines`,
          },
    ctm: ctm && {
      extension: '.ctm',
      data: () => ctm.bytes,
      size: bytes(ctm.bytes.length),
    },
    png: image && {
      extension: '.png',
      data: () => indexedImageToPng(image, { scale, palette }),
      mime: 'image/png',
      size: `${image.width * scale}×${image.height * scale} px`,
    },
  }
  return (
    <>
      <p className="text-sm text-muted-foreground">{about[format]}</p>
      <Segmented
        label="Format"
        value={format}
        options={[
          { value: 'asm', label: 'KickAss', pro: true },
          {
            value: 'map',
            label: wide ? 'Map lo' : bitmap ? 'Map' : 'Map .bin',
          },
          ...(wide ? [{ value: 'mapHigh' as const, label: 'Map hi' }] : []),
          { value: 'colours', label: 'Colours' },
          ...(bitmap
            ? [
                { value: 'screen' as const, label: 'Screen' },
                { value: 'koala' as const, label: 'Koala', pro: true },
              ]
            : []),
          { value: 'attributes', label: 'Attributes' },
          { value: 'ctm', label: 'CharPad', pro: true },
          { value: 'png', label: 'PNG', pro: true },
        ]}
        onChange={setFormat}
      />
      {format === 'asm' && (
        <>
          <AsmStyleToggle value={asmStyle} onChange={setAsmStyle} />
          <div className="flex gap-4 text-sm">
            <label className="flex items-center gap-2">
              <input
                type="checkbox"
                className="size-4 accent-primary"
                checked={withColours}
                onChange={(e) => setWithColours(e.target.checked)}
              />
              {bitmap ? 'Colour & screen RAM per cell' : 'Colour RAM per cell'}
            </label>
            <label className="flex items-center gap-2">
              <input
                type="checkbox"
                className="size-4 accent-primary"
                checked={withAttributes}
                onChange={(e) => setWithAttributes(e.target.checked)}
              />
              Attributes per cell
            </label>
            <label className="flex items-center gap-2">
              <input
                type="checkbox"
                className="size-4 accent-primary"
                checked={withCharset}
                onChange={(e) => setWithCharset(e.target.checked)}
              />
              Charset “{charset.name}”
            </label>
          </div>
          <AsmPreview text={asm} />
        </>
      )}
      {(format === 'map' ||
        format === 'mapHigh' ||
        format === 'colours' ||
        format === 'screen' ||
        format === 'attributes') && (
        // Imports this tab's .bin only; the KickAss tab imports them all.
        <ImportCode
          code={() =>
            mapBinsImport(map, charset, {
              [format]: `${fileName}${outputs[format]!.extension}`,
            })
          }
        />
      )}
      {format === 'ctm' &&
        ctm?.warnings.map((w) => (
          <p key={w} className="text-sm text-destructive">
            {w}
          </p>
        ))}
      {format === 'png' && image && (
        <PngOptions
          image={image}
          scale={scale}
          maxScale={maxScale}
          onScale={setScale}
        />
      )}
      <SaveFooter
        fileName={fileName}
        output={outputs[format]}
        pro={IS_PRO ? undefined : MAP_PRO[format]}
        onClose={onClose}
      />
    </>
  )
}
