#!/usr/bin/env python3
"""Draws the pictures of the chapters Things to hear and The bands into data/guide/pictures, and makes their examples in
data/guide/examples. Diagrams are 296 x 128, black on white, one bit a dot. Signals are the strengths of made-up
signals, one byte a dot, the newest row on top as in the waterfall. Nothing here is a recording.

  python3 tools/guide/draw_bands.py            the pictures
  python3 tools/guide/draw_bands.py sounds     the examples too (needs the program flac)
"""
import json
import math
import os
import sys

import numpy as np
from PIL import Image

from draw_start import OUT, ROOT, Picture
from make_examples import save_sound

EXAMPLES = os.path.join(ROOT, "data", "guide", "examples")
RATE = 12000
WIDTH, HEIGHT = 296, 128

# What reaches you, by local hour, from 0 to 23, for stations 5000, 1500 and 300 km away. # voices, + only Morse and
# digital signals. Made by forecast_bands.py: ITU-R P.533, the middle of what it says for London, New York, Tokyo and
# Sydney. 160 m is worked out for 2 MHz, the lowest the method goes.
WINTER_SUMMER = ("Winter", "Summer")               # with 60 sunspots, about the average of 11 years
FEW_MANY = ("Few spots", "Many spots")             # with 10 and with 150 sunspots, in winter
FORECAST = {
    "160m": (WINTER_SUMMER,
             ("......+.................", "########+.........++####", "#########+++++++++######"),
             (".....+..................", "++++##+.............++++", "########++++++++++++####")),
    "80m": (WINTER_SUMMER,
            ("+++++++++..........+++++", "#########++.....+++#####", "############+++#########"),
            ("+++++++..............+++", "+++####+++........++++++", "##########++++++++######")),
    "60m": (WINTER_SUMMER,
            ("+++++++++.........++++++", "#########+++++++++######", "+++++++#############++++"),
            ("++++++++............++++", "########+++++++++++++###", "########################")),
    "40m": (WINTER_SUMMER,
            ("++++++++++.......+++++++", "####+++###+++++++#######", "++++..++##########+++++."),
            ("+++++++++..........+++++", "#########++++++++++#####", "+++++++################+")),
    "30m": (WINTER_SUMMER,
            ("++.....+++++....++++++++", "+++++.+#############++++", ".......++++###+++++....."),
            ("+++++++++++......+++++++", "##+++#########+#########", "+++..+++++++++++++++++++")),
    "20m": (WINTER_SUMMER,
            ("........+++++++++++.....", ".......+##########+++...", "........+++++++++......."),
            ("+++...++++++++++++++++++", "++++++++#############+++", "........++++++.....+++..")),
    "17m": (WINTER_SUMMER,
            (".........+++++++++......", "........+#######+++.....", "..........+++++........."),
            ("..........+++..++++++++.", "+.....++++++++++++++++++", "........................")),
    "15m": (FEW_MANY,
            (".............+..........", "........+++++++++.......", "........................"),
            ("........+++++++++++.....", ".......++########+++....", ".........+++++++++......")),
    "12m": (FEW_MANY,
            ("........................", ".........+++++++........", "........................"),
            ("..........++++++++......", "........++#####++++.....", ".........++++++++.......")),
}
# The sun: the smoothed number of spots, by year. NOAA's observed-solar-cycle-indices and its forecast of December 2026.
SPOTS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "sunspots.json")


def dots(p, x0, y0, x1, y1, step=3):
    """Stripes from corner to corner, for 'only Morse and digital'."""
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            if (x + y) % step == 0:
                p.draw.point((x, y), fill=0)


def arc(p, x, y, r, start, end, width=1, step=None):
    """Part of a circle, dashed when there's a step. Angles in degrees, 0 to the right, 90 up."""
    if step is None:
        p.draw.arc((x - r, y - r, x + r, y + r), -end, -start, fill=0, width=width)
        return
    a = start
    while a < end:
        p.draw.arc((x - r, y - r, x + r, y + r), -min(a + step * 0.55, end), -a, fill=0, width=width)
        a += step


