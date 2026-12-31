#!/usr/bin/env python3
"""Makes src/display/icons.hpp and icons.cpp: python3 tools/display/make_icons.py (needs Pillow and numpy)

An icon is only how much of each dot is covered; the theme gives the colour. There are two of each: smooth, and
one for 1-bit where a dot is ink or not. To add one: put its Tabler SVG in tools/display/icons and a line in LIST,
or draw it in icons/mkicons.py."""
import math
import pathlib
import re
import sys

import numpy
from PIL import Image, ImageDraw

HERE = pathlib.Path(__file__).resolve().parent
OUT = HERE.parents[1] / "src/display"
sys.path.insert(0, str(HERE / "icons"))
import mkicons  # noqa: E402

# Tabler's drawings are 24 x 24 with strokes 2 wide. (name here, file, size)
LIST = [(n.replace("-", "_"), n, 18) for n in (
    "bulb", "palette", "chart-histogram", "adjustments-horizontal", "plug-connected", "ear", "volume", "cpu",
    "arrows-horizontal", "devices", "key", "login", "microphone", "shield", "user", "world", "wifi", "antenna",
    "broadcast", "network", "settings", "router")]
LIST += [("page_radio", "broadcast", 20), ("page_transmit", "antenna", 20), ("page_display", "device-desktop", 20),
         ("page_connect", "network", 20), ("page_system", "settings", 20)]
LIST += [("arrow", "chevron-right", 22), ("back", "chevron-left", 20), ("lock", "lock", 20), ("wifi_big", "wifi", 28), ("router_big", "router", 34),
         ("ok", "circle-check", 26), ("info", "info-circle", 26), ("warn", "alert-triangle", 26),
         ("err", "circle-x", 26), ("ready", "circle-check", 74), ("app_logbook", "notebook", 36),
         ("app_guide", "book", 36), ("app_explore", "compass", 36), ("app_cb", "truck", 36),
         ("app_watch", "moon-stars", 36),
         ("app_noise", "bolt", 36), ("app_birdies", "feather", 36),
         ("app_terminal", "terminal-2", 36)]
APPS = {"app_digital": "modes", "app_morse": "trainer", "app_scanner": "scan", "app_antenna": "swr",
        "app_bands": "bands", "app_activity": "gps", "app_broadcasts": "broadcasts", "app_flights": "flights",
        "app_weather": "meteo", "app_memories": "channels", "app_settings": "settings"}
FINER = 8  # drawn this many times larger, then made smaller


def arc(p, rx, ry, turn, large, sweep, q):
    """The points of an SVG arc from p to q (W3C, SVG 1.1, F.6.5). Tabler never turns its ellipses."""
    if p == q or not rx or not ry:
        return [q]
    x, y = (p[0] - q[0]) / 2, (p[1] - q[1]) / 2
    grow = math.sqrt(max(1, (x / rx) ** 2 + (y / ry) ** 2))
    rx, ry = rx * grow, ry * grow
    below = (rx * y) ** 2 + (ry * x) ** 2
    share = math.sqrt(max(0, (rx * ry) ** 2 - below) / below) * (1 if large != sweep else -1)
    cx, cy = share * rx * y / ry, -share * ry * x / rx
    a0, a1 = math.atan2((y - cy) / ry, (x - cx) / rx), math.atan2((-y - cy) / ry, (-x - cx) / rx)
    if sweep and a1 < a0:
        a1 += 2 * math.pi
    if not sweep and a1 > a0:
        a1 -= 2 * math.pi
    mx, my = (p[0] + q[0]) / 2 + cx, (p[1] + q[1]) / 2 + cy
    return [(mx + rx * math.cos(a0 + (a1 - a0) * i / 24), my + ry * math.sin(a0 + (a1 - a0) * i / 24))
            for i in range(1, 25)]


def strokes(path):
    """Every line of an SVG path as a list of points."""
    out, at, start = [], (0, 0), (0, 0)
    for letter, rest in re.findall(r"([MmLlHhVvCcAaZz])([^MmLlHhVvCcAaZz]*)", path):
        n = [float(v) for v in re.findall(r"-?(?:\d*\.\d+|\d+)", rest)]
        kind, near = letter.upper(), letter.islower()
        if kind == "Z":
            out[-1].append(start)
            at = start
            continue
        size = {"M": 2, "L": 2, "H": 1, "V": 1, "C": 6, "A": 7}[kind]
        for i in range(0, len(n), size):
            v, (x, y) = n[i:i + size], at if near else (0, 0)
            if kind == "H":
                to = (x + v[0], at[1])
            elif kind == "V":
                to = (at[0], y + v[0])
            else:
                to = (x + v[-2], y + v[-1])
            if kind == "M" and i == 0:
                out.append([to])
                start = to
            elif kind == "C":
                a, b = (x + v[0], y + v[1]), (x + v[2], y + v[3])
                for t in (j / 24 for j in range(1, 25)):
                    k = (1 - t) ** 3, 3 * t * (1 - t) ** 2, 3 * t * t * (1 - t), t ** 3
                    out[-1].append(tuple(sum(w * c[d] for w, c in zip(k, (at, a, b, to))) for d in (0, 1)))
            elif kind == "A":
                out[-1] += arc(at, v[0], v[1], v[2], v[3], v[4], to)
            else:
                out[-1].append(to)
            at = to
    return out


