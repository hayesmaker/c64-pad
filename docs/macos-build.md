# macOS builds (ad-hoc signed)

The macOS zips are built on Linux and are **not signed** by Apple (that
needs a paid Apple Developer account). They carry a free **ad-hoc
signature** instead: without any signature, Apple Silicon Macs call a
downloaded app "damaged" and offer only Move to Trash; with one, macOS shows
the unknown-developer steps below. They are made for both kinds of Mac:

- `C64-Pad-<Edition>-<version>-mac-arm64.zip`: Apple Silicon (M1 and later)
- `C64-Pad-<Edition>-<version>-mac-x64.zip`: Intel Macs

## Opening it, for the itch page

> macOS stops apps from developers it doesn't know. The first time:
>
> 1. Unzip the download and drag **C64-Pad** to Applications.
> 2. Open it. macOS says it can't be opened (or can't check it): click
>    **Done** (or OK).
> 3. Open **System Settings > Privacy & Security**, scroll down to
>    "C64-Pad was blocked…", click **Open Anyway**, and confirm.
>
> After that it opens normally. (On macOS 14 and older, right-click the app
> and choose Open instead.)
>
> If macOS still says the app **"is damaged and can't be opened"**, it isn't: run
> this in Terminal once, then open it again:
>
> ```sh
> xattr -cr /Applications/C64-Pad.app
> ```

## Testing on a borrowed Mac

Nothing has to be installed on the Mac, and nothing is left behind.

1. On the itch page (draft), download the Apple Silicon zip **in Safari**, as
   a buyer would. (Downloading it is what makes macOS check it; a copy from a
   USB stick may skip the checks and prove nothing.)
2. Unzip it and open it following the steps above. Note what macOS says at
   each step: whether "Open Anyway" was enough, or whether it said
   "damaged".
3. Try it with a test folder for projects, so nothing mixes with the Mac's
   own data:

   ```sh
   C64PAD_USER_DATA=/tmp/c64pad-test ~/Downloads/C64-Pad.app/Contents/MacOS/C64-Pad
   ```

   Make a project, draw a sprite, export it (the save dialog should open),
   quit, start again: the project should still be there.

4. Repeat with the Intel zip: Apple Silicon Macs run it through Rosetta
   (macOS offers to install Rosetta the first time).
5. Clean up: delete `C64-Pad.app`, the zips, `/tmp/c64pad-test`, and
   `~/Library/Application Support/C64-Pad` if the app was opened without the
   test folder.

## The ad-hoc signature

`electron/after-pack.cjs` (electron-builder's afterPack hook) signs the app
with [rcodesign](https://github.com/indygreg/apple-platform-rs) before it's
zipped. It needs `rcodesign` on the PATH: get the Linux build
(`apple-codesign-<version>-x86_64-unknown-linux-musl.tar.gz`) from its
GitHub releases, check the `.sha256`, and put `rcodesign` in `~/.local/bin`.

Without it the build still makes the zips, but unsigned, and prints
`rcodesign not found: the macOS app is NOT signed`: don't publish those.

`rcodesign verify` reports "problems" on an ad-hoc signed app (it looks for a
certificate, which ad-hoc signing doesn't have, and calls itself unreliable);
`rcodesign print-signature-info C64-Pad.app/Contents/MacOS/C64-Pad` should
show `CodeSignatureFlags(ADHOC)` and identifier `com.hayesmaker64.c64pad`.
