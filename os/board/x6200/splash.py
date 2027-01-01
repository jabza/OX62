#!/usr/bin/env python3
"""Writes the words under the splash: splash.py PICTURE FONT LEFT MIDDLE

PICTURE is the splash as the startup code wants it: 256 greys, and lying on its side, as the screen is built in. FONT is one of
Display's own (src/display/fonts), so nothing else is needed to draw with.
"""
import re
import sys

HIGH, WIDE = 480, 800       # as you see it
MARGIN, LINE = 25, 456      # from the left edge, and from the top to where the letters stand
GREY = 150

picture, font, left, middle = sys.argv[1:]
source = open(font, encoding="utf-8").read()
dots = [int(n, 16) for n in re.findall(r"0x\w+", re.sub(r"/\*.*?\*/", "", source[:source.index("glyph_dsc[]")]))]
letters = [[int(n) for n in re.findall(r"= (-?\d+)", line)] for line in re.findall(r"{\.bitmap_index.*?}", source)]
with open(picture, "rb") as f:
    bmp = bytearray(f.read())
start = int.from_bytes(bmp[10:14], "little")


def write(text, x):
    for letter in text:
        begin, step, wide, high, right, up = letters[ord(letter) - ord(" ") + 1]
        for n in range(wide * high):
            both = dots[begin + n // 2]
            light = both & 15 if n % 2 else both >> 4       # 0 to 15
            across, down = x + right + n % wide, LINE - up - high + n // wide
            # The left edge of what you see is the picture's last row, and a BMP begins with that one.
            bmp[start + across * HIGH + down] = GREY * light // 15
        x += step + 8 >> 4


write(left, MARGIN)
write(middle, (WIDE - sum(letters[ord(c) - ord(" ") + 1][1] + 8 >> 4 for c in middle)) // 2)
with open(picture, "wb") as f:
    f.write(bmp)
