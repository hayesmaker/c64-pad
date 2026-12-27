import { useState } from 'react'
import { overFreeLimit, proGate, proText } from '@/components/pro'
import { createFileRoute } from '@tanstack/react-router'
import { Download, FileUp, FolderInput, Redo2, Undo2 } from 'lucide-react'
import {
  addAsset,
  duplicateAsset,
  mapsUsingCharset,
  removeCharset,
  removeMap,
  removeSpriteSet,
  renameAsset,
  withCheckpoint,
} from '@/c64/project'
import { createSpriteSet } from '@/c64/sprite-set'
import { createCharset, petsciiData } from '@/c64/charset'
import { createCharmap } from '@/c64/charmap'
import { COLOR_NAMES } from '@/c64/palette'
import { WorksheetLayout } from '@/components/worksheet/worksheet-layout'
import { Breadcrumbs } from '@/components/worksheet/breadcrumbs'
import { ConfirmDialog, PromptDialog } from '@/components/dialogs'
import { SaveStatus } from '@/components/save-status'
import {
  CharsetThumbnail,
  MapThumbnail,
  SpriteSetThumbnail,
} from '@/components/c64/thumbnails'
import { AssetCard, AssetMenu, AssetSection } from '@/editor/project/asset-list'
import {
  DeleteCharsetDialog,
  NewCharsetDialog,
  NewMapDialog,
  nextName,
} from '@/editor/project/asset-dialogs'
import { ProjectFields } from '@/editor/project/project-fields'
import { MergeCharsDialog } from '@/editor/project/merge-chars-dialog'
import { switchMapsToCharset } from '@/c64/charset-match'
import { useProjectHistory } from '@/editor/project-history'
import { ToolButton, useUndoShortcuts } from '@/editor/grid-parts'
import { useAsepriteImport } from '@/import/aseprite/use-aseprite-import'
import { useCharpadImport } from '@/import/charpad/use-charpad-import'
import { useKoalaImport } from '@/import/koala/use-koala-import'
import { ImportFromProjectDialog } from '@/editor/project/import-from-project'
import { TransferButton } from '@/components/transfer-button'
import { useCurrentProject } from '@/storage/use-current-project'
import {
  PROJECT_FILE_EXTENSION,
  exportProjectFile,
} from '@/storage/project-file'
import { safeFileName, saveTextFile } from '@/platform/save-file'
import type { ComponentProps } from 'react'
import type { AssetKind, Project } from '@/c64/project'
import type { Charset, CharsetMode } from '@/c64/charset'

export const Route = createFileRoute('/projects/$projectId/')({
  component: ProjectPage,
})

const MODE_LABEL: Record<CharsetMode, string> = {
  hires: 'Hires',
  multicolor: 'Multicolour',
  ecm: 'ECM',
  bitmap: 'Multicolour bitmap',
}

type AssetRef = { kind: AssetKind; id: string; name: string }

/** What Free's limit counts, with the names its dialog uses. */
const LIMITED: ReadonlyArray<[AssetKind, string]> = [
  ['spriteSets', 'sprite sets'],
  ['charsets', 'charsets'],
  ['maps', 'screens'],
]
type DialogState =
  | { kind: 'rename'; asset: AssetRef }
  | { kind: 'delete'; asset: AssetRef }
  | { kind: 'deleteCharset'; charset: Charset }
  | { kind: 'newMap' }
  | { kind: 'newCharset' }
  | { kind: 'mergeChars'; charset: Charset }
  | null

