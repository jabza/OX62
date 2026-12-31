#!/usr/bin/env python3
"""Makes the two lists OX62 carries:

  stations.db  who is on which frequency, and whose country a callsign is. Settings can fetch a newer one.
  towns.db     towns with their place, country and time zone. Part of the system only.

  python3 -I make_stations.py INPUTS OUTPUT [--last stations.db]

INPUTS is the folder fetch.sh fills. What is kept by hand comes from data/stations. The README has the rest.
Only the Python standard library.
"""
import argparse
import collections
import datetime
import glob
import os
import re
import sqlite3
import sys
import unicodedata

FORMAT = 1      # stations.db's PRAGMA user_version; the service refuses another
APP_ID = 0x4F583632     # "OX62"
DATA = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "data", "stations")
# The countries each local_*.csv has: anywhere else, the radio says that it has no list
LOCAL = {"local_uk.csv": "GB GG GI IM JE", "local_us.csv": "AS GU MP PR US VI"}

STATIONS = """
CREATE TABLE info(key TEXT PRIMARY KEY, value TEXT NOT NULL) WITHOUT ROWID;
CREATE TABLE special(id INTEGER PRIMARY KEY, kind TEXT NOT NULL, name TEXT NOT NULL, itu TEXT NOT NULL, text TEXT NOT NULL);
CREATE TABLE schedule(
  hz INTEGER NOT NULL, start INTEGER NOT NULL, stop INTEGER NOT NULL,
  days INTEGER NOT NULL, nth INTEGER NOT NULL, first INTEGER, last INTEGER, season INTEGER NOT NULL,
  sure INTEGER NOT NULL, behind INTEGER NOT NULL, kind TEXT NOT NULL, mode TEXT NOT NULL, special INTEGER, slots TEXT NOT NULL,
  name TEXT NOT NULL, lang TEXT NOT NULL, itu TEXT NOT NULL, site TEXT NOT NULL, target TEXT NOT NULL,
  lat INTEGER, lon INTEGER, from_lat INTEGER, from_lon INTEGER);
CREATE TABLE word(type TEXT NOT NULL, code TEXT NOT NULL, iso TEXT NOT NULL, name TEXT NOT NULL, PRIMARY KEY(type, code)) WITHOUT ROWID;
CREATE TABLE local(hz INTEGER NOT NULL, lat INTEGER NOT NULL, lon INTEGER NOT NULL, watts INTEGER NOT NULL,
  height INTEGER, name TEXT NOT NULL, aerial TEXT);
CREATE TABLE aero(hz INTEGER NOT NULL, family INTEGER NOT NULL);
CREATE TABLE family(id INTEGER PRIMARY KEY, code TEXT NOT NULL, area TEXT NOT NULL, name TEXT NOT NULL, kind TEXT NOT NULL,
  areas TEXT NOT NULL);
CREATE TABLE mark(hz INTEGER NOT NULL, rank INTEGER NOT NULL, name TEXT NOT NULL, kind TEXT NOT NULL, regions TEXT NOT NULL);
CREATE TABLE entity(id INTEGER PRIMARY KEY, prefix TEXT NOT NULL, name TEXT NOT NULL, iso TEXT NOT NULL, continent TEXT NOT NULL,
  cq INTEGER NOT NULL, itu INTEGER NOT NULL, lat REAL NOT NULL, lon REAL NOT NULL);
CREATE TABLE prefix(prefix TEXT PRIMARY KEY, entity INTEGER NOT NULL) WITHOUT ROWID;
"""
STATIONS_INDEX = """
CREATE INDEX schedule_hz ON schedule(hz);
CREATE INDEX aero_hz ON aero(hz);
CREATE INDEX mark_hz ON mark(hz);
"""
TOWNS = """
CREATE TABLE zone(id INTEGER PRIMARY KEY, name TEXT NOT NULL);
CREATE TABLE area(id INTEGER PRIMARY KEY, name TEXT NOT NULL);
CREATE TABLE country(cc TEXT PRIMARY KEY, name TEXT NOT NULL, zone INTEGER, lat INTEGER, lon INTEGER) WITHOUT ROWID;
CREATE TABLE town(key TEXT, n INTEGER, name TEXT NOT NULL, area INTEGER NOT NULL, cc TEXT NOT NULL, lat INTEGER NOT NULL,
  lon INTEGER NOT NULL, zone INTEGER NOT NULL, people INTEGER NOT NULL, other INTEGER NOT NULL, PRIMARY KEY(key, n)) WITHOUT ROWID;
CREATE INDEX town_place ON town(lat, lon) WHERE other = 0;
CREATE INDEX town_big ON town(key) WHERE other = 0 AND people >= 100000;
"""


