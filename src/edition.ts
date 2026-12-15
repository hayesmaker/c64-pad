/**
 * Which build this is: the edition (Free or Pro), the version, and switches
 * for features an update may need to turn off. All are fixed at build time
 * (see `scripts/release.sh` and docs/release.md), so a feature that is off
 * is left out of the build, not just hidden.
 *
 *   VITE_EDITION=free|pro   default pro (development builds have everything)
 *   VITE_RUN_ON_C64=0       leaves out Run on C64 and the emulator's files
 */

export type Edition = 'free' | 'pro'

/* Outside Vite (the Amiga's fixture generator runs app code with jiti)
   there is no import.meta.env or __APP_VERSION__: a Pro development build. */
const env: Partial<ImportMetaEnv> =
  (import.meta as { env?: ImportMetaEnv }).env ?? {}

export const EDITION: Edition = env.VITE_EDITION === 'free' ? 'free' : 'pro'

/** From package.json, e.g. "1.0.0-rc.1". */
export const APP_VERSION: string =
  typeof __APP_VERSION__ === 'string' ? __APP_VERSION__ : 'dev'

/** "C64-Pad Free 1.0.0-rc.1" */
export const APP_TITLE = `C64-Pad ${EDITION === 'pro' ? 'Pro' : 'Free'} ${APP_VERSION}`

/**
 * Run on C64: the built-in emulator (c64-ready). Its own switch, apart from
 * the editions, so an update can take it out of every build at once.
 */
export const RUN_ON_C64: boolean = env.VITE_RUN_ON_C64 !== '0'

/** Pro features are on: the Pro edition (and every development build). */
export const IS_PRO: boolean = EDITION === 'pro'

/**
 * Free holds this many projects, and this many sprite sets, charsets and
 * screens in each. Opening and editing never stop at it (a project made in
 * Pro opens as it is); only adding more does.
 */
export const FREE_LIMIT = 5

/**
 * Where to get Pro (the itch.io page), from VITE_PRO_URL. Until it is set,
 * the "comes with Pro" dialog names the edition without a link.
 */
export const PRO_URL: string = env.VITE_PRO_URL ?? ''
