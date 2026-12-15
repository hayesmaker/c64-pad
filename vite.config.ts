import { readFileSync } from 'node:fs'
import { defineConfig } from 'vite'
import { devtools } from '@tanstack/devtools-vite'

import { tanstackStart } from '@tanstack/react-start/plugin/vite'

import viteReact from '@vitejs/plugin-react'
import tailwindcss from '@tailwindcss/vite'
import { nitro } from 'nitro/vite'

const pkg = JSON.parse(
  readFileSync(new URL('./package.json', import.meta.url), 'utf8'),
) as { version: string }

// VITE_WEB_TARGET=itch: a build served from a folder whose path isn't known
// in advance (itch.io's HTML5 uploads), so assets are found relative to the
// page and the routes live in the URL's hash (see src/router.tsx).
const itch = process.env.VITE_WEB_TARGET === 'itch'

const config = defineConfig({
  base: itch ? './' : '/',
  // The version shown in the app (src/edition.ts)
  define: { __APP_VERSION__: JSON.stringify(pkg.version) },
  resolve: { tsconfigPaths: true },
  // The licences of every package bundled into the app, shown on the
  // Licences page (src/routes/licenses.tsx) with public/NOTICE.txt.
  environments: {
    client: { build: { license: { fileName: 'third-party-licenses.md' } } },
  },
  // Android builds write copies of the app there; don't reload on them.
  server: { watch: { ignored: ['**/android/**'] } },
  plugins: [
    devtools(),
    nitro({ rollupConfig: { external: [/^@sentry\//] } }),
    tailwindcss(),
    tanstackStart({
      // Static SPA build so Capacitor/Electron can bundle it (see docs/PLAN.md)
      spa: { enabled: true, prerender: { outputPath: '/index' } },
    }),
    viteReact(),
  ],
})

export default config
