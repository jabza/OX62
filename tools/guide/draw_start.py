#!/usr/bin/env python3
"""Draws the diagrams of the chapters Start here and Problems into data/guide/pictures: 296 x 128, black on white, one bit
a dot. Display draws the black in the theme's ink.

  python3 tools/guide/draw_start.py
"""
import math
import os
import random

from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
OUT = os.path.join(ROOT, "data", "guide", "pictures")
FONTS = os.path.join(ROOT, "tools", "display", "fonts")
FONT = ImageFont.truetype(os.path.join(FONTS, "ShareTechMono-Regular.ttf"), 17)
CAP = FONT.getbbox("H")
BOLD = ImageFont.truetype(os.path.join(FONTS, "UbuntuMono-Bold.ttf"), 18)


class Picture:
    def __init__(self):
        self.image = Image.new("1", (296, 128), 1)
        self.draw = ImageDraw.Draw(self.image)
        self.draw.fontmode = "1"

    def text(self, x, y, words, side="middle", clear=False):
        """`y` is the middle of the capitals. `clear` takes away what is behind the words."""
        width = round(FONT.getlength(words))
        x -= {"left": 0, "middle": width // 2, "right": width}[side]
        top = y - (CAP[3] - CAP[1]) // 2
        if clear:
            self.draw.rectangle((x - 2, top - 2, x + width + 1, top + CAP[3] - CAP[1] + 1), fill=1)
        self.draw.text((x, top - CAP[1]), words, font=FONT, fill=0)

    def box(self, x0, y0, x1, y1, width=1, radius=0):
        self.draw.rounded_rectangle((x0, y0, x1, y1), radius, outline=0, width=width)

    def ring(self, x, y, r, width=1):
        self.draw.ellipse((x - r, y - r, x + r, y + r), outline=0, width=width, fill=1)

    def number(self, x, y, n):
        """A black disc with its number, as the text calls it."""
        self.draw.ellipse((x - 9, y - 9, x + 9, y + 9), fill=0, outline=1)
        left, top, right, bottom = BOLD.getbbox(n)
        self.draw.text((x - (left + right - 1) // 2, y - (top + bottom - 1) // 2), n, font=BOLD, fill=1)

    def line(self, *points, width=1):
        self.draw.line(points, fill=0, width=width)

    def save(self, name):
        self.image.save(os.path.join(OUT, name), optimize=True)


def what_it_hears():
    p = Picture()
    rows = [("137", "Aircraft"), ("108", "FM radio"), ("87.5", None), ("55", "Shortwave, ships, hams"), ("1.7", "AM radio")]
    for i, (top, name) in enumerate(rows):
        y = 8 + i * 22
        p.box(58, y, 290, y + 22)
        p.text(50, y + 1, top, "right")
        if name:
            p.text(174, y + 11, name)
        else:
            for x in range(58, 290 - 22, 8):
                p.line((x, y + 22), (x + 22, y))
    p.text(50, 119, "0.1", "right")
    p.save("what-it-hears.png")


def screen():
    p = Picture()
    p.box(0, 0, 295, 127, 2)
    p.box(4, 4, 126, 24)
    p.box(130, 4, 222, 24)
    p.box(226, 4, 291, 24)
    p.box(4, 27, 291, 46)
    p.text(150, 37, "7.074.000")
    noise = random.Random(3)
    stations = [(84, 3, 13), (188, 5, 18), (222, 6, 8), (254, 12, 14)]
    points = []
    for x in range(4, 292):
        height = max([3 + noise.randrange(2)] + [h + noise.randrange(-2, 3) for at, half, h in stations if abs(x - at) <= half])
        points.append((x, 68 - height))
    p.line(*points)
    p.box(4, 70, 291, 77)                                 # the coloured strip: one pattern for each part
    for x in range(8, 100, 4):
        p.line((x, 71), (x, 76))
    for x in range(204, 291, 3):
        p.draw.point([(x, y) for y in range(72, 76, 2)], fill=0)
    p.line((100, 70), (100, 77))
    p.line((200, 70), (200, 77))
    for y in range(80, 104):
        for at, half, h in stations:
            for x in range(at - half, at + half + 1):
                if noise.random() < h / 24 and not (half == 3 and y % 8 > 4):
                    p.draw.point((x, y), fill=0)
    p.line((148, 48), (148, 103), width=3)
    p.draw.rectangle((5, 82, 64, 103), fill=1)            # the two lines about the knobs
    p.box(6, 84, 48, 92, 1, 2)
    p.box(6, 95, 40, 103, 1, 2)
    for i in range(5):
        p.box(4 + i * 58, 107, 4 + i * 58 + 55, 124)
    for n, x, y in (("1", 116, 58), ("2", 116, 92), ("3", 30, 73), ("4", 18, 37), ("5", 176, 14), ("6", 65, 14), ("7", 258, 14),
                    ("8", 62, 93), ("9", 148, 115)):
        p.number(x, y, n)
    p.save("the-screen.png")


def front():
    p = Picture()
    p.box(2, 9, 293, 126, 2, 12)
    for x in (66, 86, 106, 200, 220, 240):                # the buttons on top
        p.box(x, 4, x + 15, 9)
    p.box(88, 18, 214, 102, 2, 3)
    for i in range(5):                                    # the five under the screen
        p.box(89 + i * 26, 108, 89 + i * 26 + 21, 119, 1, 3)
    p.ring(44, 27, 12)                                    # volume
    p.box(34, 42, 73, 49, 1, 2)                           # POWER, next to the name
    p.draw.rectangle((14, 44, 28, 47), fill=0)
    for r in range(2):                                    # the six
        for c in range(3):
            p.box(12 + c * 22, 54 + r * 14, 12 + c * 22 + 19, 54 + r * 14 + 11, 1, 2)
    p.ring(44, 102, 17)                                   # the double knob
    p.ring(44, 102, 11)
    for y in range(24, 52, 5):                            # the speaker
        for x in range(232, 278, 5):
            p.draw.rectangle((x, y, x + 1, y + 1), fill=0)
    p.ring(254, 88, 29, 2)                                # the big knob
    p.ring(254, 88, 22)
    p.ring(266, 76, 5)
    for n, x, y in (("1", 250, 92), ("2", 44, 27), ("3", 44, 102), ("4", 151, 113), ("5", 44, 67), ("6", 151, 9)):
        p.number(x, y, n)
    p.text(151, 60, "Screen")
    p.save("the-front.png")


def wire():
    p = Picture()
    ground = 120
    p.line((0, ground), (295, ground), width=2)
    p.line((6, ground), (6, 58), (44, 30), (82, 58), (82, ground), width=2)      # a house
    p.box(54, 74, 74, 92)
    p.box(16, 78, 42, 90, 2, 2)                                                  # the radio, on a table
    p.line((12, 92), (46, 92))
    p.line((16, 92), (16, ground))
    p.line((42, 92), (42, ground))
    p.line((29, 78), (29, 70), (54, 70), (82, 50), (196, 34))                    # the wire
    p.ring(199, 33, 3)
    p.line((202, 32), (246, 26))
    p.line((258, ground), (258, 40), width=5)                                    # a tree
    for x, y, r in ((244, 26, 15), (262, 16, 15), (276, 32, 15), (258, 38, 14)):
        p.ring(x, y, r)
    for x, y, r in ((244, 26, 14), (262, 16, 14), (276, 32, 14), (258, 38, 13)):
        p.draw.ellipse((x - r, y - r, x + r, y + r), fill=1)
    p.text(172, 66, "5 to 10 m of wire")
    p.text(204, 16, "string", "right")
    p.line((206, 18), (222, 27))
    p.save("a-first-wire.png")


def side_bands():
    p = Picture()
    noise = random.Random(9)
    for left, line, name, where in ((8, 118, "LSB", "line on the right"), (158, 178, "USB", "line on the left")):
        points = []
        for x in range(left, left + 131):
            inside = line - 62 <= x <= line - 6 if name == "LSB" else line + 6 <= x <= line + 62
            points.append((x, 76 - (4 + noise.randrange(3) + (noise.randrange(22, 44) if inside else 0))))
        p.line(*points)
        p.line((left, 78), (left + 130, 78))
        p.line((line, 26), (line, 78), width=3)
        middle = left + 65
        p.text(middle, 12, name)
        p.text(middle, 94, "voice on its")
        p.text(middle, 113, "left side" if name == "LSB" else "right side")
    p.line((148, 4), (148, 124))
    p.save("side-bands.png")


def noise_kinds():
    p = Picture()
    noise = random.Random(5)
    left, right = 98, 291

    def humps(x):
        return 23 * math.exp(-((((x - left) % 32) - 16) / 4.5) ** 2)

    def gaps(x):
        return 0 if 135 <= x <= 153 or 219 <= x <= 243 else 19

    def rising(x):
        return 25 * ((right - x) / (right - left)) ** 2

    for base, name, shape in ((36, "a charger", humps), (78, "a network", gaps), (120, "nature", rising)):
        p.text(4, base - 12, name, "left")
        p.line(*((x, base - round(2 + shape(x) + noise.randrange(3))) for x in range(left, right + 1)))
        p.line((left, base + 2), (right, base + 2))
    p.save("noise-kinds.png")


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    for one in (what_it_hears, screen, front, wire, side_bands, noise_kinds):
        one()
