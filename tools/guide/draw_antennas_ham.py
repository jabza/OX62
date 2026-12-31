#!/usr/bin/env python3
"""Draws the pictures of the Field guide's chapters Antennas and Ham radio: black lines on white, 296 x 128, one bit.

  python3 tools/guide/draw_antennas_ham.py [folder]     data/guide/pictures if no folder is given

Capitals are 11 dots high, so they stay readable on the radio. Each picture is a function below with its file's name.
"""
import math
import os
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
FONTS = os.path.join(HERE, "..", "display", "fonts")
W, H = 296, 128
SMALL = ImageFont.truetype(os.path.join(FONTS, "ShareTechMono-Regular.ttf"), 17)
BIG = ImageFont.truetype(os.path.join(FONTS, "ShareTechMono-Regular.ttf"), 38)      # its 0 has a stroke, unlike its O
SPACE = 6            # between two words: a whole letter is wider than these small pictures have room for


class Picture:
    def __init__(self):
        self.image = Image.new("1", (W, H), 1)
        self.d = ImageDraw.Draw(self.image)
        self.d.fontmode = "1"

    def line(self, *points, width=2):
        self.d.line(points, fill=0, width=width)

    def dashes(self, x1, y1, x2, y2, on=5, off=4, width=1):
        length = math.hypot(x2 - x1, y2 - y1)
        for i in range(0, int(length), on + off):
            a, b = i / length, min(i + on, length) / length
            self.line(x1 + (x2 - x1) * a, y1 + (y2 - y1) * a, x1 + (x2 - x1) * b, y1 + (y2 - y1) * b, width=width)

    def curve(self, f, x1, x2, width=2, dashed=False):
        run = []
        for i in range(x2 - x1 + 1):
            if dashed and i % 9 > 4:
                if len(run) > 1:
                    self.line(*run, width=width)
                run = []
                continue
            run.append((x1 + i, f(x1 + i)))
        if len(run) > 1:
            self.line(*run, width=width)

    def text(self, x, y, words, anchor="lt", font=SMALL, clear=False):
        """y is the top of a capital letter, or its middle with anchor ?m."""
        box = self.d.textbbox((0, 0), "H", font=font, anchor="ls")
        cap = box[3] - box[1]
        widths = [round(self.d.textlength(w, font=font)) for w in words.split(" ")]
        wide = sum(widths) + SPACE * (len(widths) - 1)
        x -= {"l": 0, "m": wide / 2, "r": wide}[anchor[0]]
        y -= cap / 2 if anchor[1] == "m" else 0
        x, y = round(x), round(y)
        if clear:
            self.d.rectangle((x - 3, y - 2, x + wide + 2, y + cap + 2), fill=1)
        for word, width in zip(words.split(" "), widths):
            self.d.text((x, y + cap), word, font=font, fill=0, anchor="ls")
            x += width + SPACE

    def head(self, x, y, angle, size=6):
        """An arrow's head at x, y, pointing to angle in degrees: 0 is right, 90 is up."""
        a = math.radians(angle)
        tip = (x, y)
        back = [(x - size * math.cos(a + s), y + size * math.sin(a + s)) for s in (0.5, -0.5)]
        self.d.polygon([tip, *back], fill=0)

    def between(self, x1, x2, y, words):
        """A measure: <--- words --->"""
        self.line(x1 + 1, y, x2 - 1, y, width=1)
        self.head(x1, y, 180)
        self.head(x2, y, 0)
        self.text((x1 + x2) / 2, y, words, "mm", clear=True)

    def box(self, x1, y1, x2, y2, width=2, fill=None):
        self.d.rectangle((x1, y1, x2, y2), outline=0, width=width, fill=fill)

    def ring(self, x, y, r, width=2, fill=None):
        self.d.ellipse((x - r, y - r, x + r, y + r), outline=0, width=width, fill=fill)

    def ground(self, x1, x2, y):
        self.line(x1, y, x2, y)
        for x in range(x1 + 6, x2, 12):
            self.line(x, y + 2, x - 4, y + 6, width=1)

    def tree(self, x, y, top):
        """A tree standing on y, with its crown's middle at top."""
        self.line(x, y, x, top + 14, width=4)
        for dx, dy, r in ((-9, 4, 10), (9, 4, 10), (0, -6, 12)):
            self.ring(x + dx, top + dy, r)
        for dx, dy, r in ((-9, 4, 8), (9, 4, 8), (0, -6, 10)):
            self.d.ellipse((x + dx - r, top + dy - r, x + dx + r, top + dy + r), fill=1)

    def radio(self, x, y):
        """A small radio standing on y."""
        self.box(x, y - 15, x + 28, y)
        self.box(x + 3, y - 12, x + 15, y - 5, width=1)
        self.ring(x + 22, y - 8, 3, fill=0)


