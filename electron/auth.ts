/**
 * Cloud sign-in for the desktop app. Google and Dropbox can't send a sign-in
 * back to app://c64-pad, so the sign-in page opens in the system browser and
 * returns to a server on this computer (127.0.0.1:53064), only while a
 * sign-in is waiting. The address is registered with Google (Desktop
 * client: any loopback port) and Dropbox (exact redirect URIs).
 */
import { createServer } from 'node:http'
import { BrowserWindow, ipcMain, net, shell } from 'electron'
import type { Server } from 'node:http'

export const AUTH_PORT = 53064

/** Where sign-in pages may be opened. */
const SIGN_IN_HOSTS = new Set(['accounts.google.com', 'www.dropbox.com'])
/** Where the app may POST without CORS (Google's token endpoints). */
const POST_URLS = new Set([
  'https://oauth2.googleapis.com/token',
  'https://oauth2.googleapis.com/revoke',
])
/** A sign-in left open in the browser is given up after this. */
const WAIT_MS = 10 * 60 * 1000

let pending: { server: Server; cancel: () => void } | null = null

function page(title: string, text: string) {
  return `<!doctype html><meta charset="utf-8"><title>${title}</title>
<body style="font:16px system-ui,sans-serif;background:#e9e7df;color:#2b2b28;display:grid;place-items:center;height:100vh;margin:0">
<div style="background:#fdfcf8;border:1.5px solid #8f8d86;border-radius:10px;padding:28px 36px;max-width:420px">
<h1 style="font-weight:300;font-size:26px;margin:0 0 10px">${title}</h1><p style="margin:0">${text}</p></div>`
}

/**
 * Open `url` in the browser and wait for the provider to send it back to
 * http://127.0.0.1:53064<path>. Resolves with that request's query string,
 * or null if cancelled (another sign-in started, or it timed out).
 */
function authorize(window: BrowserWindow | null, url: string, path: string) {
  pending?.cancel()
  return new Promise<string | null>((resolve, reject) => {
    let timer: NodeJS.Timeout | undefined
    const server = createServer((req, res) => {
      const at = new URL(req.url ?? '/', `http://127.0.0.1:${AUTH_PORT}`)
      if (at.pathname !== path) {
        res.writeHead(404).end()
        return
      }
      res.writeHead(200, { 'Content-Type': 'text/html; charset=utf-8' })
      res.end(
        at.searchParams.has('error')
          ? page(
              'Not signed in',
              'You can close this tab and go back to C64-Pad.',
            )
          : page('Signed in', 'You can close this tab and go back to C64-Pad.'),
      )
      finish(at.search)
      if (window && !window.isDestroyed()) {
        if (window.isMinimized()) window.restore()
        window.focus()
      }
    })
    const finish = (search: string | null) => {
      clearTimeout(timer)
      if (pending?.server === server) pending = null
      server.close()
      resolve(search)
    }
    pending = { server, cancel: () => finish(null) }
    server.once('error', (e: NodeJS.ErrnoException) => {
      if (pending?.server === server) pending = null
      reject(
        new Error(
          e.code === 'EADDRINUSE'
            ? `Port ${AUTH_PORT} is in use by another program, so sign-in can't finish. Close it and try again.`
            : `Sign-in couldn't start (${e.message}).`,
        ),
      )
    })
    server.listen(AUTH_PORT, '127.0.0.1', () => {
      timer = setTimeout(() => finish(null), WAIT_MS)
      void shell.openExternal(url)
    })
  })
}

/** Register the IPC calls behind window.c64padDesktop (preload.cts). */
export function installAuth(origin: string) {
  const fromApp = (frameUrl: string | undefined) =>
    !!frameUrl && frameUrl.startsWith(origin + '/')

  ipcMain.handle('c64pad:authorize', (event, url: unknown, path: unknown) => {
    if (!fromApp(event.senderFrame?.url)) throw new Error('Not allowed')
    if (typeof url !== 'string' || typeof path !== 'string')
      throw new Error('Bad sign-in request')
    const target = new URL(url)
    if (target.protocol !== 'https:' || !SIGN_IN_HOSTS.has(target.host))
      throw new Error('Not a sign-in page C64-Pad knows')
    if (!/^\/[a-z-]+$/.test(path)) throw new Error('Bad sign-in path')
    return authorize(BrowserWindow.fromWebContents(event.sender), url, path)
  })

  ipcMain.handle('c64pad:post', async (event, url: unknown, body: unknown) => {
    if (!fromApp(event.senderFrame?.url)) throw new Error('Not allowed')
    if (typeof url !== 'string' || typeof body !== 'string')
      throw new Error('Bad request')
    if (!POST_URLS.has(url)) throw new Error('Not an address C64-Pad posts to')
    const res = await net.fetch(url, {
      method: 'POST',
      headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
      body,
    })
    return { status: res.status, text: await res.text() }
  })
}
