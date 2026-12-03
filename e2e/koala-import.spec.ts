import { expect, test } from '@playwright/test'
import { koalaFile } from '../src/import/koala/test-writer'
import { createProject } from './helpers'

test('importing a Koala picture adds a bitmap charset and a map', async ({
  page,
}) => {
  await createProject(page, 'Pictures')
  await page.locator('input[data-import="koala"]').setInputFiles({
    name: 'titles.kla',
    mimeType: 'application/octet-stream',
    buffer: Buffer.from(koalaFile(120)),
  })

  const dialog = page.getByRole('dialog', { name: 'Import Koala picture' })
  await expect(dialog).toContainText('load address $6000')
  await expect(dialog).toContainText('120 different cells')
  await expect(dialog).toContainText('Background Blue.')
  await dialog.getByRole('button', { name: 'Import' }).click()
  await expect(dialog).toBeHidden()

  await expect(page.getByRole('link', { name: 'titles' })).toHaveCount(2)
  await expect(page.getByText('40×25 · titles')).toBeVisible()
})

test('a Koala picture with more than 256 different cells brings a big charset', async ({
  page,
}) => {
  await createProject(page, 'Busy')
  await page.locator('input[data-import="koala"]').setInputFiles({
    name: 'busy.kla',
    mimeType: 'application/octet-stream',
    buffer: Buffer.from(koalaFile(600)),
  })
  const dialog = page.getByRole('dialog', { name: 'Import Koala picture' })
  await expect(dialog).toContainText('600 different cells')
  await expect(dialog).toContainText('600 tiles, more than 256')
  await dialog.getByRole('button', { name: 'Import' }).click()
  await expect(dialog).toBeHidden()

  // Either worksheet shows the tiles a page of 256 at a time.
  await page.getByRole('link', { name: 'busy' }).first().click()
  const pages = page.getByRole('group', { name: 'Tile pages' })
  await expect(pages.getByRole('button')).toHaveText(['$00', '$100', '$200'])
})
