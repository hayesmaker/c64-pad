C64-Pad for 3DS
===============

@EDITION@ edition, version @VERSION@, by @hayesmaker64

C64-Pad edits Commodore 64 graphics: sprites, charsets and screens. This is
the Nintendo 3DS version of the tablet and desktop app, and it reads and
writes the same .c64pad project files, so a project can move between them.


Free and Pro
------------

The Free edition draws, saves and opens up to 5 projects, with up to 5
each of sprite sets, charsets and screens in a project, and exports
KickAss programs and raw .bin files. Pro adds the SpritePad, CharPad and
Koala exports, the CharPad and Koala imports, tracing paper, Run on C64,
bitmap charsets past 256 tiles, and no limits. In Free the Pro features are
marked "(Pro)" in the menus. Projects are the same files in both, and a
bigger project made in Pro still opens and edits in Free.


Requirements
------------

- A New 3DS, New 3DS XL or New 2DS XL with custom firmware and the
  Homebrew Launcher. The original 3DS, 3DS XL and 2DS aren't supported:
  they're too slow and have too little memory.
- An SD card with room for your projects.


Installing
----------

Unzip the archive at the root of the SD card, so that the program ends up
at 3ds/C64-Pad/C64-Pad.3dsx, then start C64-Pad from the Homebrew Launcher.
Unzipping a newer version over it updates the program and leaves your
projects as they are.


Folders
-------

Everything is in 3ds/C64-Pad on the SD card:

- Projects   your projects, one .c64pad file each
- Exports    files saved by Export... and Run on C64
- Imports    .ctm and .kla files to import
- Pictures   PNG, JPEG, BMP or GIF pictures for tracing paper

Move files to and from the console with an SD card reader, or over wifi
with an FTP server for the 3DS such as ftpd. Projects from the app: export
them there (My Projects > the project's menu > Export) and copy the
.c64pad file into Projects. Projects from the 3DS: copy the file from
Projects and import it in the app.


Controls
--------

The stylus does most things: draw on the grids, tap the tools, pens and
buttons. Start (or Menu) opens each page's menu.

- D-pad or circle pad: move a cursor over the grid (on a screen, the
  circle pad scrolls).
- A draws (hold it and move to draw a line), B erases.
- L and R change the pen (on a screen, the zoom).
- X undoes, Y redoes.
- ZL and ZR step through sprites, chars or brushes.
- Select: the data bytes (sprites), or the charset on the bottom screen to
  tap a char (chars and screens).

On the projects page, Y starts a new project. On the project page, X saves
and B closes the project.


Saving
------

C64-Pad doesn't save as you go: Menu > Save project saves, and closing a
project or quitting asks first. Menu > Settings > Autosave saves a moment
after you stop editing. Closing C64-Pad from the HOME menu saves any changes
without asking.


Exports and imports
-------------------

Export... in each worksheet's menu writes raw .bin files, KickAssembler
source (with its .bin files beside it), SpritePad .spd, CharPad .ctm and
Koala .kla into 3ds/C64-Pad/Exports. The files are byte for byte the same as
the app's. Import CharPad project... and Import Koala picture... (the
project's menu) read .ctm and .kla files from Imports or Exports.


Run on C64
----------

Run on C64 in each worksheet's menu shows the sprite set, charset or screen
on a C64, in VICE 3DS (vice3DS-C64), which you install yourself: as a .cia,
or as 3ds/vice3DS-C64/vice3DS-C64.3dsx. C64-Pad closes and VICE starts and
runs the program; start C64-Pad again to carry on. Big screens scroll with
the joystick in port 2.

VICE runs the program each time it starts until you next start C64-Pad. A
copy is kept in Exports as a .prg: if VICE isn't found, open it from VICE's
menu.


Tracing
-------

Menu > Tracing... on the sprite and screen pages shows a picture from
3ds/C64-Pad/Pictures over the grid to draw from: opacity, size, place,
nudge (drag it with the stylus, or the d-pad), crop, and over or under the
drawing. On the char page each char is traced from the cells that hold it
on traced screens.


Settings files
--------------

- 3ds/C64-Pad/C64-Pad.prefs   the settings
- 3ds/C64-Pad/C64-Pad.traces  the tracing pictures and how each one is placed

Deleting them puts everything back as it was when first installed.


Licence
-------

C64-Pad is free software, under the GNU General Public License, version 3
or (at your option) any later version.
The source code, and the licence's full text, are at
https://github.com/hayesmaker/c64-pad

stb_image (for loading pictures) is by Sean Barrett and is in the public
domain.
