import { expect, test } from '@playwright/test'
import { createProject } from './helpers'

// The tablet's size, less Android's bars.
test.use({ viewport: { width: 1067, height: 620 } })

test('a bitmap charset grows past 256 tiles, in pages, and maps paint them', async ({
  page,
}) => {
  await createProject(page, 'Big bitmap')
  await page.getByRole('link', { name: 'Charset 1' }).click()
  await page
    .getByRole('group', { name: 'Charset mode' })
    .getByRole('button', { name: 'Bitmap' })
    .click()
  await expect(page.getByText('256 tiles · up to 1024')).toBeVisible()
  await expect(page.getByRole('group', { name: 'Tile pages' })).toHaveCount(0)

  await page.getByRole('button', { name: 'Add 256' }).click()
  await expect(page.getByText('512 tiles · up to 1024')).toBeVisible()
  const pages = page.getByRole('group', { name: 'Tile pages' })
  await expect(pages.getByRole('button')).toHaveText(['$00', '$100'])
  // Text modes can't hold 512.
  await expect(
    page
      .getByRole('group', { name: 'Charset mode' })
      .getByRole('button', { name: 'Hires' }),
  ).toBeDisabled()

  // Tile $12C (300): the page follows, and it can be drawn.
  await page.getByLabel('Character number').fill('300')
  await expect(
    pages.getByRole('button', { name: /^Tiles \$100/ }),
  ).toHaveAttribute('aria-pressed', 'true')
  const grid = page.getByRole('img', { name: /^Character 300 pixel grid/ })
  const g = (await grid.boundingBox())!
  await page.mouse.click(g.x + g.width / 8, g.y + g.height / 16)

  // Trim keeps the drawn tile: 301 tiles.
  await page.getByRole('button', { name: 'Trim empty' }).click()
  await expect(page.getByText('301 tiles · up to 1024')).toBeVisible()

  // On the screen, pick tile 300 from the second page and paint it.
  await page.getByRole('link', { name: 'SCREEN', exact: true }).click()
  const map = page.getByRole('img', { name: /^Map / })
  await expect(map).toBeVisible()
  const picker = page.getByRole('group', { name: 'Tile pages' })
  await picker.getByRole('button', { name: /^Tiles \$100/ }).click()
  const sheet = page.getByRole('img', { name: /^Characters in Charset 1/ })
  const s = (await sheet.boundingBox())!
  const pitch = s.width / 16
  // 300 = $12C: row 2, column 12 of page $100.
  await page.mouse.click(s.x + 12.5 * pitch, s.y + 2.5 * pitch)
  await expect(
    page.getByRole('img', { name: 'Brush: char $12C' }),
  ).toBeVisible()
  const box = (await map.boundingBox())!
  const cw = box.width / 40
  const ch = box.height / 25
  await page.mouse.click(box.x + 4.5 * cw, box.y + 2.5 * ch)
  await page.mouse.move(box.x + 4.5 * cw, box.y + 2.5 * ch)
  await expect(page.getByText(/^\$12C · /)).toBeVisible()

  // The map exports its tile numbers as low and high bytes.
  await page.getByRole('button', { name: 'Run & export' }).click()
  const dialog = page.getByRole('dialog')
  await dialog.getByRole('button', { name: 'Export files' }).click()
  await dialog.getByRole('button', { name: 'Map lo' }).click()
  await expect(dialog).toContainText('-map-lo.bin · 1000 bytes')
  await dialog.getByRole('button', { name: 'Map hi' }).click()
  await expect(dialog).toContainText('-map-hi.bin · 1000 bytes')
  // KickAss imports both: lo, hi, colours, screen and the chars (the
  // program's own text is checked in src/export/chars.test.ts)
  await dialog.getByRole('button', { name: 'KickAss' }).click()
  await expect(dialog).toContainText('.asm + 5 .bin files')
})
