import { readFile } from 'node:fs/promises'
import { expect, test } from '@playwright/test'
import { createProject, waitForAutosave } from './helpers'

test('Place sprites puts sprites on the map, moves and removes them', async ({
  page,
}) => {
  await createProject(page, 'Enemies')
  await page.getByRole('link', { name: 'Map 1' }).click()

  const map = page.getByRole('img', { name: 'Map Map 1, 40 by 25 characters' })
  await expect(map).toBeVisible()
  const box = (await map.boundingBox())!
  const spot = (x: number, y: number) =>
    [
      box.x + ((x + 0.5) * box.width) / 40,
      box.y + ((y + 0.5) * box.height) / 25,
    ] as const
  const click = (x: number, y: number) => page.mouse.click(...spot(x, y))
  const bar = page.getByRole('toolbar', { name: 'Placed sprite' })

  await page.getByRole('button', { name: /^Place sprites/ }).click()
  await expect(
    page.getByRole('button', { name: 'Place Sprite 0' }),
  ).toHaveAttribute('aria-pressed', 'true')
  await expect(page.getByText('No sprites on this map yet.')).toBeVisible()

  // Tap free cells: a sprite each, the last one selected.
  await click(4, 6)
  await expect(bar).toContainText('x 4, y 6')
  await click(20, 12)
  await expect(bar).toContainText('x 20, y 12')
  await expect(page.getByText(/^2 on this map/)).toBeVisible()

  // Any cell it covers selects it, and drags it by that cell.
  await page.mouse.move(...spot(6, 8))
  await page.mouse.down()
  await expect(page.getByText(/^2 on this map/)).toBeVisible()
  await page.mouse.move(...spot(11, 9), { steps: 5 })
  await page.mouse.up()
  await expect(bar).toContainText('x 9, y 7')

  // The whole drag is one undo step.
  await page.getByRole('button', { name: 'Undo', exact: true }).click()
  await expect(bar).toContainText('x 4, y 6')
  await page.getByRole('button', { name: 'Redo', exact: true }).click()

  // It follows a dropped row under it.
  await page.getByRole('button', { name: /^Select an area/ }).click()
  await expect(bar).toBeHidden()
  await click(30, 10)
  await page.getByRole('button', { name: 'Drop row', exact: true }).click()
  await page.getByRole('button', { name: /^Place sprites/ }).click()
  await click(9, 8)
  await expect(bar).toContainText('x 9, y 8')

  await page.keyboard.press('Delete')
  await expect(page.getByText(/^1 on this map/)).toBeVisible()
  await expect(bar).toBeHidden()

  // Saved with the project.
  await waitForAutosave(page)
  await page.reload()
  await page.getByRole('button', { name: /^Place sprites/ }).click()
  await expect(page.getByText(/^1 on this map/)).toBeVisible()
  await click(21, 13)
  await expect(bar).toContainText('x 20, y 12')
  await bar.getByRole('button', { name: 'Remove' }).click()
  await expect(page.getByText('No sprites on this map yet.')).toBeVisible()
})

test('the tool rail folds what does not fit, and never runs off', async ({
  page,
}) => {
  await createProject(page, 'Rail')
  await page.getByRole('link', { name: 'Map 1' }).click()
  const rail = page.getByRole('toolbar', { name: 'Map tools' })
  const more = rail.getByRole('button', { name: 'More tools' })
  for (const height of [900, 720, 668, 640, 610]) {
    await page.setViewportSize({ width: 1066, height })
    await expect
      .poll(async () => {
        const last = (await rail.getByRole('button').last().boundingBox())!
        const box = (await rail.boundingBox())!
        return last.y + last.height <= box.y + box.height + 0.5
      })
      .toBe(true)
  }
  await more.click()
  await page.getByRole('menuitemcheckbox', { name: 'Grid lines' }).click()
  await page.setViewportSize({ width: 1066, height: 900 })
  await expect(more).toBeHidden()
  await expect(
    rail.getByRole('button', { name: 'Grid lines' }),
  ).toHaveAttribute('aria-pressed', 'false')
})

test('Run on C64 brings the placed sprites along', async ({ page }) => {
  await createProject(page, 'Run sprites')
  await page.getByRole('link', { name: 'Map 1' }).click()
  await page.getByRole('button', { name: /^Place sprites/ }).click()
  await page.getByRole('img', { name: /^Map Map 1/ }).click()
  await expect(page.getByText(/^1 on this map/)).toBeVisible()
  await page.getByRole('button', { name: 'Run & export' }).click()
  await expect(page.getByText(/With its placed sprites/)).toBeVisible()
  await page.getByRole('button', { name: 'Run', exact: true }).click()
  const download = page.waitForEvent('download')
  await page.getByRole('button', { name: /Save \.prg/ }).click()
  const prg = await readFile(await (await download).path())
  const at = (address: number) => prg[2 + address - 0x0801]
  expect(at(0x0c00 + 26)).toBe(1) // the viewer shows sprites
  expect(at(0x17c0)).toBe(1) // one of them
})

test('the sprite offset is for the whole project and is saved', async ({
  page,
}) => {
  await createProject(page, 'Offsets')
  await page.getByRole('link', { name: 'Map 1' }).click()
  await page.getByRole('button', { name: /^Place sprites/ }).click()
  await page.getByRole('img', { name: /^Map Map 1/ }).click()
  const y = page.getByRole('textbox', { name: 'Sprite offset y' })
  await expect(y).toHaveValue('0')
  await page.getByRole('button', { name: 'Sprite offset y minus 1' }).click()
  await expect(y).toHaveValue('-1')
  await page.getByRole('textbox', { name: 'Sprite offset x' }).fill('5')
  await waitForAutosave(page)
  await page.reload()
  await page.getByRole('button', { name: /^Place sprites/ }).click()
  await expect(y).toHaveValue('-1')

  // And Run on C64 uses it: 5 right, and 1 up is a row up and 7 down.
  await page.getByRole('button', { name: 'Run & export' }).click()
  await page.getByRole('button', { name: 'Run', exact: true }).click()
  const download = page.waitForEvent('download')
  await page.getByRole('button', { name: /Save \.prg/ }).click()
  const prg = await readFile(await (await download).path())
  const at = (address: number) => prg[2 + address - 0x0801]
  expect([at(0x17c3), at(0x17c4)]).toEqual([24 + 5, 53 + 7])
})
