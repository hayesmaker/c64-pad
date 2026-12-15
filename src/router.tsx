import {
  createHashHistory,
  createRouter as createTanStackRouter,
} from '@tanstack/react-router'
import { routeTree } from './routeTree.gen'
import { installFlushOnHide } from './storage/sessions'

export function getRouter() {
  installFlushOnHide()
  const router = createTanStackRouter({
    routeTree,
    scrollRestoration: true,
    defaultPreload: 'intent',
    defaultPreloadStaleTime: 0,
    // itch.io serves the app from a folder it chooses: routes go in the hash
    ...(import.meta.env.VITE_WEB_TARGET === 'itch' &&
    typeof window !== 'undefined'
      ? { history: createHashHistory() }
      : {}),
  })

  return router
}

declare module '@tanstack/react-router' {
  interface Register {
    router: ReturnType<typeof getRouter>
  }
}
