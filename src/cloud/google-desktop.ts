import { CloudError } from './types'
import {
  DESKTOP_AUTH_ORIGIN,
  desktop,
  desktopErrorMessage,
} from '@/platform/desktop'

/**
 * Google sign-in in the desktop app: the system browser, returning to
 * 127.0.0.1 (a "Desktop app" OAuth client in the same Google Cloud project
 * as the web one, so both see the same Drive files). Unlike the web, it
 * keeps a refresh token, so the sign-in lasts.
 *
 * Google gives Desktop clients a "secret" that every copy of the app holds;
 * it isn't secret, and Google expects it to ship in the app.
 */
export const GOOGLE_DESKTOP_CLIENT_ID: string =
  (import.meta.env.VITE_GOOGLE_DESKTOP_CLIENT_ID as string | undefined) ?? ''
const CLIENT_SECRET: string =
  (import.meta.env.VITE_GOOGLE_DESKTOP_CLIENT_SECRET as string | undefined) ??
  ''

const REDIRECT = `${DESKTOP_AUTH_ORIGIN}/google-auth`
const TOKEN_URL = 'https://oauth2.googleapis.com/token'
const REVOKE_URL = 'https://oauth2.googleapis.com/revoke'

export interface GoogleTokens {
  accessToken: string
  /** Milliseconds from now. */
  expiresIn: number
}

const base64url = (bytes: Uint8Array) =>
  btoa(String.fromCharCode(...bytes))
    .replace(/\+/g, '-')
    .replace(/\//g, '_')
    .replace(/=+$/, '')

const randomString = () => base64url(crypto.getRandomValues(new Uint8Array(32)))

interface TokenResponse {
  access_token: string
  expires_in: number
  refresh_token?: string
  id_token?: string
  /** The scopes allowed, space-separated. */
  scope?: string
}

async function post(url: string, body: Record<string, string>) {
  if (!desktop) throw new CloudError('Only in the desktop app.')
  try {
    return await desktop.post(url, new URLSearchParams(body).toString())
  } catch (e) {
    const message = desktopErrorMessage(e)
    throw new CloudError(
      /fetch|net::/i.test(message)
        ? "Couldn't reach Google. Check that you're online."
        : message,
    )
  }
}

async function tokenRequest(body: Record<string, string>) {
  const res = await post(TOKEN_URL, {
    ...body,
    client_id: GOOGLE_DESKTOP_CLIENT_ID,
    client_secret: CLIENT_SECRET,
  })
  let json: (TokenResponse & { error?: string }) | null = null
  try {
    json = JSON.parse(res.text) as TokenResponse & { error?: string }
  } catch {
    // Not JSON: reported below.
  }
  if (res.status === 200 && json?.access_token) return json
  if (json?.error === 'invalid_grant')
    throw new CloudError('Your Google sign-in has expired. Sign in again.', {
      needsSignIn: true,
    })
  throw new CloudError(
    `Google didn't sign you in (${json?.error ?? res.status}).`,
  )
}

/** The email in a Google ID token (from Google, over HTTPS: not checked). */
function emailOf(idToken: string | undefined): string {
  try {
    const payload = idToken?.split('.')[1] ?? ''
    const json = atob(payload.replace(/-/g, '+').replace(/_/g, '/'))
    const email = (JSON.parse(json) as { email?: unknown }).email
    return typeof email === 'string' ? email : 'Google account'
  } catch {
    return 'Google account'
  }
}

/** Sign in in the browser; resolves once Google has sent the browser back. */
export async function signInOnDesktop(
  scope: string,
): Promise<GoogleTokens & { email: string; refreshToken: string }> {
  if (!desktop) throw new CloudError('Only in the desktop app.')
  const verifier = randomString()
  const state = randomString()
  const challenge = base64url(
    new Uint8Array(
      await crypto.subtle.digest('SHA-256', new TextEncoder().encode(verifier)),
    ),
  )
  const url = `https://accounts.google.com/o/oauth2/v2/auth?${new URLSearchParams(
    {
      client_id: GOOGLE_DESKTOP_CLIENT_ID,
      redirect_uri: REDIRECT,
      response_type: 'code',
      scope: `openid email ${scope}`,
      code_challenge: challenge,
      code_challenge_method: 'S256',
      state,
      // A refresh token, every time (so signing in again replaces it).
      access_type: 'offline',
      prompt: 'consent',
    },
  )}`

  let search: string | null
  try {
    search = await desktop.authorize(url, '/google-auth')
  } catch (e) {
    throw new CloudError(desktopErrorMessage(e))
  }
  if (search === null) throw new CloudError('Sign-in was cancelled.')
  const params = new URLSearchParams(search)
  if (params.get('state') !== state)
    throw new CloudError('Google sign-in was interrupted. Try again.')
  const code = params.get('code')
  if (!code)
    throw new CloudError(
      params.get('error') === 'access_denied'
        ? 'Sign-in was cancelled.'
        : `Google didn't sign you in (${params.get('error') ?? 'no code'}).`,
    )
  const t = await tokenRequest({
    grant_type: 'authorization_code',
    code,
    code_verifier: verifier,
    redirect_uri: REDIRECT,
  })
  // The consent page lets people untick Drive.
  if (t.scope !== undefined && !t.scope.split(' ').includes(scope))
    throw new CloudError(
      "Google didn't allow access to Drive. Sign in again and tick it.",
    )
  if (!t.refresh_token)
    throw new CloudError("Google didn't allow C64-Pad to stay signed in.")
  return {
    accessToken: t.access_token,
    expiresIn: t.expires_in * 1000,
    refreshToken: t.refresh_token,
    email: emailOf(t.id_token),
  }
}

/** A new access token from the saved refresh token. */
export async function refreshOnDesktop(
  refreshToken: string,
): Promise<GoogleTokens> {
  const t = await tokenRequest({
    grant_type: 'refresh_token',
    refresh_token: refreshToken,
  })
  return { accessToken: t.access_token, expiresIn: t.expires_in * 1000 }
}

/** Revoke this computer's sign-in (best effort). */
export async function revokeOnDesktop(refreshToken: string) {
  try {
    await post(REVOKE_URL, { token: refreshToken })
  } catch {
    // Offline, or already revoked: it's forgotten either way.
  }
}
