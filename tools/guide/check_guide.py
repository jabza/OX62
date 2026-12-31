#!/usr/bin/env python3
"""Checks the Field guide's contents in data/guide: the format, the lengths the screen has room for, the letters its font
has, the links, the files, the frequencies, that every page has its sources, and that the sheet about this radio's buttons
says what DESIGN.md says.

  python3 tools/guide/check_guide.py                 everything
  python3 tools/guide/check_guide.py antennas        only what is wrong in antennas.json
  python3 tools/guide/check_guide.py --show antennas/first-wire   a page as the screen wraps it, with the first screen's end

Errors have to go, and it ends with 1 while there are any. Notes are only worth a look: a chapter that isn't written yet,
for example. It needs Python with Pillow, and ffmpeg to listen to the examples. The format is what the functions below read; the rules that can't be seen from the data are:

- `hear`: `mode` is one of Radio's own names, in small letters (usb-d, not USB-D). Without `regions` it is for everywhere.
  The Hear it button tunes to the one that is most likely to work now, so the text may not let the reader choose.
- A sheet's rows fill the first column from the top, seven rows deep, then the next. Cells line up below each other, with
  at least a letter between them. A row of one cell is a heading and may run over the others; an empty one is a gap.
- After the first cell, one of only dots and dashes is Morse. Display draws it: a dot 4 wide, a dash 12, 4 between them.
- The Sheet button says the sheet's id as words: "first-contact" is "First contact".
"""
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import textwrap

from PIL import Image

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
GUIDE = os.path.join(ROOT, "data", "guide")

# The chapters of the spec, and about how many pages it expects
CHAPTERS = {"start-here": 6, "things-to-hear": 10, "the-bands": 15, "signals": 12, "antennas": 6, "ham-radio": 8, "problems": 4}
SHEETS = 8
WORDS = 140
APPS = set("digital-modes morse scanner antenna-check bands activity broadcasts flights weather memories logbook settings "
           "explore cb-channels watch noise-finder birdies terminal".split())
MODES = set("lsb usb lsb-d usb-d cw cw-r am sam fm wfm".split())
LETTERS = {chr(c) for c in range(32, 127)} | set("×°±½¼–")

TITLE, LINE, CAPTION, WORDS_A_PAGE = 26, 44, 32, 220
FACT_NAME, FACT_VALUE, FACTS = 7, 22, 3
NARROW, WIDE, FIRST_SCREEN = 46, 82, 10
ONE_LINE = 74            # letters across the screen: the status line, a sheet's row
WORD_COLUMN, SHORT = 15, 56
SHEET_ROWS, SHEET_DOTS, LETTER_DOTS = 7, 740, 10
BUTTON = 15              # letters on a button
CALLSIGN = 10            # the longest {CALL} we leave room for, like M0ABC/P with a prefix
LOUD, PEAK = -20, -6     # what make_examples.py aims at: LUFS, and dB

# The ham bands in kHz, as wide as they are anywhere
HAM = {"160m": (1800, 2000), "80m": (3500, 4000), "60m": (5060, 5450), "40m": (7000, 7300), "30m": (10100, 10150),
       "20m": (14000, 14350), "17m": (18068, 18168), "15m": (21000, 21450), "12m": (24890, 24990), "10m": (28000, 29700),
       "6m": (50000, 54000)}
# These say in their text that some parts of the world have nothing to tune to, so the button stays empty there
PART_OF_THE_WORLD = {"things-to-hear/number-stations", "things-to-hear/pirates"}
# Ships and soldiers talk in USB everywhere, also in what is a ham band somewhere else
NOT_HAMS = {"things-to-hear/ships", "things-to-hear/the-buzzer"}

found = {}               # file: [(error?, where, what)]


def say(error, file, where, what):
    found.setdefault(file, []).append((error, where, what))


