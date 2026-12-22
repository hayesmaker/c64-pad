# C64-Pad on the Amiga

[User guide](README.md) › C64-Pad on the Amiga

The Amiga version of C64-Pad has the same three worksheets, the same rules
and the same project files as the Android and desktop apps, so most of this
guide applies to it too. This chapter covers what's different. The Amiga
download also has a short ReadMe.

## What you need

- An **AGA Amiga**: an A1200, an A4000, or a CD32 with a keyboard and mouse.
  Or a THEA1200 in Workbench mode.
- A **68020** or better, and **AmigaOS 3.0** or newer (3.1 recommended).
- **4 MB of fast RAM** is recommended; big screens want more.
- Optional: **lowlevel.library 40** (Workbench 3.1) for a CD32 pad or
  joystick, and **picture datatypes** for tracing (ILBM comes with
  Workbench; PNG, GIF and JPEG work where those datatypes are installed).

## Installing

Unpack the `.lha` anywhere (`RAM:` will do), open the **C64-Pad** drawer and
double-click **Install**. The installer asks where to put C64-Pad, makes a
C64-Pad drawer there and copies the program. Running it again over an older
version updates the program and leaves your projects alone.

C64-Pad also runs straight from the unpacked drawer, without installing.

C64-Pad opens its own screen, at first in the Workbench's screen mode.
**Settings → Screen mode…** chooses another, and the layout fits whatever
you choose. Low-resolution modes get a narrower layout (see
[The worksheets](#the-worksheets)).

## Menus and controls

There are no header buttons: everything is in the **menu bar**, opened with
the right mouse button as on any Amiga screen. The menus are **Project**,
**Edit**, **Settings**, and on the worksheets **Sprite**, **Charset**,
**Chars**, **Screen** and **Trace**. Each menu shows its keyboard
shortcuts.

The mouse does almost everything:

- Over a grid, the **left button draws** and the **right button erases**
  (as in Deluxe Paint). Elsewhere the right button opens the menus.
- **Amiga+S** saves, **Amiga+Z** undoes, **Amiga+Y** redoes and **Esc** goes
  back a page.
- The **mouse wheel** scrolls a screen and steps through chars, sprites and
  animation frames. **Ctrl** and the wheel zoom a screen at the pointer.
- The **SPRITES**, **CHARS** and **SCREEN** tabs on the sheet's right edge
  work as in the app.

A **CD32 pad or joystick** in the joystick port moves the pointer a grid
cell at a time. Red (fire) draws and blue (a second button) erases. On a
CD32 pad, the shoulder buttons change the pen, green undoes and yellow
redoes.

**Settings → Dark mode** switches to the app's dark look. The Amiga doesn't
follow a system setting.

## Saving

This is the biggest difference: **the Amiga doesn't save as you go**.

- **Project → Save** (Amiga+S) saves the project. Closing it, opening
  another or quitting asks whether to save first.
- **Settings → Autosave** saves a moment after you stop editing, like the
  app. It's off by default, because saving a big project takes a while on
  a 68030.

## Projects

Projects are kept in the **Projects** drawer beside the program
(**Settings → Projects drawer…** chooses another). Each one is a single
`.c64pad` file, the same file the app exports, with its own icon:
double-clicking the icon opens it in C64-Pad. **Settings → Save icons**
turns the icons off.

**Project → Open file…** and **Save as…** use files anywhere, such as a
card, a floppy or a shared drive. Moving a project to or from the app is
just copying its file: see
[Moving projects between devices](09-moving-projects.md#project-files-c64pad).

- The Amiga reads **current project files only**. An older file is refused
  with a message: open it in the app and export it again.
- Project names are cut to 18 characters, so the file and its icon fit the
  Amiga's 30-character file names.
- **Settings → Show thumbnails** shows the assets' pictures on the project
  page. It's on by default on screens bigger than PAL low resolution.
- In Free, the 5-project limit counts the files in the Projects drawer.
  Files opened from elsewhere don't count.

## The worksheets

The worksheets do what their chapters describe, with these differences:

- **Sprites**: an animation is edited in a panel that takes the grid's
  place: its speed, loop or ping-pong, and its frames. Click a sprite in the
  strip to add it as a frame.
- **Characters**: the charset sheet runs along the bottom, 32 chars a row
  (16 if that doesn't fit). Bitmap tiles past 256 are paged with `<` and
  `>`. In ECM the sheet shows all 256 screen codes, not only the 64 chars.
- **Screens**:
  - **New screen…** and **Resize screen…** go up to **256 × 256** chars. A
    bigger map made in the app still opens, edits and can be made smaller.
  - The **Navigator** (N) shows the whole map in place of the view: click or
    drag to choose where to look. **Rulers** (R) and the **grid** (G) switch
    on and off from the Screen menu.
  - A zoom of **1/2** fits a whole 40 × 25 screen on a PAL hires screen.
  - The **Colour** tool (C) sets a bitmap screen's cell colours.
- **Narrow layout**: on low-resolution screens the side panel moves out of
  the way. On the Sprite Worksheet an extra tool (P) swaps the grid for it;
  on the Character Worksheet the title row switches between **Edit** and
  **Chars** (or press Tab).

## Tracing

Tracing paper is in the **Trace** menu of each worksheet (it's
[Pro](00-installing.md#free-and-pro)). **Load picture…** reads any picture
the Amiga has a datatype for, and shows it under the grid in grey. Pictures
bigger than 640 × 512 are shrunk as they load.

The menu has the app's choices: show or hide, only under empty pixels,
opacity, size, place (the 9 anchors), nudge (Alt and the cursor keys) and
crop. On the Character Worksheet, **Next cell** and **Previous cell**
(Alt+right and Alt+left) step through the places a char is used, and
**Pin char to this cell** pins it, as in
[Tracing chars](07-tracing-paper.md#tracing-chars).

As in the app, tracings aren't part of the project. They're kept in
`ENVARC:C64-Pad.traces`, and the picture stays where it is on your disk.

## Exports and imports

**Project → Export…** (Amiga+E) exports the sprite set, charset or screen
you're working on, with the app's formats and options: raw `.bin`,
KickAssembler, SpritePad `.spd`, CharPad `.ctm` and Koala `.kla` (all but
`.bin` and KickAssembler are Pro). The files are byte for byte the same as
the app's.

KickAssembler with `.bin` imports saves the `.asm` and its `.bin` files side
by side in the drawer you choose, where the app saves them in one `.zip`.

**Project → Import CharPad project…** and **Import Koala picture…** read
`.ctm` and `.kla` files, as in
[Importing into a project](02-projects.md#importing-into-a-project) (Pro).

## Not on the Amiga

- **Run on C64**: the built-in emulator can't run on the Amiga. Export to
  KickAssembler and run the program in an emulator or on a C64.
- **The cloud**: move projects as files instead.
- **PNG export**, **Aseprite import** and **merging charsets**.
- Touch and stylus input, and Zen mode.

## Settings files

- `ENVARC:C64-Pad.prefs`: the settings.
- `ENVARC:C64-Pad.traces`: the tracing pictures and how each one is placed.

Deleting them puts everything back as it was when C64-Pad was first
installed.

---

Previous: [C64 graphics basics](10-c64-graphics-basics.md) · Next:
[C64-Pad on the 3DS](12-3ds.md) · Back to the [contents](README.md)