def lines(path, encoding="utf-8"):
    with open(path, encoding=encoding) as f:
        for line in f:
            line = line.rstrip("\r\n")
            if line and not line.startswith("#"):
                yield line


# ---- the shortwave timetable ---------------------------------------------------------------------------------------

DAY_NAMES = ["Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"]      # bit 0 is Sunday, as tm_wday
MONTHS = {m: i + 1 for i, m in enumerate("Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec".split())}
LAST_OF_MONTH = 6


def days_of(text):
    """(bit per weekday, which one of the month: 1 to 5, 6 the last, 0 each, one date as month * 100 + day, sure)"""
    if not text or text in ("LSB", "USB"):
        return 127, 0, None, 1
    m = re.fullmatch(r"(\d\d?)([A-Z][a-z]{2})", text)
    if m and m[2] in MONTHS:
        return 127, 0, MONTHS[m[2]] * 100 + int(m[1]), 1
    m = re.fullmatch(r"Last([1-7])", text)
    if m:
        return 1 << int(m[1]) % 7, LAST_OF_MONTH, None, 1
    if re.fullmatch(r"[1-7,]+", text):
        return sum({1 << int(d) % 7 for d in text if d != ","}), 0, None, 1
    nth = 0
    m = re.match(r"([1-5])\.?(?=[A-Z])", text)
    if m:
        nth, text = int(m[1]), text[m.end():]
    if re.fullmatch(r"(?:(?:Su|Mo|Tu|We|Th|Fr|Sa)[-,]?)+", text):
        mask = 0
        for a, b in re.findall(r"(Su|Mo|Tu|We|Th|Fr|Sa)(?:-(Su|Mo|Tu|We|Th|Fr|Sa))?", text):
            a = DAY_NAMES.index(a)
            b = DAY_NAMES.index(b) if b else a
            for i in range((b - a) % 7 + 1):
                mask |= 1 << (a + i) % 7
        return mask, nth, None, 1
    return 127, 0, None, 0      # irr, alt, Test, tent, spur, harm, Ram ...: on some days, nobody knows which


def month_day(text):
    m = re.match(r"(\d\d)(\d\d)", text)
    if not m or not (1 <= int(m[1]) <= 31 and 1 <= int(m[2]) <= 12):
        return None
    return int(m[2]) * 100 + int(m[1])


def minutes(hhmm):
    return int(hhmm[:2]) * 60 + int(hhmm[2:])


# Where broadcasters are, some way over the edges of their bands (OpenX6X00 broadcasts.c:808)
BROADCAST = [(525, 1705), (2300, 2495), (3200, 3400), (3900, 4000), (4750, 5130), (5800, 6200), (7200, 7650), (9250, 10000),
             (11500, 12160), (13550, 13900), (15000, 15900), (17450, 17900), (18900, 19020), (21450, 21850), (25670, 26100)]
UTILITY = ["Volmet", "Fax", "Meteo", "Coastg", "Navy", "USCG", "NAVTEX", "RTTY", "HFDL", "Marker", "Spy Numbers", "Aeradio",
           "Kystradio", "AF Transport", "Air Force", "Military", "Maritime", "LDOC", "Rescue", "Wx", " USB", "Buzzer",
           "Squeaky", "R.XV", "Romaradio", "Weather Bureau"]
ODD = {"RWM": "CW", "OK0EPB": "CW", "The Pip": "USB", "Stalingrad": "USB", "Star-Star": "USB"}


