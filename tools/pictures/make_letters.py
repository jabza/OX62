#!/usr/bin/env python3
"""Makes src/digital/pictures/letters/letters.cpp, the letters that go over a picture sent with SSTV:
python3 tools/pictures/make_letters.py ter-u32b.bdf (from Terminus Font 4.49.1, terminus-font.sourceforge.net)"""
import pathlib
import re
import sys

LETTERS = "-./0123456789?ABCDEFGHIJKLMNOPQRSTUVWXYZ"
OUT = pathlib.Path(__file__).resolve().parents[2] / "src/digital/pictures/letters/letters.cpp"

font = pathlib.Path(sys.argv[1]).read_text()
shapes = {int(code): rows.split() for code, rows in
          re.findall(r"ENCODING (\d+)\n(?:(?!BITMAP).*\n)*BITMAP\n((?:[0-9A-F]{4}\n){32})", font)}
lines = ["// Made by tools/pictures/make_letters.py from Terminus Font 4.49.1, bold, 16 x 32 (Dimitar Toshkov Zhekov, SIL",
         "// Open Font License 1.1: LICENSE-Terminus-OFL.txt).", "// clang-format off", '#include "letters.hpp"', "",
         "namespace ox::digital {", f'const char* const letters_there = "{LETTERS}";', "const uint16_t letters[][letter_h] = {"]
for letter in LETTERS:
    rows = [f"0x{row.lower()}" for row in shapes[ord(letter)]]
    lines.append(f"    // {letter}")
    lines += ["    {" + ", ".join(rows[:16]) + ",", "     " + ", ".join(rows[16:]) + "},"]
lines += ["};", "}  // namespace ox::digital", ""]
OUT.write_text("\n".join(lines))
