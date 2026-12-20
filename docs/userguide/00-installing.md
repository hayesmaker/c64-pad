# Installing, and Free or Pro

[User guide](README.md) › Installing, and Free or Pro

C64-Pad comes from [itch.io](https://hayesmaker64.itch.io/c64-pad), for
Android, Windows, macOS, Linux, the Amiga and the New 3DS. This guide
covers the Android and desktop apps; [C64-Pad on the Amiga](11-amiga.md)
and [C64-Pad on the 3DS](12-3ds.md) cover what's different on those,
including how to install them.

## What you need

- **Android** 7.0 or newer. A tablet is best; phones with a large screen work
  in landscape.
- **Windows** 10 or 11 (64-bit).
- **macOS** 12 or newer, on Apple Silicon (M1 and later) or Intel: there's a
  download for each.
- **Linux**, 64-bit.

## Installing

**Android**: download the `.apk` on your device and open it. If Android asks,
allow your browser or file manager to install unknown apps.

**Windows**: extract the `.zip` into a folder of its own and run
**C64-Pad.exe**. The app isn't signed, so the first time Windows may say it
protected your PC: click **More info**, then **Run anyway**.

**macOS**: unzip the download, drag **C64-Pad** to Applications and open it.
The app isn't signed by Apple, so the first time macOS blocks it:

1. Click **Done** (or **OK**).
2. Open **System Settings → Privacy & Security**, scroll down to "C64-Pad was
   blocked…", click **Open Anyway** and confirm.

After that it opens normally. On macOS 14 and older, right-click the app and
choose **Open** instead. If macOS says the app "is damaged", run this once in
Terminal, then open it again:

```sh
xattr -cr /Applications/C64-Pad.app
```

**Linux**: extract the `.tar.gz` and run `c64-pad` in its folder.

## Updating

Install the new version over the old one: your projects stay where they are.

- **Android**: open the new `.apk` and install it over the app. **Don't
  uninstall first**: uninstalling deletes the projects on the device.
- **Desktop**: replace the app (or its folder) with the new one. Projects
  aren't kept in the app's folder but in your user folder:

  | System  | Projects are in                         |
  | ------- | --------------------------------------- |
  | Windows | `%APPDATA%\C64-Pad`                     |
  | macOS   | `~/Library/Application Support/C64-Pad` |
  | Linux   | `~/.config/C64-Pad`                     |

  Leave that folder alone: deleting it deletes your projects.

Whatever the device, keep a copy of work you care about elsewhere: see
[Moving projects between devices](09-moving-projects.md).

## Free and Pro

C64-Pad comes in two editions. **Free** has everything you need to draw, save
and export. **Pro** adds the features below, and in Free they're still in
view, marked **PRO**, so you can see what they do.

| Feature                                             | Free   | Pro      |
| --------------------------------------------------- | ------ | -------- |
| Sprites, characters and screens                     | ✓      | ✓        |
| KickAssembler and raw `.bin` exports                | ✓      | ✓        |
| Projects                                            | 5      | No limit |
| Sprite sets, charsets and screens per project       | 5 each | No limit |
| SpritePad, CharPad, Koala and PNG exports           |        | ✓        |
| Aseprite, CharPad and Koala imports                 |        | ✓        |
| [Tracing paper](07-tracing-paper.md)                |        | ✓        |
| [Run on C64](08-run-and-export.md#run-on-c64)       |        | ✓        |
| Bitmap charsets past 256 tiles                      |        | ✓        |
| [Merging charsets](02-projects.md#merging-charsets) |        | ✓        |
| [The cloud](09-moving-projects.md#the-cloud)        |        | ✓        |

In Free, the limits only stop you **adding**: a bigger project made in Pro
still opens, and you can edit it.

**Moving to Pro** keeps your projects: install Pro over Free, the same way as
an update. Both editions use the same project files, so nothing is ever
locked into one of them.

## Licences

C64-Pad is free software, under the GNU General Public License (version 3 or
later); its source code is at
[github.com/hayesmaker/c64-pad](https://github.com/hayesmaker/c64-pad). The
**Licences** link at the bottom of My Projects lists the licences of
everything inside it, including the C64 emulator.

---

Next: [Getting started](01-getting-started.md)