def load(name):
    """The file as data, or None. A key that is there twice would silently win, so it is an error."""
    path = os.path.join(GUIDE, name)

    def once(pairs):
        keys = [k for k, _ in pairs]
        for k in {k for k in keys if keys.count(k) > 1}:
            say(True, name, "", f'"{k}" is there twice in one object')
        return dict(pairs)

    if not os.path.exists(path):
        say(False, name, "", "not there yet")
        return None
    try:
        with open(path, encoding="utf-8") as f:
            text = f.read()
        data = json.loads(text, object_pairs_hook=once)
    except (UnicodeDecodeError, ValueError) as e:
        say(True, name, "", f"can't be read: {e}")
        return None
    if not isinstance(data, dict):
        say(True, name, "", "isn't an object")
        return None
    lines = text.split("\n")
    if len(lines) < 3 or not re.match(r" \S", lines[1]):
        say(False, name, "", "isn't indented by one space")
    return data


def fields(file, where, data, needed, allowed=()):
    if not isinstance(data, dict):
        say(True, file, where, f"should be an object: {data!r:.60}")
        return False
    for k in needed:
        if k not in data:
            say(True, file, where, f'has no "{k}"')
    for k in data:
        if k not in needed and k not in allowed:
            say(True, file, where, f'"{k}" isn\'t part of the format')
    return all(k in data for k in needed)


def text(file, where, value, longest=None, plain=True):
    """One line of text: letters the font has, no stray spaces, no longer than there is room for."""
    if not isinstance(value, str) or not value.strip():
        say(True, file, where, f"should be text: {value!r:.60}")
        return ""
    strange = sorted(set(value) - LETTERS)
    if strange:
        say(True, file, where, "the font hasn't got " + ", ".join(f"{c!r} (U+{ord(c):04X})" for c in strange))
    if value != value.strip() or "  " in value:
        say(True, file, where, f"has spaces it doesn't need: {value!r:.60}")
    if plain and "!" in value:
        say(True, file, where, "has an exclamation mark")
    if "Page" in re.findall(r"\w+", value):
        say(True, file, where, "the button that goes to the next apps is Apps, never Page")
    twice = re.search(r"\b(\w+) \1\b", value, re.I)
    if twice and twice[1] not in ("CQ", "Lima"):               # CQ CQ, and N0CALL spelled out
        say(True, file, where, f"a word is there twice: {twice[0]}")
    if longest and len(value) > longest:
        say(True, file, where, f"{len(value)} letters, room for {longest}: {value}")
    return value


def items(file, where, value, what="a list"):
    if not isinstance(value, list) or not value:
        say(True, file, where, f"should be {what}, not empty")
        return []
    return value


def frequency(file, where, h):
    if not fields(file, where, h, ("hz", "mode"), ("regions", "note")):
        return
    hz, mode = h["hz"], h["mode"]
    if mode not in MODES:
        say(True, file, where, f"mode {mode!r}: Radio's names are {' '.join(sorted(MODES))}")
    if not isinstance(hz, int) or isinstance(hz, bool):
        say(True, file, where, f"hz {hz!r} isn't a whole number")
    elif not (100_000 <= hz <= 55_000_000 or 87_500_000 <= hz <= 137_000_000):
        say(True, file, where, f"the radio can't tune {hz / 1e6} MHz: it has 0.1 to 55 and 87.5 to 137")
    elif 87_500_000 <= hz < 108_000_000 and mode != "wfm" or hz >= 108_000_000 and mode != "am":
        say(True, file, where, f"{hz / 1e6} MHz is {'FM radio: wfm' if hz < 108_000_000 else 'airband: am'}, not {mode}")
    elif mode == "wfm" and hz < 87_500_000:
        say(True, file, where, "wfm is only for FM radio, 87.5 to 108 MHz")
    else:
        band = next((name for name, (low, high) in HAM.items() if low * 1000 <= hz <= high * 1000), None)
        page = where.split(" ")[0].split("/")[-1]
        if page in HAM and band != page:
            say(True, file, where, f"{hz / 1e6} MHz isn't in the {page} band")
        voice = "lsb" if band in ("160m", "80m", "40m") else "usb"
        if band and mode in ("lsb", "usb") and mode != voice and where.split(" ")[0] not in NOT_HAMS:
            say(True, file, where, f"hams talk in {voice.upper()} on {band}, not in {mode.upper()}")
    if "regions" in h and (not isinstance(h["regions"], list) or not h["regions"] or not set(h["regions"]) <= {1, 2, 3}
                           or len(set(h["regions"])) != len(h["regions"])):
        say(True, file, where, f"regions {h['regions']!r} should be some of 1, 2 and 3")
    if "note" in h:
        text(file, where + " note", h["note"], ONE_LINE)


