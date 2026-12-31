import { chromium, expect, test } from '@playwright/test'
import { createProject } from './helpers'

// Cell edges only blend when the canvas is drawn by the GPU rasteriser.
// (Without a GPU this still passes, but proves less.)
test('no seams between chars with the grid lines off, at any display scale', async ({
  baseURL,
}) => {
  test.slow()
  const browser = await chromium.launch({
    channel: 'chromium',
    args: ['--ignore-gpu-blocklist', '--enable-gpu', '--use-angle=gl'],
  })
  for (const deviceScaleFactor of [1, 1.1, 1.25, 1.5, 1.75, 2.25, 2.625]) {
    const page = await browser.newPage({
      baseURL,
      deviceScaleFactor,
      viewport: { width: 1280, height: 900 },
    })
    await createProject(page, 'Seams')
    await page.getByRole('link', { name: 'Map 1' }).click()
    const map = page.getByRole('img', { name: /^Map Map 1/ })
    await page
      .getByRole('toolbar', { name: 'Map tools' })
      .getByRole('button', { name: 'Grid lines' })
      .click()
    /** Colours on the canvas; a blank map with no seams is only one. */
    const colours = () =>
      map.evaluate((el) => {
        const canvas = el as HTMLCanvasElement
        const { data } = canvas
          .getContext('2d')!
          .getImageData(0, 0, canvas.width, canvas.height)
        return new Set(new Uint32Array(data.buffer)).size
      })
    const box = (await map.boundingBox())!
    for (const wheel of [0, -130, -260]) {
      await page.mouse.move(box.x + box.width * 0.37, box.y + box.height * 0.41)
      if (wheel) await page.mouse.wheel(0, wheel)
      await page.mouse.move(0, 0) // no brush preview
      await expect
        .poll(colours, {
          message: `scale ${deviceScaleFactor}, wheel ${wheel}`,
        })
        .toBe(1)
    }
    await page.close()
  }
  await browser.close()
})