/** The Project Worksheet: the project's fields and all its assets. */
function ProjectPage() {
  const { session, project, status, error } = useCurrentProject()
  const [dialog, setDialog] = useState<DialogState>(null)
  const history = useProjectHistory(session, project)
  useUndoShortcuts(history)
  /**
   * Every change here is one undo step. In Free, a change that would take
   * the sprite sets, charsets or screens past the limit is refused (adding,
   * duplicating, bringing them in from another project).
   */
  const update = (fn: (p: Project) => Project) => {
    const next = fn(project)
    for (const [kind, what] of LIMITED) {
      if (
        next[kind].length > project[kind].length &&
        overFreeLimit(next[kind].length - 1, what)
      )
        return
    }
    history.change(fn)
  }
  /** Free's limit, before a dialog for a new one opens. */
  const roomFor = (kind: AssetKind) =>
    !overFreeLimit(
      project[kind].length,
      LIMITED.find(([k]) => k === kind)?.[1] ?? '',
    )
  const projectId = project.id
  const close = (open: boolean) => !open && setDialog(null)
  const aseprite = useAsepriteImport({ project, onImport: update })
  const charpad = useCharpadImport({ project, onImport: update })
  const koala = useKoalaImport({ project, onImport: update })
  const [fromProject, setFromProject] = useState(false)

  const exportFile = async () => {
    await session.flush()
    await saveTextFile(
      safeFileName(project.name) + PROJECT_FILE_EXTENSION,
      exportProjectFile(withCheckpoint(session.getSnapshot().project)),
    )
  }

  const menuFor = (
    asset: AssetRef,
    onDelete?: () => void,
    extra?: ComponentProps<typeof AssetMenu>['extra'],
  ) => (
    <AssetMenu
      name={asset.name}
      onRename={() => setDialog({ kind: 'rename', asset })}
      onDuplicate={() => update((p) => duplicateAsset(p, asset.kind, asset.id))}
      extra={extra}
      onDelete={onDelete ?? (() => setDialog({ kind: 'delete', asset }))}
    />
  )

  return (
    <WorksheetLayout
      title="Project Worksheet"
      breadcrumbs={<Breadcrumbs items={[{ label: project.name }]} />}
      actions={
        <div className="flex items-center gap-3">
          <SaveStatus status={status} error={error} />
          <TransferButton
            description={`Bring designs into “${project.name}”, or save it as a file.`}
            options={[
              {
                icon: FileUp,
                label: 'Import Aseprite',
                description:
                  'Sprites, chars or a screen from an .aseprite file',
                onSelect: aseprite.pick,
                pro: true,
              },
              {
                icon: FileUp,
                label: 'Import CharPad',
                description: 'A charset and screen from a CharPad .ctm file',
                onSelect: charpad.pick,
                pro: true,
              },
              {
                icon: FileUp,
                label: 'Import Koala',
                description:
                  'A bitmap charset and screen from a Koala .kla picture',
                onSelect: koala.pick,
                pro: true,
              },
              {
                icon: FolderInput,
                label: 'From project',
                description:
                  'Sprite sets, charsets and screens from another project',
                onSelect: () => setFromProject(true),
              },
              {
                icon: Download,
                label: 'Export',
                description: `Save the whole project as a ${PROJECT_FILE_EXTENSION} file`,
                onSelect: () => void exportFile(),
              },
            ]}
          />
          <ToolButton
            label="Undo"
            disabled={!history.canUndo}
            onClick={history.undo}
          >
            <Undo2 />
          </ToolButton>
          <ToolButton
            label="Redo"
            disabled={!history.canRedo}
            onClick={history.redo}
          >
            <Redo2 />
          </ToolButton>
        </div>
      }
      className="flex gap-7 overflow-auto px-6 py-5"
    >
      <ProjectFields
        project={project}
        update={history.change}
        onEndTyping={history.endGroup}
      />

      {/* Assets */}
      <div className="flex min-w-0 flex-1 flex-col gap-6">
        <AssetSection
          title="Sprite sets"
          addLabel="New sprite set"
          onAdd={() =>
            update((p) =>
              addAsset(
                p,
                'spriteSets',
                createSpriteSet({ name: nextName('Sprites', p.spriteSets) }),
              ),
            )
          }
        >
          {project.spriteSets.map((set) => (
            <AssetCard
              key={set.id}
              name={set.name}
              meta={`${set.sprites.length} sprite${set.sprites.length === 1 ? '' : 's'} · MC ${COLOR_NAMES[set.multicolor1]} / ${COLOR_NAMES[set.multicolor2]}`}
              link={{
                to: '/projects/$projectId/sprites/$setId',
                params: { projectId, setId: set.id },
              }}
              thumbnail={<SpriteSetThumbnail set={set} />}
              menu={menuFor({ kind: 'spriteSets', id: set.id, name: set.name })}
            />
          ))}
        </AssetSection>

        <AssetSection
          title="Character sets"
          addLabel="New charset"
          onAdd={() => roomFor('charsets') && setDialog({ kind: 'newCharset' })}
        >
          {project.charsets.map((cs) => (
            <AssetCard
              key={cs.id}
              name={cs.name}
              meta={`${MODE_LABEL[cs.mode]} · used by ${mapsUsingCharset(project, cs.id).length} map(s)`}
              link={{
                to: '/projects/$projectId/charsets/$charsetId',
                params: { projectId, charsetId: cs.id },
              }}
              thumbnail={<CharsetThumbnail charset={cs} />}
              menu={menuFor(
                { kind: 'charsets', id: cs.id, name: cs.name },
                // A charset that maps use needs them moved first.
                mapsUsingCharset(project, cs.id).length > 0
                  ? () => setDialog({ kind: 'deleteCharset', charset: cs })
                  : undefined,
                [
                  {
                    label: proText('Merge chars into new charset…'),
                    disabled: project.charsets.length < 2,
                    onSelect: proGate('Merging charsets', () =>
                      setDialog({ kind: 'mergeChars', charset: cs }),
                    ),
                  },
                ],
              )}
            />
          ))}
        </AssetSection>

        <AssetSection
          title="Screen maps"
          addLabel="New map"
          addDisabledReason={
            project.charsets.length === 0 ? 'Create a charset first' : undefined
          }
          onAdd={() => roomFor('maps') && setDialog({ kind: 'newMap' })}
        >
          {project.maps.map((map) => {
            const charset = project.charsets.find((c) => c.id === map.charsetId)
            return (
              <AssetCard
                key={map.id}
                name={map.name}
                meta={`${map.width}×${map.height} · ${charset?.name ?? 'missing charset'}`}
                link={{
                  to: '/projects/$projectId/maps/$mapId',
                  params: { projectId, mapId: map.id },
                }}
                thumbnail={<MapThumbnail map={map} charset={charset} />}
                menu={menuFor({ kind: 'maps', id: map.id, name: map.name })}
              />
            )
          })}
        </AssetSection>
      </div>

      <PromptDialog
        open={dialog?.kind === 'rename'}
        onOpenChange={close}
        title="Rename"
        label="Name"
        initialValue={dialog?.kind === 'rename' ? dialog.asset.name : ''}
        onSubmit={(name) =>
          dialog?.kind === 'rename' &&
          update((p) =>
            renameAsset(p, dialog.asset.kind, dialog.asset.id, name),
          )
        }
      />
      <ConfirmDialog
        open={dialog?.kind === 'delete'}
        onOpenChange={close}
        title={`Delete “${dialog?.kind === 'delete' ? dialog.asset.name : ''}”?`}
        description="You can undo this."
        onConfirm={() => {
          if (dialog?.kind !== 'delete') return
          const { kind, id } = dialog.asset
          update((p) =>
            kind === 'spriteSets'
              ? removeSpriteSet(p, id)
              : kind === 'maps'
                ? removeMap(p, id)
                : removeCharset(p, id),
          )
        }}
      />
      {dialog?.kind === 'deleteCharset' && (
        <DeleteCharsetDialog
          project={project}
          charset={dialog.charset}
          onOpenChange={close}
          onConfirm={(reassignTo) =>
            update((p) =>
              // Maps move with their cells matched to the same-looking chars.
              removeCharset(
                switchMapsToCharset(p, dialog.charset.id, reassignTo),
                dialog.charset.id,
              ),
            )
          }
        />
      )}
      {dialog?.kind === 'newCharset' && (
        <NewCharsetDialog
          project={project}
          onOpenChange={close}
          onCreate={({ name, start }) =>
            update((p) =>
              addAsset(
                p,
                'charsets',
                createCharset({
                  name,
                  ...(start === 'blank' ? {} : { data: petsciiData(start) }),
                }),
              ),
            )
          }
        />
      )}
      {dialog?.kind === 'mergeChars' && (
        <MergeCharsDialog
          project={project}
          source={dialog.charset}
          onOpenChange={close}
          onMerge={update}
        />
      )}
      {dialog?.kind === 'newMap' && (
        <NewMapDialog
          project={project}
          onOpenChange={close}
          onCreate={(init) =>
            update((p) => addAsset(p, 'maps', createCharmap(init)))
          }
        />
      )}
      {aseprite.element}
      {charpad.element}
      {koala.element}
      <ImportFromProjectDialog
        open={fromProject}
        onOpenChange={setFromProject}
        project={project}
        onImport={update}
      />
    </WorksheetLayout>
  )
}