def picture(file, where, name):
    path = os.path.join(GUIDE, "pictures", str(name))
    if not re.fullmatch(r"[a-z0-9-]+\.png", str(name)) or not os.path.exists(path):
        say(True, file, where, f"no picture pictures/{name}")
        return
    with open(path, "rb") as f:
        head = f.read(26)
    if head[:8] != b"\x89PNG\r\n\x1a\n" or len(head) < 26:
        say(True, file, where, f"pictures/{name} isn't a PNG")
        return
    width, height, depth, colour = struct.unpack(">IIBB", head[16:26])
    if (width, height) != (296, 128):
        say(True, file, where, f"pictures/{name} is {width} x {height}, not 296 x 128")
    if colour != 0 or depth not in (1, 8):
        say(True, file, where, f"pictures/{name} isn't grey with 1 or 8 bits (type {colour}, {depth} bits)")
    else:
        with Image.open(path) as image:
            low, high = image.convert("L").getextrema()
        if high - low < 100:
            say(True, file, where, f"there is next to nothing to see in pictures/{name}")


def example(file, where, name):
    path = os.path.join(GUIDE, "examples", str(name))
    if not re.fullmatch(r"[a-z0-9-]+\.flac", str(name)) or not os.path.exists(path):
        say(True, file, where, f"no example examples/{name}")
        return
    with open(path, "rb") as f:
        head = f.read(42)
    if head[:4] != b"fLaC" or head[4] & 0x7F != 0 or len(head) < 42:
        say(True, file, where, f"examples/{name} isn't a FLAC file")
        return
    bits = int.from_bytes(head[18:26], "big")      # rate 20 bits, channels 3, bits a sample 5, samples 36
    rate, channels, samples = bits >> 44, (bits >> 41 & 7) + 1, bits & (1 << 36) - 1
    if rate != 12000 or channels != 1:
        say(True, file, where, f"examples/{name} is {rate} Hz with {channels} channels, not 12000 and mono")
    elif not 8 <= samples / rate <= 15:
        say(True, file, where, f"examples/{name} lasts {samples / rate:.1f} s, not 8 to 15")
    if not shutil.which("ffmpeg"):
        say(False, file, where, f"no ffmpeg here to listen to examples/{name}")
        return
    out = subprocess.run(["ffmpeg", "-hide_banner", "-nostats", "-i", path, "-af", "volumedetect,silencedetect=n=-55dB:d=0.5,ebur128",
                          "-f", "null", "-"], stdin=subprocess.DEVNULL, capture_output=True, text=True).stderr
    peak = re.search(r"max_volume: (-?[\d.]+) dB", out)
    loud = re.findall(r"I: +(-?[\d.]+) LUFS", out)
    quiet = sum(float(s) for s in re.findall(r"silence_duration: ([\d.]+)", out))
    if not peak or not loud:
        say(True, file, where, f"examples/{name} can't be played")
        return
    if float(peak[1]) > PEAK + 0.5:
        say(True, file, where, f"examples/{name} peaks at {peak[1]} dB, at most {PEAK}")
    if quiet > samples / rate / 2:
        say(True, file, where, f"examples/{name} is silent for {quiet:.1f} of its {samples / rate:.1f} s")
    elif abs(float(loud[-1]) - LOUD) > 1:
        say(True, file, where, f"examples/{name} is {loud[-1]} LUFS loud, not about {LOUD}")


