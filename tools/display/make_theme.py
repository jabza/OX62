#!/usr/bin/env python3
"""Makes src/display/tokens.hpp and tokens.cpp from data/theme-tokens.json: python3 tools/display/make_theme.py
With --check it changes nothing and fails when they aren't what the file says."""
import json
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
TOKENS = json.loads((ROOT / "data/theme-tokens.json").read_text())
THEMES = TOKENS["themes"]
NOTE = "// Made by tools/display/make_theme.py from data/theme-tokens.json. Change it there.\n// clang-format off\n"
# A role of our own: the small icons of the status panel are letters of a font too, the same in every theme.
SYMBOLS = {"symbol": "ox_symbols_22", "bolt": "ox_symbols_16"}


def rgb(value):
    return "none" if value is None else "0x" + value


def names(kind, entries):
    lines = "".join(f"    {name},  // {use}\n" for name, use in entries)
    return f"enum class {kind} {{\n{lines}    count\n}};\n"


def header():
    colours = [(name, c["use"]) for name, c in TOKENS["colours"].items()]
    roles = [(name, f["use"]) for name, f in TOKENS["fonts"].items()]
    roles += [("symbol", "the small icons of the status panel"), ("bolt", "in place of the battery")]
    return (f"#pragma once\n{NOTE}\nnamespace ox {{\n// What a colour is for. A screen never asks which theme is on.\n"
            f"{names('Colour', colours)}\n// What a piece of text is for. The font and size follow from it.\n"
            f"{names('Role', roles)}}}  // namespace ox\n")


def theme(name):
    fonts = [f[name]["font"] for f in TOKENS["fonts"].values()] + list(SYMBOLS.values())
    edge = lambda key: TOKENS["edges"][key][name]
    yes = lambda key: "true" if edge(key) else "false"
    cell = lambda role: "{%d, %d}" % tuple(TOKENS["digit_cells"][role][name][k] for k in ("digit", "dot"))
    fields = {
        "name": f'"{name}"',
        "one_bit": "true" if name == "1bit" else "false",
        "fonts": "{" + ", ".join("&" + f for f in fonts) + "}",
        "number": cell("number"),
        "pad": cell("pad"),
        "chosen_border": edge("chosen_border"),
        "edit_border": edge("edit_border"),
        "panel_corner": edge("radius_panel"),
        "tag_corner": edge("radius_tag"),
        "button_corner": edge("radius_button"),
        "row_corner": edge("radius_row"),
        "card_corner": edge("radius_card"),
        "fade": yes("fade"),
        "glint": yes("glint"),
        "rain": yes("rain_behind"),
        "scan_lines": edge("scan_lines"),
        "shade_opacity": edge("shade_opa"),
        "veil_opacity": edge("veil_opa"),
        "knob_box_opacity": edge("knob_box_opa"),
        "waterfall": f"waterfall_{name}",
    }
    if TOKENS["spectrum"][name]:
        fields["spectrum"] = f"spectrum_{name}"
    return "    {" + ",\n     ".join(f".{key} = {value}" for key, value in fields.items()) + "},\n"


def source():
    fonts = {f[t]["font"] for f in TOKENS["fonts"].values() for t in THEMES} | set(SYMBOLS.values())
    out = f'{NOTE}#include "theme.hpp"\n\nextern "C" {{\n'
    out += "".join(f"LV_FONT_DECLARE({f})\n" for f in sorted(fonts))
    out += "}\n\nnamespace ox {\nnamespace {\n"
    for name in THEMES:
        for what in ("waterfall", "spectrum"):
            stops = ", ".join(f"{{{float(at)}f, 0x{colour}}}" for at, colour in TOKENS[what][name])
            if stops:
                out += f"constexpr Theme::Stop {what}_{name}[] = {{{stops}}};\n"
    out += "}  // namespace\n\nconst std::array<std::array<Rgb, 3>, size_t(Colour::count)> colours = {{\n"
    for name, c in TOKENS["colours"].items():
        out += f"    {{{', '.join(rgb(c[t]) for t in THEMES)}}},  // {name}\n"
    out += "}};\n\nconst std::array<Theme, 3> themes = {{\n" + "".join(map(theme, THEMES))
    return out + "}};\n}  // namespace ox\n"


wrong = False
for file, text in (("tokens.hpp", header()), ("tokens.cpp", source())):
    path = ROOT / "src/display" / file
    if "--check" not in sys.argv:
        path.write_text(text)
    elif not path.exists() or path.read_text() != text:
        print(f"{path} isn't what data/theme-tokens.json says. Run tools/display/make_theme.py")
        wrong = True
sys.exit(wrong)
