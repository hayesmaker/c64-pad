import { expect, test } from '@playwright/test'
import type { Locator, Page } from '@playwright/test'
import { createProject } from './helpers'

/** Long enough that the code's header comment is wider than any dialog. */
const LONG_NAME = 'Code fits ' + 'inside the export dialog '.repeat(4)

/** Every code block in the dialog lies inside the dialog's edges. */
async function expectCodeInside(dialog: Locator) {
  const box = (await dialog.boundingBox())!
  const blocks = dialog.locator('pre')
  await expect(blocks.first()).toBeVisible()
  for (const pre of await blocks.all()) {
    const b = (await pre.boundingBox())!
    expect(b.x).toBeGreaterThanOrEqual(box.x)
    expect(b.x + b.width).toBeLessThanOrEqual(box.x + box.width + 0.5)
  }
}

async function openExport(page: Page, asset: string) {
  await page.getByRole('link', { name: asset }).click()
  await page.getByRole('button', { name: 'Run & export' }).click()
  const dialog = page.getByRole('dialog')
  await dialog.getByRole('button', { name: 'Export files' }).click()
  return dialog
}

/** KickAss preview, then a .bin tab's "Show KickAss code" block. */
async function checkFormats(dialog: Locator, binTab: string) {
  await dialog.getByRole('button', { name: 'KickAss' }).click()
  await expectCodeInside(dialog)
  await dialog.getByRole('button', { name: binTab, exact: true }).click()
  await dialog.getByLabel('Show KickAss code to import the .bin').check()
  await expectCodeInside(dialog)
}

for (const viewport of [
  { width: 1200, height: 752 }, // the tablet
  { width: 640, height: 480 }, // the Retroid Nova
]) {
  test.describe(`${viewport.width}×${viewport.height}`, () => {
    test.use({ viewport })

    test('charset export code stays inside the dialog', async ({ page }) => {
      await createProject(page, LONG_NAME)
      await checkFormats(await openExport(page, 'Charset 1'), 'Chars .bin')
    })

    test('map export code stays inside the dialog', async ({ page }) => {
      await createProject(page, LONG_NAME)
      await checkFormats(await openExport(page, 'Map 1'), 'Map .bin')
    })

    test('sprite export code stays inside the dialog', async ({ page }) => {
      await createProject(page, LONG_NAME)
      await checkFormats(await openExport(page, 'Sprites 1'), '.bin')
    })
  })
}