def wrap(page):
    width = NARROW if "picture" in page or "facts" in page else WIDE
    lines = []
    for p in page["text"]:
        lines += ([""] if lines else []) + textwrap.wrap(p, width, break_long_words=False, break_on_hyphens=False)
    return width, lines


def check_page(file, chapter, p, pages):
    where = p.get("id", "a page without an id") if isinstance(p, dict) else "a page"
    if not fields(file, where, p, ("id", "title", "line", "text"),
                  ("picture", "caption", "facts", "hear", "open", "example", "see")):
        return
    if not re.fullmatch(re.escape(chapter) + r"/[a-z0-9]+(-[a-z0-9]+)*", str(p["id"])):
        say(True, file, where, f"the id should be {chapter}/short-name")
    if p["id"] in pages:
        say(True, file, where, f"the id is there twice, also in {pages[p['id']][0]}")
    pages[p["id"]] = (file, p)
    text(file, where + " title", p["title"], TITLE)
    text(file, where + " line", p["line"], LINE)
    paragraphs = [text(file, f"{where} text {i}", t) for i, t in enumerate(items(file, where + " text", p["text"]), 1)]
    for s in re.split(r"(?<=[.?]) ", " ".join(paragraphs)):
        if "Hear it" in s and re.search(r"\b(choose|pick)\b", s):
            say(True, file, where, f"Hear it has nothing to choose: {s}")
    count = sum(len(t.split()) for t in paragraphs)
    if count > WORDS_A_PAGE:
        say(True, file, where, f"{count} words, at most {WORDS_A_PAGE}")
    if paragraphs and all(paragraphs):
        width, lines = wrap(p)
        for line in lines:
            if len(line) > width:
                say(True, file, where, f"a word is wider than the column of {width}: {line}")
    if "picture" in p:
        picture(file, where, p["picture"])
    if "caption" in p:
        text(file, where + " caption", p["caption"], CAPTION)
        if "picture" not in p:
            say(True, file, where, "has a caption but no picture")
    if "facts" in p:
        facts = items(file, where + " facts", p["facts"])
        if len(facts) > FACTS:
            say(True, file, where, f"{len(facts)} facts, at most {FACTS}")
        for f in facts:
            if fields(file, where + " facts", f, ("name", "value")):
                text(file, where + " fact name", f["name"], FACT_NAME)
                text(file, where + " fact value", f["value"], FACT_VALUE)
    if "hear" in p:
        for i, h in enumerate(items(file, where + " hear", p["hear"]), 1):
            frequency(file, f"{where} hear {i}", h)
        whole = [h for h in p["hear"] if isinstance(h, dict)]
        places = [(h.get("hz"), h.get("mode"), r) for h in whole for r in h.get("regions", (1, 2, 3))]
        if len(set(places)) != len(places):
            say(True, file, where, "hear: the same frequency is there twice")
        nothing = {1, 2, 3} - {r for _, _, r in places}
        if nothing and p["id"] not in PART_OF_THE_WORLD:
            say(True, file, where, f"hear: nothing for region {' and '.join(map(str, sorted(nothing)))}")
    if "open" in p and p["open"] not in APPS:
        say(True, file, where, f"no app {p['open']!r}")
    if "example" in p:
        example(file, where, p["example"])


