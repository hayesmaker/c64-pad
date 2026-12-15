#!/usr/bin/env node
// The user guide (docs/userguide) as one PDF, for the itch.io downloads:
// build/guide/C64-Pad-<version>-User-Guide.pdf. Uses Playwright's Chromium
// to print it, so the first time: npx playwright install chromium.
//
//   node scripts/guide-pdf.mjs
import { mkdirSync, readFileSync, readdirSync, writeFileSync } from 'node:fs'
import { join, resolve } from 'node:path'
import { pathToFileURL } from 'node:url'
import { marked } from 'marked'
import { chromium } from 'playwright'

const ROOT = resolve(import.meta.dirname, '..')
const GUIDE = join(ROOT, 'docs', 'userguide')
const OUT = join(ROOT, 'build', 'guide')
const REPO = 'https://github.com/hayesmaker/c64-pad/blob/master/docs/'
const version = JSON.parse(
  readFileSync(join(ROOT, 'package.json'), 'utf8'),
).version
const fileUrl = (path) => pathToFileURL(path).href

const chapters = readdirSync(GUIDE)
  .filter((f) => /^\d\d-.+\.md$/.test(f))
  .sort()

/** GitHub's heading anchors, which the guide's links use. */
function slug(html) {
  const text = html
    .replace(/<[^>]+>/g, '')
    .replace(/&amp;/g, '&')
    .replace(/&[a-z#0-9]+;/g, '')
  return text
    .trim()
    .toLowerCase()
    .replace(/[^\p{L}\p{N}\- ]/gu, '')
    .replace(/ /g, '-')
}

const idFor = (file) => (file === 'README.md' ? 'contents' : file.slice(0, -3))

/** One chapter (or the contents page) as a section of the book. */
function section(file) {
  const id = idFor(file)
  let html = marked.parse(readFileSync(join(GUIDE, file), 'utf8'))

  // Each chapter's breadcrumb, and its Previous / Next links at the end.
  html = html.replace(
    /<p><a href="README\.md">User guide<\/a> › [^<]*<\/p>/,
    '',
  )
  html = html.replace(/<hr>\s*<p>(Previous|Next):[\s\S]*?<\/p>\s*$/, '')

  // Anchors: a chapter is #<file>, its headings #<file>--<heading>.
  const seen = new Map()
  html = html.replace(/<h([1-4])>([\s\S]*?)<\/h\1>/g, (_, level, inner) => {
    if (level === '1') return `<h1 id="${id}">${inner}</h1>`
    let anchor = slug(inner)
    const n = seen.get(anchor) ?? 0
    seen.set(anchor, n + 1)
    if (n) anchor += `-${n}`
    return `<h${level} id="${id}--${anchor}">${inner}</h${level}>`
  })

  html = html.replace(/href="([^"]*)"/g, (whole, href) => {
    if (/^[a-z]+:/.test(href)) return whole
    if (href.startsWith('../')) return `href="${REPO}${href.slice(3)}"`
    const [target, hash] = href.split('#')
    const page = target ? idFor(target) : id
    return `href="#${hash ? `${page}--${hash}` : page}"`
  })
  html = html.replace(
    /src="(images\/[^"]+)"/g,
    (_, src) => `src="${fileUrl(join(GUIDE, src))}"`,
  )
  return `<section class="chapter">${html}</section>`
}

const font = (pkg, weight) =>
  `<link rel="stylesheet" href="${fileUrl(join(ROOT, 'node_modules', '@fontsource', pkg, `${weight}.css`))}">`

const page = `<!doctype html>
<html lang="en-GB">
<head>
<meta charset="utf-8">
<title>C64-Pad User Guide</title>
${['400', '500', '600'].map((w) => font('ibm-plex-sans', w)).join('\n')}
${['400', '500'].map((w) => font('ibm-plex-mono', w)).join('\n')}
<style>
  @page { size: A4; margin: 18mm 17mm 20mm; }
  :root { --ink: #23231f; --soft: #6b6a63; --rule: #cfcdc4; --accent: #2f2a91; }
  body { font: 10pt/1.5 'IBM Plex Sans', sans-serif; color: var(--ink); margin: 0; }
  .cover { height: 250mm; display: flex; flex-direction: column; justify-content: center; align-items: center; text-align: center; break-after: page; }
  .cover img { width: 150mm; }
  .cover .title { font-size: 26pt; font-weight: 300; margin-top: 14mm; letter-spacing: 0.02em; }
  .cover .rules { width: 120mm; border-top: 3px double var(--ink); margin: 6mm 0; }
  .cover .sub { font: 500 10pt 'IBM Plex Mono', monospace; letter-spacing: 0.18em; color: var(--soft); }
  .chapter { break-before: page; }
  h1 { font-size: 22pt; font-weight: 400; margin: 0 0 6mm; padding-bottom: 3mm; border-bottom: 3px double var(--ink); }
  h2 { font-size: 14pt; font-weight: 600; margin: 8mm 0 2mm; break-after: avoid; }
  h3 { font-size: 11.5pt; font-weight: 600; margin: 6mm 0 1.5mm; break-after: avoid; }
  h4 { font-size: 10pt; font-weight: 600; margin: 4mm 0 1mm; break-after: avoid; }
  p, ul, ol { margin: 0 0 2.5mm; }
  li { margin-bottom: 1mm; }
  a { color: var(--accent); text-decoration: none; }
  code { font: 9pt 'IBM Plex Mono', monospace; background: #f1f0eb; padding: 0 1mm; border-radius: 1mm; }
  pre { background: #f1f0eb; padding: 3mm 4mm; border-radius: 2mm; break-inside: avoid; }
  pre code { padding: 0; }
  table { border-collapse: collapse; width: 100%; margin: 2mm 0 4mm; font-size: 9pt; break-inside: auto; }
  tr { break-inside: avoid; }
  th, td { border-bottom: 1px solid var(--rule); padding: 1.5mm 2mm; text-align: left; vertical-align: top; }
  th { border-bottom: 1.5px solid var(--ink); font-weight: 600; }
  img { max-width: 100%; display: block; margin: 3mm auto 5mm; break-inside: avoid; border-radius: 2mm; }
  hr { border: 0; border-top: 1px solid var(--rule); margin: 6mm 0; }
  #contents + p, #contents ~ ol { font-size: 10.5pt; }
</style>
</head>
<body>
<div class="cover">
  <img src="${fileUrl(join(GUIDE, 'images', 'logo.svg'))}" alt="C64-Pad">
  <div class="title">User Guide</div>
  <div class="rules"></div>
  <div class="sub">VERSION ${version.toUpperCase()}</div>
</div>
${['README.md', ...chapters].map(section).join('\n')}
</body>
</html>`

mkdirSync(OUT, { recursive: true })
const html = join(OUT, 'guide.html')
writeFileSync(html, page)

const pdf = join(OUT, `C64-Pad-${version}-User-Guide.pdf`)
const browser = await chromium.launch()
const tab = await browser.newPage()
await tab.goto(fileUrl(html), { waitUntil: 'load' })
await tab.evaluate(() => document.fonts.ready)
await tab.pdf({
  path: pdf,
  format: 'A4',
  printBackground: true,
  preferCSSPageSize: true,
  displayHeaderFooter: true,
  headerTemplate: '<span></span>',
  footerTemplate: `<div style="width:100%; font: 8px 'IBM Plex Mono', monospace; color:#6b6a63; padding: 0 17mm; display:flex; justify-content:space-between;"><span>C64-Pad User Guide · ${version}</span><span class="pageNumber"></span></div>`,
})
await browser.close()
console.log(pdf)
