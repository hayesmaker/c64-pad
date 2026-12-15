// electron-builder's afterPack hook: ad-hoc signs the macOS app before it's
// zipped. Without any signature, Apple Silicon Macs call the downloaded app
// "damaged" and offer only Move to Trash; with an ad-hoc one they show the
// usual unknown-developer steps (Open Anyway). Signing off a Mac needs
// rcodesign (https://github.com/indygreg/apple-platform-rs) on the PATH.
const { execFileSync } = require('node:child_process')
const { join } = require('node:path')

exports.default = function afterPack(context) {
  if (context.electronPlatformName !== 'darwin') return
  const app = join(
    context.appOutDir,
    `${context.packager.appInfo.productFilename}.app`,
  )
  try {
    execFileSync('rcodesign', ['--version'], { stdio: 'ignore' })
  } catch {
    console.warn(
      '\n*** rcodesign not found: the macOS app is NOT signed, and macOS will call it damaged ***\n',
    )
    return
  }
  execFileSync('rcodesign', ['sign', app], { stdio: 'inherit' })
}