def ant_wave(p):
    x1, x2, middle = 24, 272, 34
    p.curve(lambda x: middle - 25 * math.sin((x - x1) / (x2 - x1) * 2 * math.pi), x1, x2)
    p.dashes(x1, middle, x2, middle)
    p.between(x1, x2, 72, "one wave: 20 m")
    p.line(x1, 94, 82, 94, width=3)
    p.line(90, 94, 148, 94, width=3)
    p.ring(86, 94, 3)
    p.between(x1, 148, 113, "10 m")
    p.text(164, 88, "a wire for")
    p.text(164, 107, "the 20m band")


def ant_dipole(p):
    ground, wire = 118, 26
    p.ground(6, 290, ground)
    p.tree(24, ground, 24)
    p.tree(272, ground, 24)
    p.dashes(38, wire, 62, wire, 2, 2)
    p.dashes(234, wire, 258, wire, 2, 2)
    p.line(64, wire, 143, wire, width=3)
    p.line(153, wire, 232, wire, width=3)
    p.ring(62, wire, 3)
    p.ring(234, wire, 3)
    p.box(143, wire - 4, 153, wire + 4)
    p.line(148, wire + 4, 148, 92, 160, 108, 172, 108)
    p.radio(172, ground - 1)
    p.text(103, 6, "5 m", "mt")
    p.text(193, 6, "5 m", "mt")
    p.text(156, 58, "cable")
    p.text(56, 46, "string", "lt")
    p.line(54, 48, 48, 32, width=1)


def ant_small(p):
    ground = 104
    p.ground(6, 290, ground)
    p.radio(50, ground - 1)
    p.line(56, ground - 16, 56, 62)
    for y in range(50, 62, 4):
        p.line(50, y + 2, 62, y - 1)
    p.line(56, 50, 56, 6)
    p.text(74, 14, "whip")
    p.text(74, 48, "coil")
    p.line(78, ground - 8, 92, ground - 8, 100, ground - 4, 270, ground - 4, width=3)
    p.between(100, 270, 82, "a quarter wave")
    p.text(185, 111, "a wire on the grass", "mt", clear=True)


def ant_height(p):
    for x, name in ((0, "Low: nearby"), (150, "High: far away")):
        p.text(x + 73, 4, name, "mt")
    p.line(148, 0, 148, 127, width=1)
    ground = 118
    for x1, x2 in ((4, 142), (154, 292)):
        p.ground(x1, x2, ground)
        p.dashes(x1, 24, x2, 24, 7, 4, 2)
    # Low: up, and down again close by
    p.line(73, ground, 73, 96)
    p.ring(73, 95, 3, fill=0)
    for s in (-1, 1):
        p.line(73 + 3 * s, 90, 73 + 18 * s, 26, 73 + 33 * s, 108, width=1)
        p.head(73 + 34 * s, 114, -80 if s > 0 else -100)
    # High: out, and down far away
    p.line(168, ground, 168, 62)
    p.ring(168, 61, 3, fill=0)
    p.line(173, 58, 219, 26, 279, 109, width=1)
    p.head(283, 114, -54)


def ant_swr(p):
    left, bottom, right = 34, 88, 286
    p.line(left, 8, left, bottom, right, bottom)

    def dip(best):
        return lambda x: max(8, bottom - 12 - 66 * min(1, (abs(x - best) / 78) ** 1.4))
    p.curve(dip(160), 82, 238, width=3)
    p.curve(dip(76), 38, 150, width=1, dashed=True)
    p.curve(dip(244), 170, 282, width=1, dashed=True)
    p.text(42, 8, "SWR")
    p.text(18, bottom - 18, "1")
    p.dashes(left, bottom - 12, right, bottom - 12, 1, 3)
    p.text(76, 93, "too long", "mt")
    p.text(160, 93, "right", "mt")
    p.text(290, 93, "too short", "rt")
    p.text(160, 112, "frequency", "mt")
    p.line(206, 118, 280, 118, width=1)
    p.head(284, 118, 0)


def ant_safe(p):
    ground = 104
    p.ground(6, 290, ground)
    # The house with its mast
    p.box(14, 74, 50, ground)
    p.line(10, 75, 32, 58, 54, 75)
    p.line(64, ground, 64, 48, width=3)
    p.line(64, 49, 96, 62, width=1)
    p.line(64, 49, 40, 62, width=1)
    # The power line
    p.line(262, ground, 262, 14, width=4)
    p.line(240, 24, 284, 24, width=3)
    for x in (243, 262, 281):
        p.line(x, 18, x, 24)
    for x in (243, 281):
        p.line(x, 18, x - 24, 24, width=1)
        p.line(x, 18, min(295, x + 14), 22, width=1)
    p.line(76, 50, 76, ground - 4, width=1)
    p.head(76, 49, 90)
    p.head(76, ground - 2, -90)
    p.text(82, 78, "1")
    p.between(67, 259, 117, "2 or more")
    p.text(142, 30, "Not near this", "mt")
    p.line(204, 34, 226, 30, width=1)
    p.head(230, 29, 12)


