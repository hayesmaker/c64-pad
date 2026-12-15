#!/usr/bin/env python3
"""Writes C64-Pad's Workbench icons (.info files) for the LHA archive.

Classic OS 2/3.1 icons: 4 colours in the Workbench's first 4 pens (0 grey,
1 black, 2 white, 3 blue), drawn for a hires screen where pixels are about
twice as tall as they are wide. They show on every Workbench from 3.0 up,
NewIcons and GlowIcons setups included.

    python3 tools/make-icons.py OUT_DIR

writes into OUT_DIR:
    drawer.info      the C64-Pad drawer
    tool.info        the program
    project.info     a .c64pad project (the program copies it beside saved projects)
    projects.info    the Projects drawer
    readme.info      the ReadMe (shown by MultiView)
    install.info     the Installer script
"""
import struct
import sys
from pathlib import Path

WBDISK, WBDRAWER, WBTOOL, WBPROJECT = 1, 2, 3, 4
NO_ICON_POSITION = 0x80000000

# 1 black, 2 white, 3 blue; 0 (grey) is the background
K, W, B = 1, 2, 3
# a selected drawer: blue and white change places
OPEN = {0: 0, 1: 1, 2: 3, 3: 2}


class Canvas:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.px = [[0] * w for _ in range(h)]

    def set(self, x, y, c):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.px[y][x] = c

    def fill(self, x0, y0, x1, y1, c):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                self.set(x, y, c)

    def box(self, x0, y0, x1, y1, c):
        for x in range(x0, x1 + 1):
            self.set(x, y0, c)
            self.set(x, y1, c)
        for y in range(y0, y1 + 1):
            self.set(x0, y, c)
            self.set(x1, y, c)

    def pattern(self, x0, y0, rows, c, sx=2, sy=1):
        """'#' pixels of rows, each sx wide and sy tall."""
        for j, row in enumerate(rows):
            for i, ch in enumerate(row):
                if ch == "#":
                    self.fill(x0 + i * sx, y0 + j * sy, x0 + i * sx + sx - 1, y0 + j * sy + sy - 1, c)

    def planes(self, depth=2):
        """Planar image data: each row padded to 16 bits, plane after plane."""
        words = (self.w + 15) // 16
        out = bytearray()
        for p in range(depth):
            for y in range(self.h):
                row = 0
                for x in range(words * 16):
                    bit = (self.px[y][x] >> p) & 1 if x < self.w else 0
                    row = (row << 1) | bit
                out += row.to_bytes(words * 2, "big")
        return bytes(out)

    def selected(self, swap=None):
        """The image shown while selected: white goes blue, blue black."""
        s = Canvas(self.w, self.h)
        swap = swap or {0: 0, K: K, W: B, B: K}
        s.px = [[swap[c] for c in row] for row in self.px]
        return s


def image_struct(c):
    # struct Image: LeftEdge, TopEdge, Width, Height, Depth, ImageData,
    # PlanePick, PlaneOnOff, NextImage
    return struct.pack(">hhhhhIBBI", 0, 0, c.w, c.h, 2, 1, 3, 0, 0) + c.planes()


def astring(s):
    b = s.encode("latin-1") + b"\0"
    return struct.pack(">I", len(b)) + b


def disk_object(kind, image, default_tool=None, tool_types=(), stack=0, drawer=None, swap=None):
    sel = image.selected(swap)
    gadget = struct.pack(
        ">IhhhhHHHIIIIIHI",
        0,  # NextGadget
        0, 0, image.w, image.h + 1,  # LeftEdge, TopEdge, Width, Height
        0x0006,  # GFLG_GADGIMAGE | GFLG_GADGHIMAGE
        0x0003,  # GACT_RELVERIFY | GACT_IMMEDIATE
        0x0001,  # GTYP_BOOLGADGET
        1, 1,  # GadgetRender, SelectRender (present)
        0, 0, 0,  # GadgetText, MutualExclude, SpecialInfo
        0,  # GadgetID
        1,  # UserData: WB_DISKREVISION (OS 2+ icon)
    )
    head = struct.pack(">HH", 0xE310, 1) + gadget + struct.pack(
        ">BBIIIIIIi",
        kind, 0,
        1 if default_tool else 0,
        1 if tool_types else 0,
        NO_ICON_POSITION, NO_ICON_POSITION,
        1 if drawer else 0,
        0,  # ToolWindow
        stack,
    )
    assert len(head) == 78
    out = bytearray(head)
    if drawer:
        x, y, w, h = drawer
        # struct NewWindow (48 bytes), then dd_CurrentX, dd_CurrentY
        out += struct.pack(">hhhhBBIIIIIIIhhhhH", x, y, w, h, 255, 255, 0, 0, 0, 0, 0, 0, 0,
                           90, 40, -1, -1, 1)
        out += struct.pack(">ii", 0, 0)
    out += image_struct(image) + image_struct(sel)
    if default_tool:
        out += astring(default_tool)
    if tool_types:
        out += struct.pack(">I", (len(tool_types) + 1) * 4)
        for t in tool_types:
            out += astring(t)
    if drawer:
        # struct DrawerData2 tail (OS 2+): dd_Flags (show icons), dd_ViewModes (by icon)
        out += struct.pack(">IH", 1, 1)
    return bytes(out)


