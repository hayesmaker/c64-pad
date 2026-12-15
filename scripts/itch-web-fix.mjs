// After a VITE_WEB_TARGET=itch build: TanStack Start writes asset URLs as
// "/./assets/..." (the root, then the relative base), which breaks when the
// page is served from a folder (itch.io's /html/<id>/). Make them relative.
import { readFileSync, writeFileSync } from 'node:fs'
import { join } from 'node:path'

const file = join(process.argv[2] ?? '.output/public', 'index.html')
const html = readFileSync(file, 'utf8')
const fixed = html.replaceAll('"/./assets/', '"./assets/')
writeFileSync(file, fixed)
console.log(`${file}: asset URLs made relative`)
