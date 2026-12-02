import { expect, test } from '@playwright/test'
import { writeCtm } from '../src/import/charpad/test-writer'
import { createProject } from './helpers'

const A = [0x18, 0x3c, 0x66, 0x7e, 0x66, 0x66, 0x66, 0x00]

test('importing a CharPad project adds a charset and a map', async ({
  page,
}) => {
  await createProject(page, 'Pads')
  const file = writeCtm({
    version: 8,
    mode: 1,
    registers: [0, 9, 8, 1],
    chars: [A, A, A],
    colours: [[1], [10], [13]],
    map: {
      width: 44,
      height: 3,
      cells: Array.from({ length: 132 }, (_, i) => i % 3),
    },
  })
  await page.locator('input[data-import="charpad"]').setInputFiles({
    name: 'level1.ctm',
    mimeType: 'application/octet-stream',
    buffer: Buffer.from(file),
  })

  const dialog = page.getByRole('dialog', { name: 'Import CharPad project' })
  await expect(dialog).toContainText('Multicolour text')
  await expect(dialog).toContainText('3 chars, coloured per char')
  await expect(dialog).toContainText('Background Black, MC1 Brown, MC2 Orange.')
  await dialog.getByRole('button', { name: 'Import' }).click()
  await expect(dialog).toBeHidden()

  await expect(page.getByRole('link', { name: 'level1' })).toHaveCount(2)
  await expect(page.getByText('44×3 · level1')).toBeVisible()
})

test('a CharPad project with tiles is refused with a reason', async ({
  page,
}) => {
  await createProject(page, 'Tiled')
  const file = writeCtm({
    version: 9,
    chars: [A],
    map: { width: 1, height: 1, cells: [0] },
    tiles: true,
  })
  await page.locator('input[data-import="charpad"]').setInputFiles({
    name: 'tiled.ctm',
    mimeType: 'application/octet-stream',
    buffer: Buffer.from(file),
  })
  const dialog = page.getByRole('dialog', { name: 'Import CharPad project' })
  await expect(dialog).toContainText("uses CharPad's tile system")
  await expect(dialog.getByRole('button', { name: 'Import' })).toHaveCount(0)
})
