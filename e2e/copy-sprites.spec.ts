import { expect, test } from '@playwright/test'
import { createProject } from './helpers'

test('sprites are copied to a new set, then to an existing one', async ({
  page,
}) => {
  await createProject(page, 'Copy sprites')
  await page.getByRole('link', { name: 'Sprites 1' }).click()
  const strip = page.getByRole('button', { name: /^Sprite \d+, / })
  await page.getByRole('button', { name: 'Add', exact: true }).click()
  await page.getByRole('button', { name: 'Add', exact: true }).click()
  await expect(strip).toHaveCount(3)

  const open = async () => {
    await page.getByRole('button', { name: 'Sprite actions' }).click()
    await page.getByRole('menuitem', { name: 'Copy to another set…' }).click()
  }
  const dialog = page.getByRole('dialog', { name: 'Copy to another set' })
  const switchTo = async (name: string) => {
    await page.getByLabel('Sprite set', { exact: true }).click()
    await page.getByRole('option', { name, exact: true }).click()
    await expect(page.getByLabel('Sprite set', { exact: true })).toHaveText(
      name,
    )
  }

  // The sprite being edited is chosen; add another. No other set yet.
  await open()
  await expect(dialog.getByLabel('Copy to', { exact: true })).toContainText(
    'New sprite set (Sprites 2)',
  )
  await expect(dialog.getByRole('button', { pressed: true })).toHaveCount(1)
  await dialog.getByRole('button', { name: 'Sprite 0, Sprite 0' }).click()
  await dialog.getByRole('button', { name: 'Copy 2 sprites' }).click()
  await expect(page.getByText('Copied 2 sprites to Sprites 2')).toBeVisible()
  await expect(strip).toHaveCount(3)
  await switchTo('Sprites 2')
  await expect(strip).toHaveCount(2)

  // Back the other way, into a set that exists.
  await open()
  await dialog.getByRole('button', { name: 'All' }).click()
  await dialog.getByRole('button', { name: 'Copy 2 sprites' }).click()
  await switchTo('Sprites 1')
  await expect(strip).toHaveCount(5)
  await expect(strip.nth(3)).toHaveAttribute('aria-current', 'true')
  await page.getByRole('button', { name: 'Undo' }).click()
  await expect(strip).toHaveCount(3)
})
