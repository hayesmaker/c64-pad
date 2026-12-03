import { useCharsetFileImport } from '../charset-import-dialog'
import { convertKoala, koalaBaseName, parseKoala } from './koala'
import type { Project } from '@/c64/project'

/** Importing a Koala picture (.kla / .koa) as a bitmap charset and screen. */
export function useKoalaImport(props: {
  project: Project
  onImport: (change: (p: Project) => Project) => void
}) {
  return useCharsetFileImport({
    ...props,
    id: 'koala',
    title: 'Import Koala picture',
    accept: '.kla,.koa',
    baseName: koalaBaseName,
    read: (bytes) => {
      const pic = parseKoala(bytes)
      return {
        description:
          pic.loadAddress === null
            ? 'no load address'
            : `load address $${pic.loadAddress.toString(16).toUpperCase().padStart(4, '0')}`,
        plan: convertKoala(pic),
      }
    },
  })
}
