/**
 * What the desktop app adds to the page: window.c64padDesktop (typed in
 * src/platform/desktop.ts). CommonJS, as sandboxed preloads must be.
 */
import { contextBridge, ipcRenderer } from 'electron'

contextBridge.exposeInMainWorld('c64padDesktop', {
  authorize: (url: string, path: string): Promise<string | null> =>
    ipcRenderer.invoke('c64pad:authorize', url, path),
  post: (
    url: string,
    body: string,
  ): Promise<{ status: number; text: string }> =>
    ipcRenderer.invoke('c64pad:post', url, body),
})
