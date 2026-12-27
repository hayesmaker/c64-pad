import type { ImportChanges, ImportStatus } from '@/storage/import-project'
import type { Project } from '@/c64/project'
import {
  AlertDialog,
  AlertDialogCancel,
  AlertDialogContent,
  AlertDialogDescription,
  AlertDialogFooter,
  AlertDialogHeader,
  AlertDialogTitle,
} from '@/components/ui/alert-dialog'
import { Button } from '@/components/ui/button'

/** An incoming version of a project that is already on this device. */
export interface ImportConflict {
  local: Project
  incoming: Project
  status: ImportStatus
  changes: ImportChanges
  /** Set when the incoming version is a copy on this device, not a file. */
  copy?: { id: string; name: string }
  /** The cloud has the same version as this device. */
  inCloud: boolean
}

const dateFormat = new Intl.DateTimeFormat(undefined, {
  dateStyle: 'medium',
  timeStyle: 'short',
})

function when(iso: string) {
  const date = new Date(iso)
  return Number.isNaN(date.getTime()) ? 'unknown' : dateFormat.format(date)
}

/** At most a few names; big projects have dozens of assets. */
function names(list: Array<string>) {
  const shown = list.slice(0, 5).join(', ')
  return list.length > 5 ? `${shown} and ${list.length - 5} more` : shown
}

function explain({ status, local, incoming, copy }: ImportConflict) {
  const it = copy ? 'The copy' : 'The file'
  switch (status) {
    case 'same':
      return `${it} is the same version as the one on this device.`
    case 'continues':
      return `${it} carries on from this device's version, which hasn't changed since.`
    case 'older':
      return `${it} is an older version. Replacing goes back to it and loses the changes made on this device since.`
    case 'renamed':
      return `${it} is called “${incoming.name}”, but comes from “${local.name}” on this device. It may be a separate copy: if so, keep both.`
    case 'unsure':
      return `This device's version may have changes that ${it.toLowerCase()} doesn't. Replacing loses them.`
  }
}

/** Replace this device's project with an incoming version, or keep both. */
export function ImportConflictDialog({
  conflict,
  onClose,
  onReplace,
  onKeepBoth,
}: {
  conflict: ImportConflict | null
  onClose: () => void
  onReplace: (conflict: ImportConflict) => void
  onKeepBoth: (conflict: ImportConflict) => void
}) {
  const changes = conflict?.changes
  const rows: Array<[string, string]> =
    conflict && changes
      ? [
          ['On this device', `edited ${when(conflict.local.updatedAt)}`],
          [
            conflict.copy ? 'The copy' : 'The file',
            `edited ${when(conflict.incoming.updatedAt)}`,
          ],
        ]
      : []
  if (changes?.changed.length) rows.push(['Different', names(changes.changed)])
  if (changes?.added.length) rows.push(['Would be added', names(changes.added)])
  if (changes?.details) rows.push(['Also different', 'project details'])
  const safe = conflict?.status === 'continues' && !changes?.removed.length

  return (
    <AlertDialog open={!!conflict} onOpenChange={(o) => !o && onClose()}>
      <AlertDialogContent>
        {conflict && changes && (
          <>
            <AlertDialogHeader>
              <AlertDialogTitle>
                Replace “{conflict.local.name}”?
              </AlertDialogTitle>
              <AlertDialogDescription>
                {explain(conflict)}
                {conflict.inCloud &&
                  " The cloud still has this device's version until you save there."}
                {conflict.copy &&
                  ` “${conflict.copy.name}” is removed from My Projects once it has replaced the original.`}
              </AlertDialogDescription>
            </AlertDialogHeader>
            <dl className="grid grid-cols-[auto_1fr] gap-x-4 gap-y-1 text-sm">
              {rows.map(([label, value]) => (
                <div key={label} className="contents">
                  <dt className="text-muted-foreground">{label}</dt>
                  <dd className="min-w-0 break-words">{value}</dd>
                </div>
              ))}
              {changes.removed.length > 0 && (
                <div className="contents text-destructive">
                  <dt>Would be deleted</dt>
                  <dd className="min-w-0 break-words">
                    {names(changes.removed)}
                  </dd>
                </div>
              )}
            </dl>
            <AlertDialogFooter>
              <AlertDialogCancel>Cancel</AlertDialogCancel>
              {!conflict.copy && (
                <Button variant="outline" onClick={() => onKeepBoth(conflict)}>
                  Keep both
                </Button>
              )}
              <Button
                variant={safe ? 'default' : 'destructive'}
                onClick={() => onReplace(conflict)}
              >
                Replace
              </Button>
            </AlertDialogFooter>
          </>
        )}
      </AlertDialogContent>
    </AlertDialog>
  )
}
