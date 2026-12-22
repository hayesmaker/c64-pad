import { expect, test } from '@playwright/test'
import { createProject } from './helpers'
import type { Locator, Page } from '@playwright/test'

/** A finger on part of an element (0-1 across it), held for `ms`. */
async function touch(page: Page, on: Locator, across: number, ms = 0) {
  const box = (await on.boundingBox())!
  const x = box.x + box.width * across
  const y = box.y + box.height / 2
  const cdp = await page.context().newCDPSession(page)
  await cdp.send('Input.dispatchTouchEvent', {
    type: 'touchStart',
    touchPoints: [{ x, y }],
  })
  await page.waitForTimeout(ms)
  await cdp.send('Input.dispatchTouchEvent', {
    type: 'touchEnd',
    touchPoints: [],
  })
}

test.describe('by touch', () => {
  test.use({ hasTouch: true, viewport: { width: 1066, height: 668 } })

  test('tapping a number steps it; only holding it opens the keyboard', async ({
    page,
  }) => {
    await createProject(page, 'Steppers')
    await page.getByRole('link', { name: 'Map 1' }).click()
    await page.getByRole('button', { name: /^Place sprites/ }).click()
    const x = page.getByRole('textbox', { name: 'Sprite offset x' })
    const plus = page.getByRole('button', { name: 'Sprite offset x plus 1' })
    await expect(x).toHaveValue('0')

    // A near miss counts as the button beside it.
    for (let i = 0; i < 3; i++) await touch(page, x, 0.9)
    await expect(x).toHaveValue('3')
    await touch(page, x, 0.1)
    await expect(x).toHaveValue('2')
    await touch(page, plus, 0.5)
    await expect(x).toHaveValue('3')
    await expect(x).not.toBeFocused()

    // A held button goes on until it's let go, and doesn't step once more.
    await touch(page, plus, 0.5, 1000)
    const after = Number(await x.inputValue())
    expect(after).toBeGreaterThan(5)
    await page.waitForTimeout(300)
    await expect(x).toHaveValue(String(after))
    await expect(x).not.toBeFocused()

    // Hold the number to type.
    await touch(page, x, 0.5, 700)
    await expect(x).toBeFocused()
    await expect(x).toHaveValue(String(after))
    await page.keyboard.type('-12')
    await page.keyboard.press('Enter')
    await expect(x).not.toBeFocused()
    await expect(x).toHaveValue('-12')
    await touch(page, x, 0.9)
    await expect(x).toHaveValue('-11')
    await expect(x).not.toBeFocused()
  })
})

test('with a mouse, click a number to type', async ({ page }) => {
  await createProject(page, 'Steppers')
  await page.getByRole('link', { name: 'Map 1' }).click()
  await page.getByRole('button', { name: /^Place sprites/ }).click()
  const y = page.getByRole('textbox', { name: 'Sprite offset y' })
  const box = (await y.boundingBox())!
  await page.mouse.click(box.x + box.width / 2, box.y + box.height / 2)
  await expect(y).toBeFocused()
  await page.keyboard.type('7')
  await expect(y).toHaveValue('7')
  await page.getByRole('button', { name: 'Sprite offset y minus 1' }).click()
  await expect(y).toHaveValue('6')
  await page
    .getByRole('button', { name: 'Sprite offset y minus 1' })
    .press('Enter')
  await expect(y).toHaveValue('5')
})

test('the keyboard opening keeps the field being typed in', async ({
  page,
}) => {
  await page.setViewportSize({ width: 1066, height: 668 })
  await createProject(page, 'Keyboard')
  await page.getByRole('link', { name: 'Map 1' }).click()
  await page.getByRole('button', { name: /^Place sprites/ }).click()
  const y = page.getByRole('textbox', { name: 'Sprite offset y' })
  // Only in the full layout's panel.
  const mapSize = page.getByText(/^Map size/)
  await expect(mapSize).toBeVisible()
  await y.focus()
  // What Android does to the page: less height, the same width.
  await page.setViewportSize({ width: 1066, height: 376 })
  await expect(y).toBeFocused()
  await expect(y).toBeInViewport({ ratio: 1 })
  // The page itself stays put.
  await expect(
    page.getByRole('button', { name: 'Undo', exact: true }),
  ).toBeInViewport({ ratio: 1 })
  await page.waitForTimeout(300)
  await page.keyboard.type('-9')
  await expect(y).toHaveValue('-9')
  await expect(mapSize).toBeAttached()

  // Closed with Back: done typing.
  await page.setViewportSize({ width: 1066, height: 668 })
  await expect(y).not.toBeFocused()

  // Not typing: a window that small gets the compact layout.
  await page.setViewportSize({ width: 1066, height: 376 })
  await expect(mapSize).toBeHidden()
})
