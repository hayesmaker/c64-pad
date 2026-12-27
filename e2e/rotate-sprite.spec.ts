import { expect, test } from '@playwright/test'
import { createProject } from './helpers'

test('a sprite is rotated by an angle, as one undo step', async ({ page }) => {
  await createProject(page, 'Rotate')
  await page.getByRole('link', { name: 'Sprites 1' }).click()
  await page.getByRole('button', { name: 'Single colour' }).click()
  const undo = page.getByRole('button', { name: 'Undo' })
  const invert = page.getByRole('button', { name: 'Invert' })
  await invert.click() // fills the sprite
  const bytes = () => page.getByLabel(/^Sprite data bytes/).innerText()
  const full = await bytes()

  await page.getByRole('button', { name: 'Rotate…' }).click()
  const dialog = page.getByRole('dialog', { name: 'Rotate sprite' })
  await expect(dialog.getByText('Angle: 90°')).toBeVisible()
  await expect(dialog.getByText(/goes off the edge/)).toBeVisible()
  await dialog.getByRole('button', { name: 'Turn 45° left' }).click()
  await expect(dialog.getByText('Angle: 45°')).toBeVisible()
  await dialog.getByRole('button', { name: 'Turn 45° right' }).click()
  await dialog.getByRole('button', { name: 'Rotate', exact: true }).click()
  await expect(dialog).toHaveCount(0)
  expect(await bytes()).not.toBe(full)
  await undo.click()
  expect(await bytes()).toBe(full)
})
