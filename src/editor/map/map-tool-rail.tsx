import {
  BoxSelect,
  Ellipsis,
  Eraser,
  Ghost,
  Grid3x3,
  Hand,
  PaintBucket,
  Palette,
  Pencil,
  Pin,
  Pipette,
  Tags,
} from 'lucide-react'
import {
  DropdownMenu,
  DropdownMenuCheckboxItem,
  DropdownMenuContent,
  DropdownMenuItem,
  DropdownMenuRadioGroup,
  DropdownMenuRadioItem,
  DropdownMenuSeparator,
  DropdownMenuTrigger,
} from '@/components/ui/dropdown-menu'
import { useCompact } from '@/lib/compact'
import { ToolButton, zoomLabel } from '../grid-parts'
import { CharIcon } from './map-brush'
import { hex } from '../hex'
import { useElementSize } from '../use-element-size'
import { foldRail } from './rail-fold'
import { COL_HEADER_H } from './map-rulers'
import type { Charmap } from '@/c64/charmap'
import type { Charset } from '@/c64/charset'
import type { MapTool } from './use-map-strokes'

const TOOLS = [
  ['paint', 'Paint with the brush (double-tap to undo a stamp)', Pencil],
  ['erase', 'Erase (writes the Blank Char)', Eraser],
  ['fill', 'Fill with the brush char', PaintBucket],
  ['colour', 'Colour cells (bitmap): set a cell’s own colours', Palette],
  ['pick', 'Pick a char from the map', Pipette],
  ['select', 'Select an area', BoxSelect],
  [
    'sprite',
    'Place sprites: tap to put a sprite on the map, drag to move it',
    Ghost,
  ],
  ['pan', 'Hand: drag to move around the map', Hand],
  [
    'pin',
    'Pin for char tracing: tap a cell to trace the brush char(s) from there',
    Pin,
  ],
] as const

/**
 * The Screen Worksheet's vertical tool bar. Buttons that don't fit its
 * height fold into a "More tools" menu.
 */
export function MapToolRail({
  tool,
  onTool,
  map,
  charset,
  onBlank,
  showGrid,
  onToggleGrid,
  showAttributes,
  onToggleAttributes,
  zoom,
  onZoom,
}: {
  tool: MapTool
  onTool: (tool: MapTool) => void
  map: Charmap
  charset: Charset
  /** Open the Blank Char dialog. */
  onBlank: () => void
  showGrid: boolean
  onToggleGrid: () => void
  showAttributes: boolean
  onToggleAttributes: () => void
  zoom: number
  /** Zoom in, or reset when zoomed. */
  onZoom: () => void
}) {
  const compact = useCompact()
  const [railRef, rail] = useElementSize()
  const top = COL_HEADER_H + 2
  const tools = TOOLS.filter(
    ([value]) => value !== 'colour' || charset.mode === 'bitmap',
  )
  const folded: ReadonlySet<string> = foldRail(
    tools.map(([value]) => value),
    rail.height - top,
    compact,
  )
  const foldedTools = tools.filter(([value]) => folded.has(value))
  const blankLabel = `Blank char: ${hex(map.blank)} (fills new cells; Erase writes it)`
  const attributesLabel = 'Char attributes (shown over the map)'
  return (
    <div
      ref={railRef}
      role="toolbar"
      aria-label="Map tools"
      aria-orientation="vertical"
      className="flex min-h-0 shrink-0 flex-col gap-1"
      style={{ paddingTop: top }}
    >
      {tools
        .filter(([value]) => !folded.has(value))
        .map(([value, label, Icon]) => (
          <ToolButton
            key={value}
            label={label}
            pressed={tool === value}
            onClick={() => onTool(value)}
          >
            <Icon />
          </ToolButton>
        ))}
      {!folded.has('blank') && (
        <ToolButton label={blankLabel} onClick={onBlank}>
          <CharIcon charset={charset} code={map.blank} />
        </ToolButton>
      )}
      {folded.size > 0 && (
        <DropdownMenu>
          <DropdownMenuTrigger asChild>
            <ToolButton label="More tools" pressed={folded.has(tool)}>
              <Ellipsis />
            </ToolButton>
          </DropdownMenuTrigger>
          <DropdownMenuContent side="right" align="end" className="w-64">
            {foldedTools.length > 0 && (
              <>
                <DropdownMenuRadioGroup
                  value={tool}
                  onValueChange={(v) => onTool(v as MapTool)}
                >
                  {foldedTools.map(([value, label, Icon]) => (
                    <DropdownMenuRadioItem key={value} value={value}>
                      <Icon aria-hidden="true" /> {label}
                    </DropdownMenuRadioItem>
                  ))}
                </DropdownMenuRadioGroup>
                <DropdownMenuSeparator />
              </>
            )}
            {folded.has('blank') && (
              <>
                <DropdownMenuItem onSelect={onBlank}>
                  <CharIcon charset={charset} code={map.blank} /> {blankLabel}
                </DropdownMenuItem>
                <DropdownMenuSeparator />
              </>
            )}
            {folded.has('grid') && (
              <DropdownMenuCheckboxItem
                checked={showGrid}
                onCheckedChange={onToggleGrid}
              >
                Grid lines
              </DropdownMenuCheckboxItem>
            )}
            {folded.has('attributes') && (
              <DropdownMenuCheckboxItem
                checked={showAttributes}
                onCheckedChange={onToggleAttributes}
              >
                {attributesLabel}
              </DropdownMenuCheckboxItem>
            )}
          </DropdownMenuContent>
        </DropdownMenu>
      )}
      {!(folded.has('grid') && folded.has('attributes')) && (
        <div
          aria-hidden="true"
          className="mx-1.5 my-1 h-px shrink-0 bg-rule-soft"
        />
      )}
      {!folded.has('grid') && (
        <ToolButton
          label="Grid lines"
          pressed={showGrid}
          onClick={onToggleGrid}
        >
          <Grid3x3 />
        </ToolButton>
      )}
      {!folded.has('attributes') && (
        <ToolButton
          label={attributesLabel}
          pressed={showAttributes}
          onClick={onToggleAttributes}
        >
          <Tags />
        </ToolButton>
      )}
      <ToolButton
        label={zoom !== 1 ? 'Reset zoom (pinch to zoom)' : 'Zoom in (or pinch)'}
        pressed={zoom !== 1}
        onClick={onZoom}
      >
        <span className="font-mono text-[11px] font-medium">
          {zoomLabel(zoom)}
        </span>
      </ToolButton>
    </div>
  )
}
