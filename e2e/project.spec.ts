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

  // Importing a project that's already on the device makes a copy.
  await page.goto('/')
  await page.locator('input[type="file"]').setInputFiles(file)
  await expect(
    page.getByRole('heading', { name: 'Project Worksheet' }),
  ).toBeVisible()
  await expect(page.getByLabel('Project name')).toHaveValue(
    'Round Trip (imported)',
  )
  await expect(page.getByLabel('Program')).toHaveValue('Test game')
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
