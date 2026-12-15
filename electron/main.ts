/**
 * The desktop app (Windows, macOS, Linux): the web build in an Electron
 * window. scripts/release.sh builds it (see docs/release.md, Desktop).
 *
 * The app is served from app://c64-pad/, always the same origin, because
 * projects live in IndexedDB, which belongs to the origin: a different one
 * would show an empty My Projects. Free and Pro share one data folder, so
 * moving to Pro keeps your projects, as on Android.
 */
import { existsSync, readFileSync, statSync } from 'node:fs'
import { dirname, extname, join, normalize, sep } from 'node:path'
import { pathToFileURL } from 'node:url'
import { BrowserWindow, app, nativeTheme, net, protocol, shell } from 'electron'
import { installAuth } from './auth.js'

const SCHEME = 'app'
const ORIGIN = `${SCHEME}://c64-pad`
/** The web build, copied beside this file by the release script. */
const ROOT = join(import.meta.dirname, 'web')
const ICON = join(import.meta.dirname, 'icon.png')
const PRELOAD = join(import.meta.dirname, 'preload.cjs')

protocol.registerSchemesAsPrivileged([
  {
    scheme: SCHEME,
    privileges: { standard: true, secure: true, supportFetchAPI: true },
  },
])

// One data folder for both editions (projects, settings). Tests pass their
// own in C64PAD_USER_DATA, so they never see real projects.
app.setPath(
  'userData',
  process.env.C64PAD_USER_DATA ?? join(app.getPath('appData'), 'C64-Pad'),
)

/**
 * Ubuntu 24.04 and later stop Chromium's sandbox from starting unless its
 * chrome-sandbox helper is setuid root, which an unpacked download can't
 * be: the app wouldn't open at all. Only then, run without the sandbox. The
 * window only ever shows the app's own files; links go to the browser.
 */
function linuxSandboxBlocked(): boolean {
  if (process.platform !== 'linux') return false
  try {
    const flag = '/proc/sys/kernel/apparmor_restrict_unprivileged_userns'
    if (readFileSync(flag, 'utf8').trim() !== '1') return false
  } catch {
    return false
  }
  try {
    const helper = statSync(join(dirname(process.execPath), 'chrome-sandbox'))
    return !(helper.uid === 0 && helper.mode & 0o4000)
  } catch {
    return true
  }
}
if (linuxSandboxBlocked()) app.commandLine.appendSwitch('no-sandbox')

/** A file of the web build, or index.html for an app route. */
function resolve(url: string): string | null {
  const path = normalize(join(ROOT, decodeURIComponent(new URL(url).pathname)))
  if (path !== ROOT && !path.startsWith(ROOT + sep)) return null
  if (existsSync(path) && statSync(path).isFile()) return path
  // Routes (/projects/…) have no extension; a missing asset is a 404.
  return extname(path) ? null : join(ROOT, 'index.html')
}

function open() {
  const win = new BrowserWindow({
    width: 1280,
    height: 800,
    minWidth: 800,
    minHeight: 560,
    title: 'C64-Pad',
    icon: ICON,
    autoHideMenuBar: true,
    // The desk colour, so the window doesn't flash before the app draws.
    backgroundColor: nativeTheme.shouldUseDarkColors ? '#121210' : '#e9e7df',
    webPreferences: { contextIsolation: true, sandbox: true, preload: PRELOAD },
  })
  // Links out (the Pro page, help) open in the system browser.
  win.webContents.setWindowOpenHandler(({ url }) => {
    if (/^https?:\/\//.test(url)) void shell.openExternal(url)
    return { action: 'deny' }
  })
  win.webContents.on('will-navigate', (event, url) => {
    if (url.startsWith(ORIGIN + '/')) return
    event.preventDefault()
    if (/^https?:\/\//.test(url)) void shell.openExternal(url)
  })
  void win.loadURL(ORIGIN + '/')
  return win
}

// One window: two copies would both write the same projects.
if (!app.requestSingleInstanceLock()) {
  app.quit()
} else {
  let win: BrowserWindow | null = null
  app.on('second-instance', () => {
    if (!win) return
    if (win.isMinimized()) win.restore()
    win.focus()
  })
  void app.whenReady().then(() => {
    protocol.handle(SCHEME, (request) => {
      const path = resolve(request.url)
      return path
        ? net.fetch(pathToFileURL(path).toString())
        : new Response('Not found', { status: 404 })
    })
    installAuth(ORIGIN)
    win = open()
    // macOS: clicking the Dock icon with no window open opens one.
    app.on('activate', () => {
      if (BrowserWindow.getAllWindows().length === 0) win = open()
    })
  })
  app.on('window-all-closed', () => {
    if (process.platform !== 'darwin') app.quit()
  })
}
