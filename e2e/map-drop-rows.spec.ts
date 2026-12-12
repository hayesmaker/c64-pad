import { expect, test } from '@playwright/test'
import { createProject } from './helpers'

test('Drop row takes out a row and moves the rows above down', async ({
  page,
}) => {
  await createProject(page, 'Drop rows')
  await page.getByRole('link', { name: 'Map 1' }).click()

  const map = page.getByRole('img', { name: 'Map Map 1, 40 by 25 characters' })
  await expect(map).toBeVisible()
  const box = (await map.boundingBox())!
  const spot = (x: number, y: number) => ({
    x: box.x + ((x + 0.5) * box.width) / 40,
    y: box.y + ((y + 0.5) * box.height) / 25,
  })
  const click = (x: number, y: number) =>
    page.mouse.click(spot(x, y).x, spot(x, y).y)
  const readout = page.locator('dd')
  async function codeAt(x: number, y: number) {
    await page.mouse.move(spot(x, y).x, spot(x, y).y)
    await expect(readout.first()).toHaveText(`x ${x}, y ${y}`)
  }

  // The brush char ($01) at 3, 0 and 3, 5.
  await click(3, 0)
  await click(3, 5)

  // Select a cell on row 5 and drop the row.
  await page.getByRole('button', { name: /^Select an area/ }).click()
  await click(10, 5)
  await page.getByRole('button', { name: 'Drop row', exact: true }).click()

  // The map keeps its size; row 0's char moved to row 1, row 5's is gone.
  await expect(
    page.getByRole('button', { name: /Resize map, now 40 by 25/ }),
  ).toBeVisible()
  await codeAt(3, 1)
  await expect(page.getByText(/^\$01 · /)).toBeVisible()
  await codeAt(3, 0)
  await expect(page.getByText(/^\$01 · /)).toBeHidden()
  await codeAt(3, 5)
  await expect(page.getByText(/^\$01 · /)).toBeHidden()

  // Undo puts it all back.
  await page.getByRole('button', { name: 'Undo', exact: true }).click()
  await codeAt(3, 5)
  await expect(page.getByText(/^\$01 · /)).toBeVisible()
  await codeAt(3, 0)
  await expect(page.getByText(/^\$01 · /)).toBeVisible()
})
