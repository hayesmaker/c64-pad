import { useCharsetFileImport } from '../charset-import-dialog'
import { parseCtm } from './parse'
import { convertCtm, ctmBaseName } from './convert'
import type { Project } from '@/c64/project'

/** Importing a CharPad project (.ctm) as a charset and screen map. */
export function useCharpadImport(props: {
  project: Project
  onImport: (change: (p: Project) => Project) => void
}) {
  return useCharsetFileImport({
    ...props,
    id: 'charpad',
    title: 'Import CharPad project',
    accept: '.ctm',
    baseName: ctmBaseName,
    read: (bytes) => {
      const doc = parseCtm(bytes)
      return {
        description: `CharPad file version ${doc.version}`,
        plan: convertCtm(doc),
      }
    },
  })
}