# ---- the pictures

INVADER = [
    "..#.....#..",
    "...#...#...",
    "..#######..",
    ".##.###.##.",
    "###########",
    "#.#######.#",
    "#.#.....#.#",
    "...##.##...",
]

HEART = [
    ".##.##.",
    "#######",
    "#######",
    ".#####.",
    "..###..",
    "...#...",
]


def sheet(c, x0, y0, x1, y1, ear=0):
    """A sheet of paper with a shadow; ear: a turned-down corner."""
    c.fill(x0 + 2, y0 + 1, x1 + 2, y1 + 1, K)
    c.fill(x0, y0, x1, y1, W)
    c.box(x0, y0, x1, y1, K)
    if ear:
        e = x1 - ear * 2  # where the fold starts
        for i in range(ear + 1):
            d = e + i * 2  # the diagonal on this row
            for x in range(d + 2, x1 + 3):
                c.set(x, y0 + i, 0)
            c.set(d, y0 + i, K)
            c.set(d + 1, y0 + i, K)
        c.fill(e, y0, e, y0 + ear, K)
        c.fill(e, y0 + ear, x1, y0 + ear, K)


def grid(c, x0, y0, x1, y1, sx=4, sy=2):
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            if (x - x0) % sx == 0 and (y - y0) % sy == 0:
                c.set(x, y, B)


def tool_icon():
    c = Canvas(48, 23)
    sheet(c, 2, 1, 43, 20)
    grid(c, 5, 3, 41, 18)
    c.pattern(13, 7, INVADER, K)
    # a pencil across the corner
    for i in range(9):
        c.fill(32 + i * 2, 19 - i, 33 + i * 2, 19 - i, B)
        c.set(31 + i * 2, 19 - i, K)
        c.set(34 + i * 2, 19 - i, K)
    c.fill(30, 20, 31, 20, K)
    return c


def project_icon():
    c = Canvas(34, 21)
    sheet(c, 1, 1, 29, 18, ear=3)
    c.fill(4, 3, 18, 3, K)
    c.pattern(8, 7, HEART, B)
    for y in (15, 17):
        c.fill(4, y, 26, y, K)
    return c


def readme_icon():
    c = Canvas(34, 21)
    sheet(c, 1, 1, 29, 18, ear=3)
    for i, y in enumerate(range(5, 17, 2)):
        c.fill(4, y, 26 - (i % 3) * 4, y, K)
    return c


def drawer_icon(label=True):
    c = Canvas(54, 22)
    # the cabinet's top, front and shadow
    c.fill(4, 20, 53, 21, K)
    c.fill(2, 2, 51, 19, B)
    c.box(2, 2, 51, 19, K)
    c.fill(6, 5, 47, 16, 0)
    c.box(6, 5, 47, 16, K)
    if label:
        c.fill(19, 7, 34, 9, W)
        c.box(19, 7, 34, 9, K)
        c.fill(22, 8, 31, 8, K)
    # the handle
    c.fill(20, 12, 33, 13, K)
    c.fill(22, 12, 31, 12, W)
    return c


def install_icon():
    c = Canvas(40, 22)
    # a box, open
    c.fill(6, 11, 37, 21, K)
    c.fill(4, 10, 35, 20, B)
    c.box(4, 10, 35, 20, K)
    c.fill(4, 10, 35, 11, K)
    # an arrow down into it
    c.fill(16, 0, 23, 7, W)
    c.box(16, 0, 23, 7, K)
    for i in range(5):
        c.fill(11 + i * 2, 7 + i, 28 - i * 2, 7 + i, W)
        c.set(10 + i * 2, 7 + i, K)
        c.set(11 + i * 2, 7 + i, K)
        c.set(28 - i * 2, 7 + i, K)
        c.set(29 - i * 2, 7 + i, K)
    c.fill(17, 7, 22, 7, W)
    return c


def main():
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    files = {
        "drawer.info": disk_object(WBDRAWER, drawer_icon(), drawer=(60, 30, 380, 140), swap=OPEN),
        "projects.info": disk_object(WBDRAWER, drawer_icon(label=False), drawer=(80, 40, 420, 150), swap=OPEN),
        "tool.info": disk_object(WBTOOL, tool_icon(), stack=65536),
        "project.info": disk_object(WBPROJECT, project_icon(), default_tool="C64-Pad", stack=65536),
        "readme.info": disk_object(WBPROJECT, readme_icon(), default_tool="SYS:Utilities/MultiView",
                                   stack=8192),
        "install.info": disk_object(WBPROJECT, install_icon(), default_tool="Installer", swap=OPEN,
                                    tool_types=("APPNAME=C64-Pad", "MINUSER=AVERAGE",
                                                "DEFUSER=AVERAGE"), stack=16384),
    }
    for name, data in files.items():
        (out / name).write_bytes(data)
    print("Icons: " + ", ".join(files))


if __name__ == "__main__":
    main()