def check_sheet(file, s, ids):
    where = s.get("id", "a sheet without an id") if isinstance(s, dict) else "a sheet"
    if not fields(file, where, s, ("id", "title", "tip", "columns", "rows")):
        return
    if s["id"] in ids:
        say(True, file, where, "the id is there twice")
    ids.add(s["id"])
    if not re.fullmatch(r"[a-z0-9]+(-[a-z0-9]+)*", str(s["id"])) or len(str(s["id"])) > BUTTON:
        say(True, file, where, f"the id should be short-name, at most {BUTTON} letters: the Sheet button says it")
    text(file, where + " title", s["title"], TITLE)
    text(file, where + " tip", s["tip"], ONE_LINE)
    columns, rows = s["columns"], items(file, where + " rows", s["rows"])
    if columns not in (1, 2, 3, 4):
        say(True, file, where, f"columns {columns!r} should be 1 to 4")
        return
    if len(rows) > SHEET_ROWS * columns:
        say(True, file, where, f"{len(rows)} rows, room for {SHEET_ROWS * columns}")
    elif len(rows) <= SHEET_ROWS * (columns - 1):
        say(True, file, where, f"{len(rows)} rows don't reach the last of {columns} columns")
    room = SHEET_DOTS // columns
    for c in range(columns):
        part = rows[c * SHEET_ROWS:(c + 1) * SHEET_ROWS]
        widths, heading = {}, 0
        for r in part:
            for i, cell in enumerate(items(file, where, r, "a row of cells")):
                if cell != "":
                    text(file, f"{where} row {r[0]!r}", cell, plain=False)
                if len(r) == 1:
                    heading = max(heading, dots(str(cell), i))
                else:
                    widths[i] = max(widths.get(i, 0), dots(str(cell), i))
        # Between two columns: 10 before the line and 10 after it, which the last column doesn't need
        needs = max(heading, sum(widths.values()) + LETTER_DOTS * (len(widths) - 1)) + (20 if c < columns - 1 else 0)
        if needs > room:
            say(True, file, where, f"column {c + 1} needs {needs} dots, room for {room}")


def check_buttons(file, sheet):
    """The buttons of the sheet this-radio against DESIGN.md: which there are, in which order, and what they do. The sheet
    has its own short words, so each longer one of them has to be somewhere in what DESIGN.md says about that button."""
    with open(os.path.join(ROOT, "DESIGN.md"), encoding="utf-8") as f:
        design = f.read()

    def part(heading):
        return design.split("\n### " + heading, 1)[-1].split("\n### ", 1)[0].split("\n## ", 1)[0]

    top = [[c.strip() for c in line.strip("|").split("|")] for line in part("On top").splitlines() if line.startswith("|")][2:]
    front = re.split(r"^\*\*([A-Z]{3})\*\*", part("The six front buttons"), flags=re.M)[1:]
    front = dict(zip(front[::2], front[1::2]))
    held = {b: hold for b, _, hold in top if hold}
    held.update((b, what.split("**Holding it", 1)[1].split("**")[0]) for b, what in front.items() if "**Holding it" in what)
    said = {"On top": {b: press for b, press, _ in top},
            # "What you see when you switch on" is the main screen
            "In front": {b: what.replace("what you see when you switch on", "the main screen") for b, what in front.items()},
            "Held down": held}
    rows, heading = {}, None
    for r in sheet["rows"]:
        if len(r) == 1:
            heading = rows.setdefault(r[0], {})
        elif heading is not None and len(r) == 2:
            heading[r[0]] = r[1]
    for name in said.keys() | rows.keys():
        have, want = rows.get(name, {}), said.get(name, {})
        if list(have) != list(want):
            say(True, file, sheet["id"], f"{name}: {', '.join(have) or 'nothing'}, but DESIGN.md has {', '.join(want) or 'nothing'}")
        for b in have.keys() & want.keys():
            for word in re.findall(r"\w{3,}", have[b]):
                if word.lower()[:5] not in want[b].lower():
                    say(True, file, sheet["id"], f"{name}, {b}: {have[b]!r}, but DESIGN.md says {' '.join(want[b].split())!r:.100}")
    knobs = part("Knobs")
    for word in ("MCP", "Playback"):                         # what the volume knob does when held, and the double knob when pressed
        if word not in sheet["tip"] or word not in knobs:
            say(True, file, sheet["id"], f"{word} should be in its tip and in what DESIGN.md says about the knobs")


