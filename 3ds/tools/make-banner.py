#!/usr/bin/env python3
"""Draws the .cia's HOME menu banner from electron/icon.png and the C64 font
in native/core/chargen_data.c, and writes its silent sound.

Usage: python3 tools/make-banner.py   (from 3ds/; needs Pillow)
Writes assets/banner.png (256x128) and assets/banner.wav.
"""
import re
import wave
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent.parent

def main():
    text = (HERE / "../native/core/chargen_data.c").read_text()
    rom = [int(n) for n in re.findall(r"\d+", text[text.index("= {"):])]
    lower = rom[2048:]  # the lower / upper case set

    def glyph(ch):
        code = ord(ch) - 96 if ch.islower() else ord(ch)  # to a screen code
        return lower[code * 8:code * 8 + 8]

    def write(img, x, y, s, colour, scale):
        for ch in s:
            for row, bits in enumerate(glyph(ch)):
                for col in range(8):
                    if bits & (0x80 >> col):
                        box = (x + col * scale, y + row * scale)
                        img.paste(colour, (*box, box[0] + scale, box[1] + scale))
            x += 8 * scale

    img = Image.new("RGBA", (256, 128), (0, 0, 0, 0))
    # a panel in the icon's colours, so the text shows on any theme
    img.paste((77, 145, 208, 255), (4, 12, 252, 116))
    img.paste((26, 11, 146, 255), (8, 16, 248, 112))
    icon = Image.open(HERE / "../electron/icon.png").convert("RGBA").resize((88, 88), Image.LANCZOS)
    img.alpha_composite(icon, (12, 20))
    write(img, 112, 44, "C64-Pad", (255, 255, 255, 255), 2)
    write(img, 112, 70, "sprites, chars", (140, 190, 240, 255), 1)
    write(img, 112, 82, "and screens", (140, 190, 240, 255), 1)
    img.save(HERE / "assets/banner.png", optimize=True)

    with wave.open(str(HERE / "assets/banner.wav"), "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(22050)
        w.writeframes(bytes(2205 * 4))


main()
