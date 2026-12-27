import { readFile } from 'node:fs/promises'
import { expect, test } from '@playwright/test'
import { createProject, waitForAutosave } from './helpers'

test('a new project starts with a sprite set, a charset and a map', async ({
  page,
}) => {
  await createProject(page, 'Star Patrol')
  await expect(page.getByRole('link', { name: 'Sprites 1' })).toBeVisible()
  await expect(page.getByRole('link', { name: 'Charset 1' })).toBeVisible()
  await expect(page.getByRole('link', { name: 'Map 1' })).toBeVisible()
  await expect(page.getByLabel('Project name')).toHaveValue('Star Patrol')
})

test('switching the palette recolours the project, and is saved', async ({
  page,
}) => {
  await createProject(page, 'Palettes')
  const screenColour = () =>
    page.evaluate(() =>
      document.documentElement.style.getPropertyValue('--c64-screen'),
    )
  expect(await screenColour()).toBe('#1a0c92') // C64HQ blue, the default

  await page.getByLabel('Colour palette').click()
  await page.getByRole('option', { name: /VICE/ }).click()
  await expect.poll(screenColour).toBe('#211bae') // VICE blue

  await waitForAutosave(page)
  await page.reload()
  await expect(page.getByLabel('Colour palette')).toContainText('VICE')
  expect(await screenColour()).toBe('#211bae')
})

test('a project exports to .c64pad and imports back', async ({ page }) => {
  await createProject(page, 'Round Trip')
  await page.getByLabel('Program').fill('Test game')

  const downloading = page.waitForEvent('download')
  await page.getByRole('button', { name: 'Transfer' }).click()
  await page.getByRole('button', { name: /^Export/ }).click()
  const download = await downloading
  expect(download.suggestedFilename()).toBe('Round-Trip.c64pad')
  const file = await download.path()

  // The device already has this version: it just opens.
  await page.goto('/')
  await page.locator('input[type="file"]').setInputFiles(file)
  await expect(
    page.getByRole('heading', { name: 'Project Worksheet' }),
  ).toBeVisible()
  await expect(page.getByLabel('Project name')).toHaveValue('Round Trip')
  await expect(page.getByLabel('Program')).toHaveValue('Test game')
  await page.goto('/')
  await expect(page.getByRole('listitem')).toHaveCount(1)
})

test('a project edited on another device replaces the one here', async ({
  page,
}) => {
  await createProject(page, 'Traveller')
  await waitForAutosave(page)
  const downloading = page.waitForEvent('download')
  await page.getByRole('button', { name: 'Transfer' }).click()
  await page.getByRole('button', { name: /^Export/ }).click()
  const text = await readFile(await (await downloading).path(), 'utf8')
  /** The file as the 3DS saves it: a new date, the history as it was. */
  const edited = (notes: string, minutes: number) => {
    const file = JSON.parse(text)
    file.project.notes = notes
    file.project.updatedAt = new Date(
      Date.parse(file.project.updatedAt) + minutes * 60_000,
    ).toISOString()
    return {
      name: 'Traveller.c64pad',
      mimeType: 'application/json',
      buffer: Buffer.from(JSON.stringify(file)),
    }
  }
  const input = page.locator('input[type="file"]')
  const dialog = page.getByRole('alertdialog', { name: /^Replace “Traveller”/ })
  const worksheet = page.getByRole('heading', { name: 'Project Worksheet' })

  // Unchanged here since the export: safe to replace.
  await page.goto('/')
  await input.setInputFiles(edited('from the 3DS', 5))
  await expect(dialog).toContainText("carries on from this device's version")
  await dialog.getByRole('button', { name: 'Replace' }).click()
  await expect(worksheet).toBeVisible()
  await expect(page.getByText('from the 3DS')).toBeVisible()
  await page.goto('/')
  await expect(page.getByRole('listitem')).toHaveCount(1)

  // Another file from the same export doesn't have those changes: it warns.
  await input.setInputFiles(edited('somewhere else', 9))
  await expect(dialog).toContainText('may have changes')
  await dialog.getByRole('button', { name: 'Cancel' }).click()
  await expect(page.getByRole('listitem')).toHaveCount(1)
  await input.setInputFiles(edited('somewhere else', 9))
  await dialog.getByRole('button', { name: 'Keep both' }).click()
  await expect(page.getByLabel('Project name')).toHaveValue(
    'Traveller (imported)',
  )

  // The copy can go back into the original afterwards.
  await page.goto('/')
  await expect(page.getByRole('listitem')).toHaveCount(2)
  await page
    .getByRole('button', { name: 'Actions for Traveller (imported)' })
    .click()
  await page
    .getByRole('menuitem', { name: 'Replace “Traveller” with this…' })
    .click()
  await dialog.getByRole('button', { name: 'Replace' }).click()
  await expect(worksheet).toBeVisible()
  await expect(page.getByLabel('Project name')).toHaveValue('Traveller')
  await expect(page.getByText('somewhere else')).toBeVisible()
  await page.goto('/')
  await expect(page.getByRole('listitem')).toHaveCount(1)
})

test('Transfer gathers the import and export options', async ({ page }) => {
  await page.goto('/')
  await page.getByRole('button', { name: 'Transfer' }).click()
  const picking = page.waitForEvent('filechooser')
  await page.getByRole('button', { name: /^Import/ }).click()
  await picking
  await expect(page.getByRole('dialog', { name: 'Transfer' })).toHaveCount(0)

  await createProject(page, 'Options')
  await page.getByRole('button', { name: 'Transfer' }).click()
  const dialog = page.getByRole('dialog', { name: 'Transfer' })
  await expect(dialog.getByRole('button')).toHaveText([
    /^Import Aseprite/,
    /^Import CharPad/,
    /^Import Koala/,
    /^From project/,
    /^Export/,
    'Close',
  ])
  const pickingAseprite = page.waitForEvent('filechooser')
  await dialog.getByRole('button', { name: /^Import Aseprite/ }).click()
  await pickingAseprite

  await page.getByRole('button', { name: 'Transfer' }).click()
  const pickingCharpad = page.waitForEvent('filechooser')
  await dialog.getByRole('button', { name: /^Import CharPad/ }).click()
  await pickingCharpad

  await page.getByRole('button', { name: 'Transfer' }).click()
  const pickingKoala = page.waitForEvent('filechooser')
  await dialog.getByRole('button', { name: /^Import Koala/ }).click()
  await pickingKoala
})
