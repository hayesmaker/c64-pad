/** Set by vite.config.ts (and vitest.config.ts) from package.json. */
declare const __APP_VERSION__: string

interface ImportMetaEnv {
  /** "free" or "pro" (default pro); see src/edition.ts */
  readonly VITE_EDITION?: string
  /** "0" leaves Run on C64 out of the build */
  readonly VITE_RUN_ON_C64?: string
  /** The itch.io page, for the Free edition's "Get Pro" button */
  readonly VITE_PRO_URL?: string
  /** "itch": hash routes and relative assets, for itch.io */
  readonly VITE_WEB_TARGET?: string
}