def mode_of(name, lang, days, khz):
    """The list has no column for the mode: OpenX6X00 broadcasts.c:839, bc_line_mode()"""
    for word, mode in ODD.items():
        if word in name:
            return mode
    if lang == "-CW":
        return "CW"
    if lang == "-TS":
        return "AM"
    if "LSB" in days:
        return "LSB"
    if "USB" in days or lang in ("-HF", "-TY"):
        return "USB"
    if any(w in name for w in UTILITY):
        return "USB"
    if any(a <= khz <= b for a, b in BROADCAST):
        return "AM"
    if any(m.start() and len(name) - m.end() <= 6 for m in re.finditer("Radio", name)):
        return "USB"        # "New York Radio", "San Francisco Radio CAR-B"
    return "USB" if re.match(r"[A-Z]{3} ", name) and not name.startswith("PBS") else "AM"      # "KPH Rio Vista, CA"


Line = collections.namedtuple("Line", "hz start stop days nth first last season sure behind kind mode special slots "
                                      "name lang itu site target raw_days")


def schedule_line(c):
    """One line of the EiBi list, or of special_stations.csv behind its +; None when it can't be used."""
    c = c + [""] * (11 - len(c))
    if not re.fullmatch(r"\d+(\.\d+)?", c[0]) or not re.fullmatch(r"\d{4}-\d{4}", c[1]) or not c[4].strip():
        return None
    khz, days, name = float(c[0]), c[2], c[4].strip()
    p = c[8][-1:]       # 9x is x for a utility station
    if p == "8":
        return None     # off the air
    start, stop = minutes(c[1][:4]) % 1440, minutes(c[1][5:]) % 1440
    mask, nth, date, sure = days_of(days)
    first, last = month_day(c[9]), month_day(c[10])
    if date:
        first = last = date
    season = {"4": 1, "5": 2}.get(p, 0) if first is None and last is None else 0
    slots = ""
    mode = mode_of(name, c[5], days, int(khz))
    kind = "time" if c[5] == "-TS" else "broadcast" if mode == "AM" else "utility"
    if "Volmet" in name or "VOLMET" in name:        # "Kolkata Volmet x05,x35": on at 5 and 35 past
        kind = "volmet"
        m = re.search(r"\s*x\d\d.*$", name)
        if m:
            slots = " ".join(re.findall(r"\d\d", m[0]))
            name = name[:m.start()]
        name = re.sub(r"[\s.]*Volmet", " Volmet", name).strip()
    if re.search(r"DIGITAL|DRM", name):     # the same station's other half: DRM, a mode this radio doesn't have
        name, mode = re.sub(r"\s*(DIGITAL|DRM)\b", "", name).strip(), "DRM"
    site = re.match(r"/([A-Z]+)", c[7])
    return Line(round(khz * 1000), start, stop, mask, nth, first, last, season, sure, 0, kind, mode, None, slots, name, c[5],
                c[3], site[1] if site and site[1] != c[3] else "", c[6], days)


def named(pattern, name):
    return bool(pattern) and (name.startswith(pattern[:-1]) if pattern.endswith("*") else name == pattern)


def claims(which, line):
    """What special_stations.csv's sixth column makes of a line of the EiBi list: the line, changed, or None.
    OpenX6X00 special_stations.c:130, counts()"""
    only = wanted = False
    days, sure = line.days, line.sure
    for word in which.split():
        if word.startswith("irr"):
            sure = 0
        m = re.fullmatch(r"([=-])(\*|[\d.]+)(?:@(\d{4}))?(?:/(\w\w))?", word)
        if not m:
            continue
        same = m[2] == "*" or abs(float(m[2]) * 1000 - line.hz) <= 500
        same = same and (not m[3] or minutes(m[3]) == line.start)
        if m[1] == "=":
            only, wanted = True, wanted or same
        elif same and m[4]:
            days &= ~(1 << DAY_NAMES.index(m[4]))
            if not days:
                return None
        elif same:
            return None
    return line._replace(days=days, sure=sure) if wanted or not only else None


def season_overlap(a, b):
    def inside(md, first, last):
        if first is not None and last is not None and first > last:
            return md >= first or md <= last
        return (first is None or md >= first) and (last is None or md <= last)
    return inside(a.first or 0, b.first, b.last) or inside(b.first or 0, a.first, a.last)


def in_utc(line, summer):
    """The British coastguard keeps local time. The EiBi list has it in UTC, but for Belfast, which stays at 02:10 and
    every three hours after it in summer too (sked-a26; the times are in the coastguard's MSI leaflet)."""
    if summer and line.name.startswith("Belfast Coastguard") and line.start % 180 == 130:
        return line._replace(start=(line.start - 60) % 1440, stop=(line.stop - 60) % 1440)
    return line