def check_sources(pages):
    """Every page has a heading of its own in SOURCES.md, below its chapter's, with something under it."""
    path = os.path.join(GUIDE, "SOURCES.md")
    if not os.path.exists(path):
        say(True, "SOURCES.md", "", "not there")
        return
    with open(path, encoding="utf-8") as f:
        blocks = re.split(r"^(##+ .+)$", f.read(), flags=re.M)
    have, chapter = set(), ""
    for heading, body in zip(blocks[1::2], blocks[2::2]):
        if heading.startswith("## "):
            chapter = heading[3:]
        elif re.search(r"^- .", body, re.M):
            have |= {f"{chapter}/{name}" for name in heading[4:].split(", ")}
    for i in pages:
        if i not in have:
            say(True, "SOURCES.md", i, "has no sources")
    for i in sorted(have):
        if i not in pages and i.split("/")[0] in CHAPTERS:
            say(True, "SOURCES.md", i, "there is no such page")


def dots(cell, place):
    if place and re.fullmatch(r"[.-]+", cell):
        return sum(4 if c == "." else 12 for c in cell) + 4 * (len(cell) - 1)
    return LETTER_DOTS * len(cell.replace("{CALL}", "X" * CALLSIGN))


def order(word):
    return (0, "") if word[0].isdigit() else (1, word.lower())


def check_words(file, data, words):
    if not fields(file, "", data, ("words",)):
        return
    last = None
    for w in items(file, "words", data["words"]):
        where = str(w.get("word", "a word")) if isinstance(w, dict) else "a word"
        if not fields(file, where, w, ("word", "short", "long"), ("see",)):
            continue
        if where.lower() in {k.lower() for k in words}:
            say(True, file, where, "is there twice")
        words[where] = w
        text(file, where, w["word"], WORD_COLUMN)
        text(file, where + " short", w["short"], SHORT)
        long = text(file, where + " long", w["long"])
        sentences = len(re.findall(r"[.?](?= [A-Z0-9]|$)", long))
        if not 1 <= sentences <= 4:
            say(True, file, where, f"the long meaning has {sentences} sentences, not 1 to 4")
        if last and order(where) < order(last):
            say(True, file, where, f"comes after {last}: digits first, then A to Z")
        last = where
    if len(words) < WORDS * 0.9 or len(words) > WORDS * 1.1:
        say(False, file, "", f"{len(words)} words, about {WORDS} expected")


def check_links(file, where, see, pages, words, absent):
    seen = set()
    for link in items(file, where + " see", see):
        if link in seen or link in (where, "word:" + where):
            say(True, file, where, f"see: {link} is there twice, or is itself")
        seen.add(link)
        if str(link).startswith("word:"):
            if words is None:
                say(False, file, where, f"see: {link}, but there is no words.json yet")
            elif link[5:] not in words:
                close = [w for w in words if w.lower() == link[5:].lower()]
                say(True, file, where, f"see: no word {link[5:]!r}" + (f", it is written {close[0]!r}" if close else ""))
        elif link not in pages:
            later = str(link).split("/")[0] in absent
            say(not later, file, where, f"see: no page {link!r}" + (", that chapter isn't there yet" if later else ""))


