/**
 * The desktop app's additions (electron/preload.cts): null in the browser and
 * on Android.
 */
export interface DesktopBridge {
  /**
   * Open a sign-in page in the system browser; resolves with the query string
   * the provider sent back to `${DESKTOP_AUTH_ORIGIN}${path}`, or null if the
   * sign-in was cancelled.
   */
  authorize: (url: string, path: string) => Promise<string | null>
  /** A form POST without CORS, to Google's token endpoints only. */
  post: (url: string, body: string) => Promise<{ status: number; text: string }>
}

export const desktop: DesktopBridge | null =
  (globalThis as { c64padDesktop?: DesktopBridge }).c64padDesktop ?? null

/** Where sign-ins return to on the desktop (electron/auth.ts). */
export const DESKTOP_AUTH_ORIGIN = 'http://127.0.0.1:53064'

/** An error from the bridge, without Electron's "Error invoking…" prefix. */
export function desktopErrorMessage(e: unknown): string {
  const message = e instanceof Error ? e.message : String(e)
  return message.replace(
    /^Error invoking remote method '[^']*': (Error: )?/,
    '',
  )
}