def ham_callsign(p):
    y1, y2 = 8, 58
    parts = [(14, 48, "N"), (52, 86, "0"), (90, 180, "CALL"), (196, 246, "/P")]
    for x1, x2, t in parts:
        p.box(x1, y1, x2, y2)
        p.text((x1 + x2) / 2, (y1 + y2) / 2, t, "mm", BIG)
    p.line(31, y2, 31, 104, width=1)
    p.line(69, y2, 69, 82, width=1)
    p.line(135, y2, 135, 104, width=1)
    p.line(221, y2, 221, 70, width=1)
    p.text(6, 108, "country")
    p.text(69, 86, "number", "mt")
    p.text(84, 108, "their own letters")
    p.text(221, 74, "away from home", "mt")


def ham_power(p):
    left = 64
    step = 24

    def x(s):
        return left + (s - 1) * step
    for i, (name, s) in enumerate((("100 W", 9), ("8 W", 7.2))):
        y = 12 + i * 40
        p.text(4, y + 11, name, "lm")
        p.box(left - 4, y, x(9) + 22, y + 22, width=1)
        p.d.rectangle((left, y + 4, x(s), y + 18), fill=0)
    p.line(left, 88, x(9), 88, width=1)
    for s in range(1, 10):
        p.line(x(s), 84 if s % 2 else 86, x(s), 91, width=1)
        if s % 2:
            p.text(x(s), 94, f"S{s}" if s in (1, 9) else str(s), "mt")
    p.text(148, 111, "how strong they hear you", "mt")


def ham_hills(p):
    ground = 104
    p.line(4, ground, 100, ground)
    # The hill, with somebody and a wire on it
    p.line(100, ground, 138, 84, 176, 60, 206, 46, 232, 46, 262, 66, 292, 84)
    p.line(4, 107, 292, 107, width=1)
    p.ring(212, 27, 4)
    p.line(212, 31, 212, 39, 208, 46)
    p.line(212, 39, 216, 46)
    p.line(212, 33, 219, 37)
    p.box(219, 35, 227, 41, width=1)
    p.line(244, 53, 244, 8)
    p.line(244, 10, 274, 74, width=1)
    p.line(244, 10, 230, 44, width=1)
    # The house, with somebody listening
    p.box(28, 74, 66, ground)
    p.line(22, 75, 47, 56, 72, 75)
    p.line(82, ground, 82, 46)
    p.line(82, 48, 58, 64, width=1)
    for r in (16, 25, 34):
        p.d.arc((82 - r, 40 - r, 82 + r, 40 + r), -42, 20, fill=0, width=2)
        p.d.arc((206 - r, 24 - r, 206 + r, 24 + r), 160, 222, fill=0, width=2)
    p.text(46, 113, "hunter", "mt")
    p.text(224, 113, "activator", "mt")


def ham_card(p):
    p.box(8, 4, 287, 123)
    p.box(11, 7, 284, 120, width=1)
    p.text(22, 18, "N0CALL", font=BIG)
    p.text(274, 18, "To DL0CALL", "rt")
    p.text(274, 37, "73, Sam", "rt")
    xs = [20, 96, 150, 204, 275]
    for y in (64, 86, 111):
        p.line(xs[0], y, xs[-1], y, width=1)
    for x in xs:
        p.line(x, 64, x, 111, width=1)
    for i, (a, b) in enumerate((("Date", "31 Dec"), ("UTC", "14:30"), ("MHz", "14.2"), ("Report", "59"))):
        middle = (xs[i] + xs[i + 1]) / 2 + 1
        p.text(middle, 75, a, "mm")
        p.text(middle, 99, b, "mm")


PICTURES = {"ant-wave": ant_wave, "ant-dipole": ant_dipole, "ant-small": ant_small, "ant-height": ant_height,
            "ant-swr": ant_swr, "ant-safe": ant_safe, "ham-callsign": ham_callsign, "ham-power": ham_power,
            "ham-hills": ham_hills, "ham-card": ham_card}


def main():
    folder = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "..", "data", "guide", "pictures")
    for name, draw in PICTURES.items():
        p = Picture()
        draw(p)
        p.image.save(os.path.join(folder, name + ".png"), optimize=True)
    print(len(PICTURES), "pictures")


if __name__ == "__main__":
    main()
