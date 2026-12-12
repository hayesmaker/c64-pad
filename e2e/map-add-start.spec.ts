import { expect, test } from '@playwright/test'
import { createProject } from './helpers'

test('cells added at the start move the content, its pins and the view', async ({
  page,
}) => {
  await createProject(page, 'Add at start')
  await page.getByRole('link', { name: 'Map 1' }).click()

  await expect(
    page.getByRole('heading', { name: 'Screen Worksheet' }),
  ).toBeVisible()

  // Paint the brush char ($01) at column 2, row 1 and pin it at 10, 3.
  const map = page.getByRole('img', { name: 'Map Map 1, 40 by 25 characters' })
  await expect(map).toBeVisible()
  const box = (await map.boundingBox())!
  const cw = box.width / 40
  const ch = box.height / 25
  const spot = (x: number, y: number) => ({
    x: box.x + (x + 0.5) * cw,
    y: box.y + (y + 0.5) * ch,
  })
  const click = (x: number, y: number) =>
    page.mouse.click(spot(x, y).x, spot(x, y).y)
  const hover = (x: number, y: number) =>
    page.mouse.move(spot(x, y).x, spot(x, y).y)
  const readout = page.locator('dd')
  /**
   * The map cell under where (x, y) was on the 40 × 25 map: after a shift
   * the view can't always line up to the char (it stops at the map's edge),
   * so within a cell of (x + dx, y + dy).
   */
  async function expectNear(x: number, y: number, dx: number, dy: number) {
    await hover(x, y)
    const [cx, cy] = (await readout.first().innerText())
      .match(/\d+/g)!
      .map(Number)
    expect(Math.abs(cx - (x + dx))).toBeLessThanOrEqual(1)
    expect(Math.abs(cy - (y + dy))).toBeLessThanOrEqual(1)
    // Then onto the cell itself: the painted char moved there.
    await hover(x + (x + dx - cx), y + (y + dy - cy))
    await expect(readout.first()).toHaveText(`x ${x + dx}, y ${y + dy}`)
    await expect(page.getByText(/^\$01 · /)).toBeVisible()
  }
  await click(2, 1)
  await expect(
    page.getByRole('button', { name: 'Undo', exact: true }),
  ).toBeEnabled()
  await page.getByRole('button', { name: /^Pin for char tracing/ }).click()
  await click(10, 3)
  await expect(page.getByText('Pinned $01 at column 10, row 3')).toBeVisible()

  // A screen to the left: the painted cell is now column 42, still in view
  // where it was.
  await page.getByRole('button', { name: '← Left', exact: true }).click()
  await expect(
    page.getByRole('button', { name: /Resize map, now 80 by 25/ }),
  ).toBeVisible()
  await expectNear(2, 1, 40, 0)

  // The pin moved with it.
  await page.getByRole('link', { name: 'CHARS' }).click()
  await page.getByLabel('Character number').fill('1')
  const panel = page.getByRole('region', { name: 'Tracing from screens' })
  await expect(panel).toContainText('Pinned to Map 1 · 50,3')

  // Undo, after leaving the worksheet, moves it all back.
  await page.getByRole('link', { name: 'SCREEN' }).click()
  await page.getByRole('button', { name: 'Undo', exact: true }).click()
  await expect(
    page.getByRole('button', { name: /Resize map, now 40 by 25/ }),
  ).toBeVisible()
  await expectNear(2, 1, 0, 0)
  await page.getByRole('link', { name: 'CHARS' }).click()
  await page.getByLabel('Character number').fill('1')
  await expect(panel).toContainText('Pinned to Map 1 · 10,3')

  // The Resize dialog: content kept at the bottom right of 80 × 50.
  await page.getByRole('link', { name: 'SCREEN' }).click()
  await page.getByRole('button', { name: /Resize map, now/ }).click()
  const dialog = page.getByRole('dialog')
  await dialog.getByRole('button', { name: 'Bottom right' }).click()
  await dialog.getByLabel('Width (chars)').fill('80')
  await dialog.getByLabel('Height (chars)').fill('50')
  await dialog.getByRole('button', { name: 'Resize' }).click()
  await expect(
    page.getByRole('button', { name: /Resize map, now 80 by 50/ }),
  ).toBeVisible()
  await expectNear(2, 1, 40, 25)
})