def schedule(eibi_path, *special_paths):
    """The lines of all files, a special station's with its number; and the special stations"""
    rows, raw = [], []
    summer = os.path.basename(eibi_path).startswith("sked-a")
    for text in lines(eibi_path, "latin-1"):
        c = text.split(";")
        line = schedule_line(c)
        if line:
            rows.append(in_utc(line, summer))
            raw.append(c[4].strip())
    if len(rows) < 1000:
        sys.exit("the EiBi list has only %d lines: not this one" % len(rows))
    special, own, claimed = [], [], collections.defaultdict(list)
    for text in (text for path in special_paths for text in lines(path)):
        if text.startswith("+"):
            line = schedule_line(text[1:].split(";"))
            if not line:
                sys.exit("not a line of a timetable: " + text)
            own.append(line._replace(kind="special", behind=1, special=len(special), mode=special[-1][5]))
            continue
        kind, name, eibi, mode, itu, which, words = text.split(";", 6)
        number = len(special) + 1
        for i, line in enumerate(rows):
            if named(eibi, raw[i]):
                claim = claims(which, line)
                if claim:
                    claimed[i].append(claim._replace(kind="special", behind=int(kind == "jammer"), special=number, mode=mode))
                    itu = itu or line.itu
        special.append([number, kind, name, itu, words, mode])
    out = []
    for i, line in enumerate(rows):
        out += claimed.get(i) or [line]
    known = [l for i in claimed for l in claimed[i]]
    for line in own:        # until the EiBi list has it too
        if not any(k.special == line.special and abs(k.hz - line.hz) <= 500 and k.days & line.days
                   and (not k.sure or not line.sure or abs(k.start - line.start) < 15) and season_overlap(k, line)
                   for k in known):
            out.append(line)
    names = {s[0]: s for s in special}
    out = [l._replace(name=names[l.special][2]) if l.special else l for l in out]
    return out, [s[:5] for s in special]


def places(words_path, folder):
    """The codes' names, and where each area and country is: whole degrees, a country's is its capital's"""
    capital = {}
    for text in lines(os.path.join(folder, "cities500.txt")):
        c = text.split("\t")
        if c[7] == "PPLC":
            capital[c[8]] = (round(float(c[4])), round(float(c[5])))
    country = {c[0]: c[4].strip() for c in (l.split("\t") for l in lines(os.path.join(folder, "countryInfo.txt")))}
    words, where = [], {}
    for text in lines(words_path):
        c = text.split(";")
        if c[0] == "country":
            words.append((c[0], c[1], c[2], c[3] or country.get(c[2], c[1])))
            if len(c) > 5:
                where[c[1]] = (int(c[4]), int(c[5]))
            elif c[2] in capital:
                where[c[1]] = capital[c[2]]
        else:
            words.append((c[0], c[1], "", c[2]))
            if len(c) > 3 and c[1] != "Glo":
                where[c[1]] = (int(c[3]), int(c[4]))
    return words, where


# ---- the callsigns -------------------------------------------------------------------------------------------------

# Countries of the CQ contests that DXCC, the list everyone else goes by, counts to another one
PART_OF = {"4U1V": "OE", "GM/s": "GM", "IG9": "I", "IT9": "I", "JW/b": "JW", "TA1": "TA"}


def callsigns(path, ours):
    """cty.dat (country-files.com/cty-dat-format): entities, and each prefix; a whole call has "=" in front. Two
    entities can claim one call: the first has it."""
    with open(path, encoding="latin-1") as f:
        text = f.read().replace("\r", "").replace("\n", " ")
    known = {c[0]: c[1:] for c in (l.split(";") for l in lines(ours))}
    blocks = [([h.strip() for h in m[1].split(":")], m[2])
              for m in re.finditer(r"\s*((?:[^:;]*:){8})([^;]*);", text)]
    number = {}
    for head, _ in blocks:
        prefix = head[7].lstrip("*")
        if prefix not in PART_OF:
            number[prefix] = len(number) + 1
    entities, prefixes, version = [], {}, ""
    for head, words in blocks:
        prefix = head[7].lstrip("*")
        if prefix in number:
            iso, name = known.get(prefix, ("", ""))
            entities.append((number[prefix], prefix, name or head[0], iso, head[3], int(head[1]), int(head[2]),
                             float(head[4]), -float(head[5])))      # cty.dat counts west as positive
        for word in words.split(","):
            key = re.match(r"\s*(=?[A-Z0-9/]+)", word)
            if key:
                prefixes.setdefault(key[1], number[PART_OF.get(prefix, prefix)])
                if key[1].startswith("=VER2"):
                    version = key[1][1:]
    return entities, prefixes, version


