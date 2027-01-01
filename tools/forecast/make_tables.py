#!/usr/bin/env python3
"""Makes the 13 tables that VOACAP reads from voacapl's own text, without a Fortran compiler for this computer.

  python3 tools/forecast/make_tables.py VOACAPL-SOURCE FOLDER

FOLDER then has what goes to /usr/share/ox62/voacap: coeffs/, database/ and antennas/. They describe the normal ionosphere
of each month, and come from the CCIR, now ITU-R. voacapl has two Fortran programs for this, coefbinw.f and fof2binw.f.
What comes out here is the same, byte for byte, and is checked against tables.sha256.
"""
import array
import hashlib
import os
import re
import shutil
import sys

# What a month's file holds, in order. Each group is one record with its length before and behind it, and how many
# numbers each has.
RECORDS = (
    ("IKIM",), ("FAKP", "FAKABP"), ("DUD", "FAM", "SYS"), ("XFM3CF",), ("F2D", "PERR"),
    ("ANEW", "BNEW", "ACHI", "BCHI", "FAKMAP", "ABMAP"), ("XESMCF", "XPMAP"), ("XESLCF", "XESUCF"), ("XERCOF",),
)  # fmt: skip
NUMBERS = {
    "IKIM": 60, "FAKP": 29 * 16 * 6, "FAKABP": 12, "DUD": 5 * 12 * 5, "FAM": 14 * 12, "SYS": 9 * 16 * 6, "XFM3CF": 9 * 49 * 2,
    "F2D": 16 * 36, "PERR": 9 * 24, "FAKMAP": 29 * 16, "ABMAP": 6, "XESMCF": 7 * 61 * 2, "XPMAP": 29 * 16 * 2,
    "XESLCF": 5 * 55 * 2, "XESUCF": 5 * 55 * 2, "XERCOF": 9 * 22 * 2,
}  # fmt: skip
WIDTH = 15  # letters for each number


def packed(kind, numbers):
    a = array.array(kind, numbers)
    assert a.itemsize == 4
    if sys.byteorder == "big":
        a.byteswap()
    return a.tobytes()


def numbers_in(lines, count):
    found = [line[i : i + WIDTH] for line in lines for i in range(0, len(line), WIDTH)]
    found = [float(n) for n in found if n.strip()][:count]
    assert len(found) == count, f"{len(found)} numbers instead of {count}"
    return found


def month(text):
    """One coeffNN.asc as the file the program reads."""
    parts, name = {}, None
    for line in text.splitlines()[1:]:
        if re.match(r"\s*[A-Z]", line) and "(" in line:
            name = line.strip().split("(")[0]
            parts[name] = []
        elif name and line.strip():
            parts[name].append(line)
    values = {n: packed("f", numbers_in(parts[n], c)) for n, c in NUMBERS.items() if n != "IKIM"}
    values["IKIM"] = packed("i", [int(n) for n in " ".join(parts["IKIM"]).split()])
    first = numbers_in(parts["ANEW"], 10)  # four short ones under one name
    values.update(ANEW=packed("f", first[:3]), BNEW=packed("f", first[3:6]), ACHI=packed("f", first[6:8]),
                  BCHI=packed("f", first[8:]))  # fmt: skip
    out = b""
    for record in RECORDS:
        inside = b"".join(values[n] for n in record)
        length = packed("i", [len(inside)])
        out += length + inside + length
    return out


def fof2(text):
    parts = "\n".join(text.splitlines()[1:]).split("month=")[1:]
    return b"".join(packed("f", numbers_in(p.splitlines()[1:], 13 * 76 * 2)) for p in parts)


def main(source, folder):
    tree = os.path.join(source, "voacapl", "itshfbc")
    made = {}
    for m in range(1, 13):
        with open(os.path.join(tree, "coeffs", f"coeff{m:02}.asc"), encoding="ascii") as f:
            made[f"coeff{m:02}w.bin"] = month(f.read())
    with open(os.path.join(tree, "coeffs", "fof2CCIR.asc"), encoding="ascii") as f:
        made["fof2CCIR.daw"] = fof2(f.read())
    with open(os.path.join(os.path.dirname(os.path.realpath(__file__)), "tables.sha256"), encoding="ascii") as f:
        right = {name: total for total, name in (line.split() for line in f)}
    assert made.keys() == right.keys()
    os.makedirs(os.path.join(folder, "coeffs"), exist_ok=True)
    for name, data in made.items():
        if hashlib.sha256(data).hexdigest() != right[name]:
            sys.exit(f"{name} isn't what it should be")
        with open(os.path.join(folder, "coeffs", name), "wb") as f:
            f.write(data)
    for name in ("database/version.w32", "antennas/default/isotrope"):
        os.makedirs(os.path.dirname(os.path.join(folder, name)), exist_ok=True)
        shutil.copyfile(os.path.join(tree, name), os.path.join(folder, name))


if __name__ == "__main__":
    main(*sys.argv[1:3])