def split_flags(path):
    """Tabler writes the two flags of an arc and the number after them without spaces."""
    number = r"-?(?:\d*\.\d+|\d+)"
    one = rf"(\s*{number}[\s,]*{number}[\s,]*{number}[\s,]*)([01])[\s,]*([01])[\s,]*({number}[\s,]*{number})"
    return re.sub(r"([Aa])([^MmLlHhVvCcAaZz]*)",
                  lambda m: m[1] + re.sub(one, r"\1 \2 \3 \4 ", m[2]), path)


def tabler(file, size):
    text = (HERE / "icons" / (file + ".svg")).read_text()
    big = size * FINER
    scale = big / 24
    image = Image.new("L", (big, big))
    pen = ImageDraw.Draw(image)
    for path in re.findall(r'<path d="([^"]+)"', text):
        for line in strokes(split_flags(path)):
            points = [(x * scale, y * scale) for x, y in line]
            pen.line(points, fill=255, width=round(2 * scale), joint="curve")
            for x, y in points:  # round ends and corners
                pen.ellipse((x - scale, y - scale, x + scale, y + scale), fill=255)
    return numpy.asarray(image.resize((size, size), Image.BOX), float) / 255


def app(name):
    pen = mkicons.Pen(36)
    mkicons.ICONS[name](pen)
    return (numpy.asarray(pen.out(36), float)[..., 3] / 255, numpy.asarray(pen.out_1bit(36), float)[..., 3] / 255)


def bytes_of(mask):
    values = [str(int(v * 255 + .5)) for v in mask.flat]
    return ",\n    ".join(", ".join(values[i:i + 20]) for i in range(0, len(values), 20))


icons = [(name, (tabler(file, size),) * 2) for name, file, size in LIST]
icons += [(name, app(drawing)) for name, drawing in APPS.items()]
# A stroke of 1.5 dots mostly covers no dot by half, so 1-bit takes what covers a bit over a third.
icons = [(name, smooth, (hard >= .37).astype(float)) for name, (smooth, hard) in icons]

note = "// Made by tools/display/make_icons.py, from Tabler Icons (MIT) and OpenX6X00 (app_*, LGPL-2.1-or-later).\n// clang-format off\n"
(OUT / "icons.hpp").write_text(
    f"#pragma once\n{note}#include <lvgl.h>\n\nnamespace ox {{\n"
    "enum class Icon {\n    none,\n" + "".join(f"    {name},  // {smooth.shape[0]}\n" for name, smooth, _ in icons) + "};\n\n"
    "const lv_image_dsc_t& picture(Icon icon, bool one_bit);\n}  // namespace ox\n")
source = f'{note}#include "icons.hpp"\n\nnamespace ox {{\nnamespace {{\n'
for name, smooth, hard in icons:
    for mask, end in ((smooth, ""), (hard, "_1bit")):
        source += f"constexpr uint8_t {name}{end}[] = {{\n    {bytes_of(mask)}}};\n"
source += """
template <size_t size>
constexpr lv_image_dsc_t square(const uint8_t (&dots)[size], uint32_t side) {
    lv_image_dsc_t out{};
    out.header.magic = LV_IMAGE_HEADER_MAGIC;
    out.header.cf = LV_COLOR_FORMAT_A8;
    out.header.w = out.header.h = out.header.stride = side;
    out.data_size = size;
    out.data = dots;
    return out;
}

const lv_image_dsc_t pictures[][2] = {
    {},
"""
for name, smooth, _ in icons:
    size = smooth.shape[0]
    source += f"    {{square({name}, {size}), square({name}_1bit, {size})}},\n"
source += "};\n}  // namespace\n\nconst lv_image_dsc_t& picture(Icon icon, bool one_bit) {\n"
source += "    return pictures[size_t(icon)][one_bit];\n}\n}  // namespace ox\n"
(OUT / "icons.cpp").write_text(source)
if len(sys.argv) > 1:  # a picture of them all, to look at
    sheet = Image.new("L", (12 * 80, 2 * 80 * (len(icons) // 12 + 1)))
    for i, (_, smooth, hard) in enumerate(icons):
        for row, mask in enumerate((smooth, hard)):
            sheet.paste(Image.fromarray((mask * 255).astype("uint8")), (i % 12 * 80 + 3, (i // 12 * 2 + row) * 80 + 3))
    sheet.save(sys.argv[1])