# ---- the towns -----------------------------------------------------------------------------------------------------

# Not sections of a town, nor places that are gone
SKIP = {"PPLX", "PPLH", "PPLQ", "PPLW", "PPLCH"}
PLAIN = str.maketrans({"\u00df": "ss", "\u0142": "l", "\u0141": "L", "\u00f8": "o", "\u00d8": "O", "\u00e6": "ae", "\u00c6": "AE",
                       "\u0111": "d", "\u0110": "D", "\u0131": "i", "\u0153": "oe", "\u0152": "OE", "\u00f0": "d", "\u00d0": "D",
                       "\u00fe": "th", "\u00de": "TH", "\u0127": "h", "\u0126": "H", "\u0167": "t", "\u0166": "T"})


def key_of(text):
    """What is typed and what is stored compare without accents, blanks, dashes and case: src/stations/text.cpp does the same."""
    text = unicodedata.normalize("NFKD", text.translate(PLAIN)).encode("ascii", "ignore").decode()
    return re.sub(r"[^a-z0-9]", "", text.lower())


def towns(folder, db):
    zones, areas = {}, {}
    def number(table, name):
        return table.setdefault(name, len(table) + 1)
    admin1 = {c[0]: c[1] for c in (l.split("\t") for l in lines(os.path.join(folder, "admin1CodesASCII.txt")))}
    rows, capital = [], {}
    for text in lines(os.path.join(folder, "cities500.txt")):
        c = text.split("\t")
        if c[7] in SKIP:
            continue
        lat, lon, people = round(float(c[4]) * 1e4), round(float(c[5]) * 1e4), int(c[14] or 0)
        if people < 500 and c[7] != "PPLC":
            continue
        area, zone = number(areas, admin1.get(c[8] + "." + c[10], "")), number(zones, c[17])
        name = c[1]
        key = key_of(name) or key_of(c[2])
        rows.append((key, name, area, c[8], lat, lon, zone, people, 0))
        if people >= 100000:     # "Londres", "Muenchen": the names a larger town has elsewhere, in Latin letters
            for other in {key_of(o) for o in c[3].split(",") if re.fullmatch(r"[A-Za-z\u00c0-\u024f' .-]{4,}", o)} - {key, ""}:
                rows.append((other, name, area, c[8], lat, lon, zone, people, 1))
        if c[7] == "PPLC" or c[8] not in capital:
            capital[c[8]] = (zone, lat, lon)
    rows.sort()
    db.executemany("INSERT INTO town VALUES(?,?,?,?,?,?,?,?,?,?)", [(r[0], n) + r[1:] for n, r in enumerate(rows)])
    db.executemany("INSERT INTO zone VALUES(?,?)", [(n, z) for z, n in zones.items()])
    db.executemany("INSERT INTO area VALUES(?,?)", [(n, a) for a, n in areas.items()])
    for text in lines(os.path.join(folder, "countryInfo.txt")):
        c = text.split("\t")
        if c[0] in capital:
            db.execute("INSERT INTO country VALUES(?,?,?,?,?)", (c[0], c[4], *capital[c[0]]))
    return len(rows)


# ---- putting it together -------------------------------------------------------------------------------------------

def new_db(path, schema):
    if os.path.exists(path):
        os.remove(path)
    db = sqlite3.connect(path)
    db.execute("PRAGMA page_size = 4096")
    db.execute("PRAGMA application_id = %d" % APP_ID)
    db.execute("PRAGMA user_version = %d" % FORMAT)
    db.executescript(schema)
    return db


def finish(db):
    db.commit()
    db.execute("VACUUM")
    db.execute("ANALYZE")
    db.commit()
    db.close()


def count(db):
    return {table: db.execute("SELECT count(*) FROM " + table).fetchone()[0]
            for table in ("schedule", "special", "local", "aero", "mark", "entity", "prefix")}


