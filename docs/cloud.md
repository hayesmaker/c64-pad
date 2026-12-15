# Cloud (personal)

Projects can be kept in a DigitalOcean Space so they move between devices
without exporting files. This is for one person's own Space: each device has
the keys typed into **Cloud → Settings**, and they're stored only on that
device. A cloud plan for everyone is a separate job.

## Setting up a Space

1. Create a Space (private, any region), e.g. `lon1`.
2. Create a Spaces access key limited to that Space (read and write).
3. Allow the app's origins (CORS), once:

   ```sh
   SPACES_REGION=lon1 SPACES_BUCKET=my-space \
   SPACES_KEY=… SPACES_SECRET=… node scripts/cloud-cors.mjs
   ```

   That allows `https://localhost` (the Android app), `app://c64-pad` (the
   desktop app) and `http://localhost:3000` (`npm run dev`); pass any other
   origin the web app is served from as an argument. If the key isn't allowed
   to change CORS, add the same rule in the control panel (Space → Settings → CORS):
   those origins, methods GET, PUT, DELETE, HEAD, allowed header `*`.

4. In the app: **Cloud**, then enter the region, Space name and keys.

## How it works

- Each project is `<folder>/<id>.c64pad` (the export format) plus
  `<folder>/<id>.json`, a summary for the cloud list.
- Nothing syncs by itself: **Save to cloud** on a project, and **Cloud →
  Open / Download** to bring one to this device.
- Each device remembers the version it last saved or opened, so it knows
  which side changed. Saving or opening asks first if it would overwrite
  changes the other side doesn't have; opening offers **Keep both**.
- Tracing images aren't in projects, so they don't travel.

## The desktop app (Google Drive, Dropbox)

Google and Dropbox can't send a sign-in back to the desktop app's
`app://c64-pad`, so the desktop app opens the sign-in page in the system
browser, which comes back to `http://127.0.0.1:53064` on the same computer
(`electron/auth.ts`, only listening while a sign-in waits). Once:

- **Google**: in the Google Cloud project that has the web client
  (`309312526653-…`), APIs & Services → Credentials → Create credentials →
  OAuth client ID → **Desktop app**. It must be the same project, or the
  desktop app can't see files the other apps saved (Drive's `drive.file`
  access is per project). Google gives it a client ID and a "secret" (not
  secret for a desktop app, but GitHub blocks pushes that contain one, so it
  isn't in the code). Build with both:

  ```sh
  export VITE_GOOGLE_DESKTOP_CLIENT_ID=….apps.googleusercontent.com
  export VITE_GOOGLE_DESKTOP_CLIENT_SECRET=GOCSPX-…
  ```

  (in `~/.zshrc` with `VITE_PRO_URL`). Without them, Google Drive says it
  isn't set up in the desktop app. If the OAuth consent screen is still in
  **Testing**, only its test users can sign in and sign-ins expire after 7
  days: publish it (In production) for everyone.

- **Dropbox**: in the App Console, the app's Settings → OAuth 2 → Redirect
  URIs → add `http://127.0.0.1:53064/dropbox-auth`.

- **Spaces**: run `scripts/cloud-cors.mjs` again, so the Space allows
  `app://c64-pad`.

The desktop app keeps Google's refresh token with its cloud settings, so it
stays signed in (the web build can't).