def arrow(p, *points, width=2, head=6):
    p.line(*points, width=width)
    (x0, y0), (x1, y1) = points[-2:]
    a = math.atan2(y1 - y0, x1 - x0)
    p.draw.polygon([(x1, y1)] + [(x1 - head * math.cos(a + s), y1 - head * math.sin(a + s)) for s in (0.5, -0.5)], fill=0)


def aerial(p, x, y, high=20):
    """A mast on the ground at x, y, with waves at its top."""
    p.line((x, y), (x, y - high), width=3)
    for r in (5, 9):
        arc(p, x, y - high, r, 20, 160)


def house(p, x, y):
    """Where you are: a house, its left edge at x, on the ground at y."""
    p.draw.polygon([(x, y - 10), (x + 9, y - 18), (x + 18, y - 10)], fill=1, outline=0)
    p.box(x + 2, y - 10, x + 16, y)


def reach(name, titles, *halves):
    p = Picture()
    left, wide, high, top = 70, 98, 19, 23
    for row, km in enumerate(("5000 km", "1500 km", "300 km")):
        p.text(63, top + row * high + high // 2, km, "right")
    for half, (title, rows) in enumerate(zip(titles, halves)):
        x0 = left + half * (wide + 20)
        p.text(x0 + wide // 2, 9, title)
        for row, hours in enumerate(rows):
            y0 = top + row * high
            for h, what in enumerate(hours):
                a, b = x0 + round(h * wide / 24), x0 + round((h + 1) * wide / 24) - 1
                if what == "#":
                    p.draw.rectangle((a, y0 + 3, b, y0 + high - 3), fill=0)
                elif what == "+":
                    dots(p, a, y0 + 3, b, y0 + high - 3)
        for row in range(4):
            p.line((x0, top + row * high), (x0 + wide, top + row * high))
        for h in (0, 12, 24):
            x = x0 + round(h * wide / 24)
            p.line((x, top), (x, top + 3 * high + 4))
        p.text(x0 + wide // 2, 96, "noon")
        p.text(x0 - 4, 96, "0", "left")
        p.text(x0 + wide + 4, 96, "24", "right")
    p.text(left + wide + 10, 116, "hour of the day")
    p.save(f"band-{name}.png")


def sky():
    p = Picture()
    p.line((148, 0), (148, 127))
    ground, layer = 120, 32
    for half, title in ((0, "Day"), (150, "Night")):
        p.line((half, ground), (half + 145, ground), width=2)
        p.text(half + 4, 12, title, "left")
        p.line((half + 4, layer), (half + 143, layer), width=3)                  # the layer that sends them back
        aerial(p, half + 14, ground, 16)
        house(p, half + 122, ground)
    p.ring(110, 13, 6)
    for a in range(0, 360, 45):
        x, y = math.cos(math.radians(a)), math.sin(math.radians(a))
        p.line((110 + 8 * x, 13 + 8 * y), (110 + 12 * x, 13 + 12 * y))
    dots(p, 0, 66, 145, 77, 4)                                                   # the one that swallows them, by day
    arrow(p, (19, 98), (74, 34), (126, 99))                                      # high band
    p.text(118, 50, "high")
    p.line((21, 102), (52, 77), width=2)                                         # low band
    for i in range(3):
        p.line((55 + i * 6, 74 - i * 5), (57 + i * 6, 72 - i * 5), width=2)
    p.text(76, 96, "low")
    p.draw.ellipse((272, 4, 286, 18), fill=0)                                    # the moon
    p.draw.ellipse((277, 1, 291, 15), fill=1)
    arrow(p, (171, 101), (232, 35), (276, 99))
    p.text(272, 56, "low")
    arrow(p, (168, 96), (212, 3))
    p.text(220, 12, "high", "left")
    p.save("band-sky.png")


def am_night():
    p = Picture()
    p.line((148, 0), (148, 127))
    ground = 104
    for half, title in ((0, "Day"), (150, "Night")):
        p.line((half, ground), (half + 145, ground), width=2)
        p.text(half + 4, 13, title, "left")
        aerial(p, half + 20, ground, 24)
        house(p, half + 122, ground)
    for x in range(28, 101, 12):                                                   # along the ground, by day
        arc(p, 20, ground, x - 14, 0, 40)
    p.text(76, 119, "100 km")
    dots(p, 0, 34, 145, 46, 4)
    p.line((24, 78), (54, 47), width=2)
    for i in range(2):
        p.line((57 + i * 5, 44 - i * 6), (59 + i * 5, 42 - i * 6), width=2)
    p.line((210, 14), (295, 14), width=3)
    arrow(p, (174, 78), (230, 17), (276, 82))
    p.text(224, 119, "over 1000 km")
    p.save("hear-am-night.png")


def peaks(p, base, stations, x0=0, x1=295):
    """A spectrum line: stations at x, with a carrier so high and sound so high on both sides."""
    noise = np.random.default_rng(4)
    points = []
    for x in range(x0, x1 + 1):
        h = 3 + noise.integers(0, 3)
        for at, carrier, sound, half in stations:
            d = abs(x - at)
            if d <= 1:
                h = max(h, carrier)
            elif d <= half:
                h = max(h, sound * (1 - d / half / 2) + noise.integers(-3, 4))
        points.append((x, base - int(h)))
    p.line(*points)
    p.line((x0, base + 2), (x1, base + 2))


def medium():
    p = Picture()
    at = {40 + i * 60: khz for i, khz in enumerate((900, 909, 918, 927))}
    peaks(p, 92, [(40, 48, 22, 18), (100, 76, 34, 18), (160, 34, 14, 18), (220, 60, 28, 18)])
    for x, khz in at.items():
        p.line((x, 95), (x, 100))
        p.text(x, 110, str(khz))
    p.text(292, 110, "kHz", "right")
    p.line((40, 8), (100, 8))
    for x in (40, 100):
        p.line((x, 4), (x, 12))
    p.text(108, 8, "9 kHz", "left")
    p.save("band-medium.png")


def shortwave():
    p = Picture()
    first, last, left, right = 4, 27, 10, 286

    def at(mhz):
        return round(left + (mhz - first) / (last - first) * (right - left))

    for a, b in ((4.75, 5.06), (5.9, 6.2), (7.2, 7.45), (9.4, 9.9), (11.6, 12.1), (13.57, 13.87), (15.1, 15.8), (17.48, 17.9),
                 (18.9, 19.02), (21.45, 21.85), (25.67, 26.1)):
        p.draw.rectangle((at(a), 50, max(at(b), at(a) + 2), 84), fill=0)
    p.line((left, 87), (right, 87))
    for mhz in range(5, 28):
        p.line((at(mhz), 87), (at(mhz), 95 if mhz % 5 == 0 else 91))
    for mhz in (5, 10, 15, 20, 25):
        p.text(at(mhz), 106, str(mhz))
    for a, b, word in ((4.6, 10.1, "Night"), (11.3, 26.3, "Day")):
        p.line((at(a), 42), (at(a), 36), (at(b), 36), (at(b), 42))
        p.text((at(a) + at(b)) // 2, 22, word)
    p.save("band-shortwave.png")


def cb():
    p = Picture()
    noise = np.random.default_rng(12)
    for n in range(1, 41):
        x = 9 + (n - 1) * 7
        high = {9: 26, 19: 60, 14: 22, 27: 34, 31: 16}.get(n, int(noise.integers(2, 7)))
        p.draw.rectangle((x, 84 - high, x + 4, 84), fill=0)
    p.line((6, 87), (290, 87))
    for n in (1, 9, 19, 30, 40):
        p.line((11 + (n - 1) * 7, 87), (11 + (n - 1) * 7, 92))
        p.text(min(11 + (n - 1) * 7, 284), 104, str(n))
    p.text(67, 44, "help")
    p.text(137, 12, "the road")
    p.save("band-cb.png")


def sun():
    data = json.load(open(SPOTS, encoding="utf-8"))
    p = Picture()
    first, last, left, right, base = 2009, 2031, 8, 290, 98

    def at(year, spots):
        return round(left + (year - first) / (last - first) * (right - left)), round(base - spots * 0.44)

    seen = [at(y, s) for y, s in data["seen"]]
    p.draw.polygon([(seen[0][0], base)] + seen + [(seen[-1][0], base)], fill=0)
    dashes = [at(y, s) for y, s in data["seen"][-1:] + data["forecast"]]
    for a, b in list(zip(dashes, dashes[1:]))[::2]:
        p.line(a, b, width=2)
    p.line((left, base), (right, base))
    for year in (2010, 2015, 2020, 2025, 2030):
        x = at(year, 0)[0]
        p.line((x, base), (x, base + 6))
        p.text(min(x, 276), base + 18, str(year))
    p.text(at(2015, 0)[0], 12, "sunspots")
    p.save("band-10m.png")


def curved(p, y, sag):
    """The ground, bent a little: y in the middle, `sag` lower at the edges. Gives back its height at x."""
    def ground(x):
        return round(y + sag * ((x - 148) / 148) ** 2)
    p.line(*[(x, ground(x)) for x in range(0, 296)], width=2)
    return ground


def six():
    p = Picture()
    ground = curved(p, 100, 16)
    aerial(p, 24, ground(24), 16)
    house(p, 254, ground(262))
    p.draw.ellipse((116, 20, 180, 30), fill=0)                                   # the patch
    arrow(p, (30, 92), (146, 31), (256, 90))
    p.line((148, 42), (148, 96))
    for y, d in ((42, 5), (96, -5)):
        p.line((144, y + d), (148, y), (152, y + d))
    p.text(156, 80, "100 km", "left")
    p.text(148, 118, "1000 to 2000 km")
    p.save("band-6m.png")


def fm():
    p = Picture()
    ground = curved(p, 84, 40)
    p.draw.polygon([(10, ground(10) + 3), (52, 44), (94, ground(94) + 3)], fill=1)
    p.line((10, ground(10)), (52, 44), (94, ground(94)), width=2)
    aerial(p, 52, 46, 22)
    house(p, 146, ground(156))
    house(p, 262, ground(270))
    arrow(p, (56, 26), (146, 68))
    arrow(p, (56, 22), (290, 66))
    p.text(152, 106, "hears it")
    p.text(230, 28, "too low")
    p.line((240, 38), (266, 96))
    p.save("band-fm.png")


def aircraft(p, x, y):
    p.draw.polygon([(x - 13, y - 2), (x + 10, y - 2), (x + 14, y), (x + 10, y + 2), (x - 13, y + 2)], fill=0)
    p.draw.polygon([(x - 13, y - 2), (x - 17, y - 9), (x - 13, y - 9), (x - 7, y - 2)], fill=0)
    p.draw.polygon([(x - 2, y + 1), (x - 9, y + 9), (x - 5, y + 9), (x + 5, y + 1)], fill=0)
    p.draw.polygon([(x - 2, y - 1), (x - 7, y - 7), (x - 4, y - 7), (x + 5, y - 1)], fill=0)


def line_of_sight():
    p = Picture()
    ground = curved(p, 84, 34)
    house(p, 20, ground(30))
    p.line((29, ground(29) - 18), (29, ground(29) - 28), width=2)
    x, y = 268, ground(268)                                                      # the tower
    p.draw.rectangle((x - 3, y - 16, x + 3, y), fill=0)
    p.draw.polygon([(x - 8, y - 24), (x + 8, y - 24), (x + 5, y - 16), (x - 5, y - 16)], fill=0)
    aircraft(p, 256, 20)
    arrow(p, (238, 24), (34, 70))
    p.line((262, 86), (190, 78), width=2)                                        # the tower's waves end at the ground
    p.line((187, 74), (187, 90), width=3)
    p.text(124, 26, "you hear it")
    p.text(222, 58, "you don't")
    p.save("hear-line-of-sight.png")


def two_parts():
    p = Picture()
    left, right = 12, 284

    def at(mhz):
        return round(left + (mhz - 100) / 38 * (right - left))

    p.box(at(108), 40, at(118), 78, 2)
    p.box(at(118), 40, at(137), 78, 2)
    dots(p, at(100), 40, at(108) - 2, 78, 4)
    p.text((at(100) + at(108)) // 2, 59, "FM", clear=True)
    p.text((at(118) + at(137)) // 2, 59, "voices")
    p.text((at(108) + at(118)) // 2, 59, "beacons")
    for mhz in (108, 118, 137):
        p.line((at(mhz), 78), (at(mhz), 86))
        p.text(at(mhz), 98, str(mhz))
    p.text(right, 117, "MHz", "right")
    x = at(121.5)
    p.line((x, 40), (x, 26))
    p.text(x, 16, "121.5 emergency")
    p.save("band-air.png")


def numbers():
    p = Picture()
    p.box(40, 4, 256, 123, 2, 4)
    some = np.random.default_rng(62)
    for row in range(5):
        y = 20 + row * 22
        p.text(148, y, "  ".join("".join(str(d) for d in some.integers(0, 10, 5)) for _ in range(3)))
        p.line((48, y + 11), (248, y + 11))
    p.save("hear-numbers.png")


def ham_band():
    p = Picture()
    parts = ((8, 82, "Morse"), (82, 156, "digital"), (156, 288, "voices"))
    noise = np.random.default_rng(3)
    for x0, x1, word in parts:
        p.box(x0, 24, x1, 88)
        p.text((x0 + x1) // 2, 12, word)
    for x in (22, 38, 55, 68):                                                   # thin, broken lines
        y = 28
        while y < 82:
            long = int(noise.choice((2, 6)))
            p.line((x, y), (x, min(y + long, 85)), width=2)
            y += long + 4
    for x in range(90, 150, 9):                                                  # many of the same width
        for y in (30, 58):
            p.draw.rectangle((x, y, x + 3, y + 22), fill=0)
    for x in (172, 212, 250):                                                    # broad and restless
        for y in range(28, 85):
            if (y // 9 + x) % 3:
                for d in range(24):
                    if noise.random() < 0.55 - d * 0.015:
                        p.draw.point((x + d, y), fill=0)
    arrow(p, (8, 102), (286, 102))
    p.text(148, 117, "higher frequency")
    p.save("hear-ham-band.png")


def beacon():
    p = Picture()
    x = 14
    p.text(48, 14, "its name")
    for letter in ("-.", "-----", "-.-.", ".-", ".-..", ".-.."):                 # N0CALL
        for sign in letter:
            long = 2 if sign == "." else 5
            p.draw.rectangle((x, 60, x + long - 1, 90), fill=0)
            x += long + 1
        x += 2
    for i, (watts, high) in enumerate((("100 W", 62), ("10", 46), ("1", 30), ("0.1", 14))):
        left = 122 + i * 43
        p.draw.rectangle((left, 90 - high, left + 34, 90), fill=0)
        p.text(left + 17, 104, watts)
    p.line((8, 92), (292, 92))
    p.text(204, 14, "four tones")
    p.text(148, 119, "ten seconds")
    p.line((8, 119), (92, 119))
    p.line((204, 119), (292, 119))
    p.save("hear-beacon.png")


def pirates():
    p = Picture()

    def at(mhz):
        return round(12 + (mhz - 5.88) / 0.5 * 272)

    noise = np.random.default_rng(8)
    peaks(p, 84, [(at(5.9 + i * 0.03), int(noise.integers(34, 60)), int(noise.integers(12, 26)), 8) for i in range(11)]
          + [(at(6.24), 24, 10, 7), (at(6.29), 32, 14, 7), (at(6.325), 18, 8, 7)], 12, 284)
    for mhz in (5.9, 6.0, 6.1, 6.2, 6.3):
        p.line((at(mhz), 86), (at(mhz), 92))
        p.text(at(mhz), 104, f"{mhz:.1f}")
    p.text(292, 119, "MHz", "right")
    p.text(at(6.05), 12, "big stations")
    p.text(at(6.28), 12, "pirates")
    p.line((at(6.2), 6), (at(6.2), 84))
    p.save("hear-pirates.png")


# Signals: made as sound or as strengths, then drawn as the waterfall would

def strengths(sound, low, high, seconds, name):
    """The waterfall of `sound` from low to high in Hz, the last second on top."""
    size = 2048
    window = np.hanning(size)
    rows = []
    for row in range(HEIGHT):
        middle = int(row / (HEIGHT - 1) * (seconds * RATE - size))
        rows.append(np.abs(np.fft.rfft(sound[middle:middle + size] * window)) ** 2)
    power = np.array(rows)[::-1]
    hz = np.fft.rfftfreq(size, 1 / RATE)
    edges = np.linspace(low, high, WIDTH + 1)
    out = np.empty((HEIGHT, WIDTH))
    for x in range(WIDTH):
        inside = (hz >= edges[x]) & (hz < edges[x + 1])
        out[:, x] = power[:, inside].max(axis=1) if inside.any() else power[:, np.abs(hz - edges[x]).argmin()]
    save(out, name)


def save(power, name):
    """Strengths as bytes: the noise at about 34, and 4.4 a decibel above it."""
    db = 10 * np.log10(power + 1e-12)
    grey = 34 + (db - np.median(db)) * 4.4
    Image.fromarray(np.clip(grey, 0, 255).astype(np.uint8), "L").save(os.path.join(OUT, name + ".png"), optimize=True)


def noise(seconds, level, seed, high=2700):
    """Hiss as a receiver gives it: up to `high` Hz."""
    n = int(seconds * RATE)
    f = np.fft.rfft(np.random.default_rng(seed).normal(0, 1, n))
    hz = np.fft.rfftfreq(n, 1 / RATE)
    f *= 1 / (1 + (hz / high) ** 16) * np.clip(hz / 150, 0, 1)
    out = np.fft.irfft(f, n)
    return out / out.std() * level


def tone(hz, seconds, rise=0.005):
    t = np.arange(int(seconds * RATE)) / RATE
    edge = np.clip(np.minimum(t, t[-1] - t) / rise, 0, 1)
    return np.sin(2 * np.pi * hz * t) * (0.5 - 0.5 * np.cos(np.pi * edge))


def put(sound, at, piece, level=1.0):
    a = int(at * RATE)
    b = min(a + len(piece), len(sound))
    if b > a:
        sound[a:b] += piece[:b - a] * level


def chords(sound, at, level):
    """SELCAL: two tones together for a second, a fifth of a second of quiet, two others for a second."""
    for start, pair in ((0, (346.7, 716.1)), (1.2, (426.6, 1083.9))):
        for hz in pair:
            put(sound, at + start, tone(hz, 1.0, 0.02), level)


def selcal(seconds=9):
    sound = noise(seconds, 0.10, 5)
    chords(sound, 1.2, 0.4)
    chords(sound, 5.6, 0.4)
    return sound


def clock(seconds=12):
    """WWV from four seconds before the minute: a tick every second but the 59th, a long one on the minute, then a tone."""
    sound = noise(seconds, 0.05, 6, 4000)
    for second in range(seconds):
        at = second + 0.02
        if second == 3:
            continue
        if second == 4:
            put(sound, at, tone(1000, 0.8), 0.9)
            continue
        put(sound, at, tone(1000, 0.005, 0.0005), 0.9)
        if second > 4:
            put(sound, at + 0.03, tone(500, 0.955), 0.35)
    return sound


def buzz(seconds=12):
    sound = noise(seconds, 0.10, 7)
    t = np.arange(int(1.2 * RATE)) / RATE
    rng = np.random.default_rng(2)
    one = sum(np.sin(2 * np.pi * n * 111 * t + rng.uniform(0, 6)) / (1 + (n - 3) ** 2 / 14) for n in range(1, 18))
    one *= np.clip(np.minimum(t, t[-1] - t) / 0.02, 0, 1)
    one /= np.abs(one).max()
    at = 0.4
    while at < seconds:
        put(sound, at, one, 0.8)
        at += 2.4
    return sound


MORSE = {"N": "-.", "0": "-----", "C": "-.-.", "A": ".-", "L": ".-.."}


def name_and_tones(seconds=12):
    """One place in the beacon chain: its callsign at 22 words a minute, then a second each with 100, 10, 1 and 0.1 watts."""
    sound = noise(seconds, 0.05, 8, 900)
    dot, at = 1.2 / 22, 1.0
    for letter in "N0CALL":
        for sign in MORSE[letter]:
            long = dot * (1 if sign == "." else 3)
            put(sound, at, tone(700, long), 0.7)
            at += long + dot
        at += 2 * dot
    at += 4 * dot
    for step in range(4):
        put(sound, at, tone(700, 1.0), 0.7 / math.sqrt(10) ** step)
        at += 1.12
    return sound


def am_band():
    """A piece of a shortwave band, 74 kHz wide: carriers, each with its sound on both sides."""
    rng = np.random.default_rng(21)
    out = rng.exponential(1.0, (HEIGHT, WIDTH))
    x = np.arange(WIDTH)
    for at, db, half in ((28, 26, 18), (68, 40, 18), (108, 17, 16), (148, 33, 18), (208, 45, 18), (248, 22, 16), (278, 14, 14)):
        slow = np.convolve(rng.normal(0, 1, HEIGHT + 30), np.ones(30) / 5.5, "valid")[:HEIGHT] * 3.0          # fading
        talk = np.convolve(rng.random(HEIGHT + 4), np.ones(4) / 4, "valid")[:HEIGHT] * 16 - 8                 # words and gaps
        shape = np.exp(-((np.abs(x - at) - 3) / (half * 0.55)) ** 2) * (np.abs(x - at) <= half)
        side = 10 ** ((db - 17 + slow + talk)[:, None] / 10) * shape * rng.exponential(1.0, (HEIGHT, WIDTH))
        mirror = np.clip(2 * at - x, 0, WIDTH - 1)
        out += np.where(x <= at, side, side[:, mirror])
        out += 10 ** ((db + slow)[:, None] / 10) * (np.abs(x - at) <= 1)
    save(out, "hear-shortwave")


def pictures():
    for name, (titles, *halves) in FORECAST.items():
        reach(name, titles, *halves)
    for one in (sky, am_night, medium, shortwave, cb, sun, six, fm, line_of_sight, two_parts, numbers, ham_band, beacon, pirates, am_band):
        one()
    strengths(selcal()[int(0.7 * RATE):], 0, 1800, 3.6, "hear-selcal")
    strengths(clock(), 0, 1500, 12, "hear-time")
    strengths(buzz(), 0, 3000, 12, "hear-buzzer")


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    pictures()
    if "sounds" in sys.argv[1:]:
        os.makedirs(EXAMPLES, exist_ok=True)
        for name, make in (("hear-selcal", selcal), ("hear-time", clock), ("hear-buzzer", buzz), ("hear-beacon", name_and_tones)):
            save_sound(name, make())