def compare(now, last_path):
    """A source that changed its format gives a short list, not an error: such a one must not go out."""
    db = sqlite3.connect("file:%s?mode=ro" % last_path, uri=True)
    last = count(db)
    db.close()
    short = ["%s %d, was %d" % (t, now[t], n) for t, n in last.items() if now[t] < n * 0.8]
    if short:
        sys.exit("much less than last time: " + "; ".join(short))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("inputs")
    ap.add_argument("output")
    ap.add_argument("--last", help="the stations.db made before this one: stop if the new one has much less in it")
    a = ap.parse_args()
    data = lambda name: os.path.join(DATA, name)
    source = lambda name: os.path.join(a.inputs, name)
    eibi = sorted(glob.glob(source("sked-[ab][0-9][0-9].csv")), key=lambda f: (f[-6:-4], f[-7]))
    if not eibi:
        sys.exit("no sked-a26.csv, sked-b26.csv or the like in " + a.inputs)
    eibi = eibi[-1]
    # Of two files the radio takes the newer. The date is that of the downloads, so that an old folder made again
    # doesn't count as new
    made = datetime.date.fromtimestamp(max(os.path.getmtime(f) for f in (eibi, source("cty.dat"), source("local_us.csv"))))

    os.makedirs(a.output, exist_ok=True)
    db = new_db(os.path.join(a.output, "stations.db"), STATIONS)
    # The number stations have a licence of their own, so whoever sells the radio's software leaves them out.
    numbers = glob.glob(data("priyom/number_stations.csv"))
    rows, special = schedule(eibi, *numbers, data("special_stations.csv"))
    rows.sort(key=lambda l: (l.hz, l.start))
    words, where = places(data("words.csv"), a.inputs)
    db.executemany("INSERT INTO word VALUES(?,?,?,?)", words)
    db.executemany("INSERT INTO schedule VALUES(%s)" % ",".join("?" * 23),
                   [l[:19] + where.get(l.target or l.itu, (None, None)) + where.get(l.site or l.itu, (None, None)) for l in rows])
    db.executemany("INSERT INTO special VALUES(?,?,?,?,?)", special)
    local = []
    for path in (data("local_uk.csv"), source("local_us.csv")):
        for text in lines(path):
            c = text.split(";") + [None]
            local.append((int(c[0]) * 1000, round(float(c[1]) * 1e4), round(float(c[2]) * 1e4), round(float(c[3]) * 1000),
                          round(float(c[4])) if c[4] else None, c[5], c[6]))
    local.sort(key=lambda t: t[:1] + t[5:6])
    db.executemany("INSERT INTO local VALUES(?,?,?,?,?,?,?)", local)
    for number, text in enumerate(lines(data("aero.csv")), 1):
        code, area, name, kind, areas, khz = text.split(";")
        db.execute("INSERT INTO family VALUES(?,?,?,?,?,?)", (number, code, area, name, kind, areas))
        db.executemany("INSERT INTO aero VALUES(?,?)", [(int(k) * 1000, number) for k in khz.split()])
    for rank, text in enumerate(lines(data("marks.csv"))):
        name, kind, regions, hz = text.split(";")
        db.executemany("INSERT INTO mark VALUES(?,?,?,?,?)", [(int(h), rank, name, kind, regions) for h in hz.split()])
    entities, prefixes, version = callsigns(source("cty.dat"), data("dxcc.csv"))
    db.executemany("INSERT INTO entity VALUES(?,?,?,?,?,?,?,?,?)", entities)
    db.executemany("INSERT INTO prefix VALUES(?,?)", sorted(prefixes.items()))
    db.executemany("INSERT INTO info VALUES(?,?)", [
        ("made", made.isoformat()), ("schedule", os.path.basename(eibi)[5:8]), ("callsigns", version),
        ("local", " ".join(sorted(" ".join(LOCAL.values()).split())))])
    db.executescript(STATIONS_INDEX)
    now = count(db)
    finish(db)
    print(", ".join("%s %d" % n for n in now.items()))
    if a.last:
        compare(now, a.last)
    db = new_db(os.path.join(a.output, "towns.db"), TOWNS)
    print("towns %d" % towns(a.inputs, db))
    finish(db)


if __name__ == "__main__":
    main()
