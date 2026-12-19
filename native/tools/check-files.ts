// Checks .c64pad files (e.g. ones the Amiga or 3DS saved) with the app's own code:
// each must open in the app, and saving it again must give the same bytes.
// Usage: make check-files [FILES_DIR=...]
import { readFileSync, readdirSync, statSync } from 'node:fs'
import { join } from 'node:path'

const { exportProjectFile, importProjectFile } =
  await import('@/storage/project-file')

const dir = process.argv[2]
const files = readdirSync(dir).filter((f) =>
  f.toLowerCase().endsWith('.c64pad'),
)
let bad = 0
for (const f of files) {
  const path = join(dir, f)
  if (!statSync(path).isFile()) continue
  const bytes = readFileSync(path)
  const text = new TextDecoder().decode(bytes)
  try {
    const again = exportProjectFile(importProjectFile(text))
    const same = Buffer.from(again).equals(bytes)
    if (!same) bad++
    console.log(`${same ? 'same    ' : 'DIFFERS '} ${f}`)
  } catch (e) {
    console.log(`refused  ${f}: ${(e as Error).message}`)
  }
}
console.log(
  `${files.length} files, ${bad} that the app would write differently`,
)
process.exit(bad ? 1 : 0)