def check_all():
    pages, words, absent, used = {}, None, set(), {"pictures": set(), "examples": set()}
    listed = {}
    guide = load("guide.json")
    if guide and fields("guide.json", "", guide, ("chapters",)):
        for c in items("guide.json", "chapters", guide["chapters"]):
            where = str(c.get("id", "a chapter")) if isinstance(c, dict) else "a chapter"
            if fields("guide.json", where, c, ("id", "title", "line", "file")):
                if where in listed:
                    say(True, "guide.json", where, "the id is there twice")
                listed[where] = c
                text("guide.json", where + " title", c["title"], TITLE)
                text("guide.json", where + " line", c["line"], 50)
                if c["file"] != where + ".json":
                    say(True, "guide.json", where, f"the file should be {where}.json")
        if list(listed) != list(CHAPTERS):
            say(True, "guide.json", "", "the chapters should be " + ", ".join(CHAPTERS))
    for chapter, expected in CHAPTERS.items():
        file = chapter + ".json"
        data = load(file)
        if data is None:
            absent.add(chapter)
            continue
        if not fields(file, "", data, ("id", "title", "line", "pages"), ("columns",)):
            continue
        if data["id"] != chapter:
            say(True, file, "", f"the id should be {chapter}")
        for k in ("title", "line"):
            if chapter in listed and data[k] != listed[chapter][k]:
                say(True, file, "", f"{k} {data[k]!r} isn't the one in guide.json, {listed[chapter][k]!r}")
        if "columns" in data:
            for c in items(file, "columns", data["columns"]):
                text(file, "columns", c, 24)
            if len(data["columns"]) != 3:
                say(True, file, "columns", "there should be three")
        for p in items(file, "pages", data["pages"]):
            check_page(file, chapter, p, pages)
        if not expected <= len(data["pages"]) <= expected * 1.5:
            say(False, file, "", f"{len(data['pages'])} pages, about {expected} in the spec")
    data = load("words.json")
    if data is not None:
        words = {}
        check_words("words.json", data, words)
    data = load("sheets.json")
    if data is not None and fields("sheets.json", "", data, ("sheets",)):
        ids = set()
        for s in items("sheets.json", "sheets", data["sheets"]):
            check_sheet("sheets.json", s, ids)
            if isinstance(s, dict) and s.get("id") == "this-radio":
                check_buttons("sheets.json", s)
        if len(data["sheets"]) != SHEETS:
            say(True, "sheets.json", "", f"{len(data['sheets'])} sheets, {SHEETS} in the spec")
    for file, p in pages.values():
        if "see" in p:
            check_links(file, p["id"], p["see"], pages, words, absent)
        used["pictures"].add(p.get("picture"))
        used["examples"].add(p.get("example"))
    for w in (words or {}).values():
        if "see" in w:
            check_links("words.json", w["word"], w["see"], pages, words, absent)
    check_sources(pages)
    if os.path.isdir(GUIDE):
        for name in sorted(os.listdir(GUIDE)):
            if name not in used and name not in ("guide.json", "words.json", "sheets.json", "SOURCES.md") and name[:-5] not in CHAPTERS:
                say(True, name, "", "nobody uses this file")
    for folder, names in used.items():
        path = os.path.join(GUIDE, folder)
        for name in sorted(os.listdir(path)) if os.path.isdir(path) else []:
            if name not in names:
                say(not absent, f"{folder}/{name}", "", "nobody uses this file" + (" yet" if absent else ""))
    return pages, words


def show(page):
    width, lines = wrap(page)
    print(f"{page['id']}   {page['title']}   ({page['line']})")
    print(f"{sum(len(t.split()) for t in page['text'])} words, {len(lines)} lines of {width}")
    for i, line in enumerate(lines):
        if i == FIRST_SCREEN:
            print("-" * width + " the first screen ends here")
        print(line)
    for k in ("picture", "caption", "facts", "hear", "open", "example", "see"):
        if k in page:
            print(f"  {k}: {json.dumps(page[k], ensure_ascii=False)}")
    print()


def main(arguments):
    pages, words = check_all()
    if arguments[:1] == ["--show"]:
        for name in arguments[1:]:
            some = [p for _, p in pages.values() if p["id"] == name or p["id"].startswith(name + "/")]
            if not some:
                sys.exit(f"no page {name}")
            for p in some:
                show(p)
        return 0
    only = {a if a.endswith(".json") else a + ".json" for a in arguments}
    errors = notes = 0
    for file in sorted(found):
        if only and file not in only:
            continue
        for error, where, what in found[file]:
            print(f"{'ERROR' if error else 'note '} {file}  {where}{': ' if where else ''}{what}")
            errors, notes = errors + error, notes + (not error)
    print(f"{len(pages)} pages, {len(words or ())} words. {errors} errors, {notes} notes.")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
