"""What the services say to the Logbook: Settings' Logbook with 248 contacts and 1,204 stations heard, Online with the
four sites, and who has recordings and pictures. It does what it's asked, by the names in docs/services.md, so that a
test sees on the screen what was changed. What it's asked to do is in `screen.asked`, as for every pretend service."""

import calendar
import math
import time

import pretend

NOW = 1798676081  # 00:14:41 UTC on 31 December 2026, when the clock of the tests stands still
MINUTE, HOUR, DAY = 60, 3600, 86400
HERE = (51.52, -0.12)  # IO91WM

# Callsign, flag, country, latitude, longitude, and whether they say their grid square
STATIONS = [
    ("DL0CALL", "de", "Germany", 52.5, 13.0, True), ("JA0CALL", "jp", "Japan", 35.5, 139.0, True),
    ("EA0CALL", "es", "Spain", 40.5, -3.0, True), ("F0CALL/P", "fr", "France", 48.5, 3.0, False),
    ("SM0CALL", "se", "Sweden", 59.5, 19.0, True), ("EI0CALL", "ie", "Ireland", 53.5, -7.0, True),
    ("W0CALL", "us", "United States", 44.5, -93.0, True), ("PY0CALL", "br", "Brazil", -23.5, -47.0, True),
    ("K0CALL", "us", "United States", 39.5, -75.0, True), ("OK0CALL", "cz", "Czechia", 50.5, 15.0, True),
    ("VK0CALL", "au", "Australia", -33.5, 151.0, True), ("I0CALL", "it", "Italy", 41.5, 13.0, True),
    ("SP0CALL", "pl", "Poland", 52.5, 21.0, True), ("OH0CALL", "fi", "Finland", 60.5, 25.0, True),
    ("LA0CALL", "no", "Norway", 59.5, 11.0, True), ("OZ0CALL", "dk", "Denmark", 55.5, 13.0, True),
    ("PA0CALL", "nl", "Netherlands", 52.5, 5.0, True), ("ON0CALL", "be", "Belgium", 50.5, 5.0, True),
    ("HB0CALL", "ch", "Switzerland", 47.5, 9.0, True), ("OE0CALL", "at", "Austria", 48.5, 17.0, True),
    ("YO0CALL", "ro", "Romania", 45.9, 24.9, False), ("SV0CALL", "gr", "Greece", 37.5, 23.0, True),
    ("TA0CALL", "tr", "Turkey", 39.0, 35.2, False), ("4X0CALL", "il", "Israel", 31.5, 35.0, True),
    ("ZS0CALL", "za", "South Africa", -26.5, 29.0, True), ("CT0CALL", "pt", "Portugal", 38.5, -9.0, True),
    ("TF0CALL", "is", "Iceland", 64.5, -21.0, True), ("VE0CALL", "ca", "Canada", 45.5, -75.0, True),
    ("LU0CALL", "ar", "Argentina", -34.5, -59.0, True), ("ZL0CALL", "nz", "New Zealand", -41.5, 175.0, True),
    ("VU0CALL", "in", "India", 21.1, 78.6, False), ("YB0CALL", "id", "Indonesia", -6.5, 107.0, True),
    ("KH0CALL", "us", "United States", 21.5, -157.0, True), ("GM0CALL", "gb", "Scotland", 55.5, -3.0, True),
    ("GW0CALL", "gb", "Wales", 51.5, -3.0, True), ("G0CALL", "gb", "England", 52.5, -1.0, True),
]
BANDS = {"80m": 3_650_000, "40m": 7_130_000, "20m": 14_250_000, "15m": 21_260_000, "10m": 28_480_000}
MODES = ["USB", "CW", "FT8", "PSK31"]


def grid(lat, lon):
    lon, lat = lon + 180, lat + 90
    return chr(65 + int(lon / 20)) + chr(65 + int(lat / 10)) + str(int(lon % 20 / 2)) + str(int(lat % 10))


def km(lat, lon):
    a, b, turn = math.radians(HERE[0]), math.radians(lat), math.radians(lon - HERE[1])
    return round(6371 * math.acos(min(1, math.sin(a) * math.sin(b) + math.cos(a) * math.cos(b) * math.cos(turn))), 1)


def utc(text):
    return calendar.timegm(time.strptime(text, "%Y-%m-%d %H:%M"))


def station(call):
    _, flag, country, lat, lon, says = next(s for s in STATIONS if s[0] == call)
    return {"call": call, "flag": flag, "country": country, "lat": lat, "lon": lon, "km": km(lat, lon),
            "grid": grid(lat, lon) if says else "", "placed": "grid" if says else "country"}


def contact(id_, call, when, hz, band, mode, sent, received, sites=(), **more):
    at = when if isinstance(when, int) else utc(when)
    moment = time.gmtime(at)
    who = station(call)
    return {"id": id_, "call": call, "at": at, "qso_date": time.strftime("%Y%m%d", moment),
            "time_on": time.strftime("%H%M%S", moment), "hz": hz, "band": band, "mode_name": mode, "rst_sent": sent,
            "rst_rcvd": received, "gridsquare": who["grid"], "tx_pwr": "5", "station_callsign": "N0CALL",
            "my_gridsquare": "IO91WM", "country": who["country"], "flag": who["flag"], "km": who["km"],
            "sites": [{"site": site, "state": state, "at": at, "reason": reason} for site, state, reason in sites],
            **more}


def contacts():
    out = [
        contact(248, "DL0CALL", "2026-12-31 00:11", 14_285_000, "20m", "USB", "59", "57",
                [("lotw", "waiting", ""), ("qrz", "waiting", "")], name="Anna", qth="Berlin", reference="DE-0123",
                kind="park", my_reference="G/AB-123", my_kind="hill", notes="Nice signal, first contact",
                send_after=utc("2026-12-31 01:11")),
        contact(247, "JA0CALL", "2026-12-30 23:52", 14_031_000, "20m", "CW", "599", "579", [("lotw", "sent", "")]),
        contact(246, "EA0CALL", "2026-12-30 23:40", 14_074_000, "20m", "FT8", "-12", "-07",
                [("lotw", "confirmed", ""), ("qrz", "sent", "")]),
        contact(245, "F0CALL/P", "2026-12-30 19:04", 7_130_000, "40m", "LSB", "59", "55", [("lotw", "sent", "")]),
        contact(244, "SM0CALL", "2026-12-28 21:15", 3_582_000, "80m", "PSK31", "599", "599",
                [("eqsl", "confirmed", "")]),
        contact(243, "EI0CALL", "2026-12-28 20:58", 3_710_000, "80m", "LSB", "59", "59",
                [("qrz", "refused", "That key isn't right."), ("eqsl", "waiting", "")]),
        contact(242, "W0CALL", "2025-11-09 15:20", 28_400_000, "10m", "USB", "55", "57", [("lotw", "confirmed", "")]),
    ]
    for i in range(241, 0, -1):
        call = STATIONS[i * 7 % len(STATIONS)][0]
        band = list(BANDS)[i * 3 % len(BANDS)]
        mode = MODES[i % len(MODES)]
        report = {"USB": "59", "FT8": "-09"}.get(mode, "599")
        state = "confirmed" if i % 3 else "sent"
        out.append(contact(i, call, utc("2025-11-08 18:00") - (241 - i) * 31 * HOUR, BANDS[band] + i * 100, band, mode,
                           report, report, [("lotw", state, "")]))
    return out


def heard_row(id_, call, last, hz, band, mode, strength, times=1, source="digital", **more):
    who = station(call) if any(call == s[0] for s in STATIONS) else {}
    return {"id": id_, "call": call, "source": source, "hz": hz, "band": band, "mode": mode, "strength": strength,
            "last": last, "first": last - times * 15 * MINUTE if times > 1 else last, "times": times, "grid": "",
            "country": "", "flag": "", "km": None, "placed": "", "name": "", "note": "", "signal": "", **who, **more}


def heard():
    ft8 = 14_074_000
    out = [
        heard_row(1204, "Radio Habana Cuba", utc("2026-12-31 00:12"), 11_760_000, "", "AM", "", source="you",
                  signal="S9", country="Cuba", flag="cu", km=7500, lat=22.95, lon=-82.55,
                  note="News in English, clear with a little fading"),
        heard_row(1203, "JA0CALL", utc("2026-12-31 00:11"), ft8, "20m", "FT8", "-14 dB", 6),
        heard_row(1202, "DL0CALL", utc("2026-12-31 00:09"), 14_285_000, "20m", "USB", "", source="you", signal="57",
                  name="Anna", contacted=True),
        heard_row(1201, "PY0CALL", utc("2026-12-31 00:02"), 14_078_000, "20m", "JS8", "-19 dB", contacted=True),
        heard_row(1200, "K0CALL", utc("2026-12-30 23:38"), 14_095_600, "20m", "WSPR", "-24 dB"),
        heard_row(1199, "OK0CALL", utc("2026-12-30 22:24"), 14_071_000, "20m", "PSK31", ""),
        heard_row(1198, "VK0CALL", utc("2026-12-30 21:50"), ft8, "20m", "FT8", "-20 dB", contacted=True),
    ]
    for i in range(1197, 0, -1):
        band = list(BANDS)[i * 2 % len(BANDS)]
        out.append(heard_row(i, STATIONS[i * 5 % len(STATIONS)][0], utc("2026-12-30 21:40") - (1197 - i) * 4 * MINUTE,
                             BANDS[band] - 176_000, band, "FT8", f"{-(i % 21):+03d} dB", 1 + i % 5,
                             contacted=i % 3 == 0))
    return out


class Logbook(pretend.Service):
    def __init__(self, address, name, asked):
        self.contacts, self.heard, self.deaf = contacts(), heard(), False
        self.questions = []  # what it was asked to look at, as (what, arguments)
        self.counts = [{"site": "lotw", "sent": 246, "waiting": 1, "confirmed": 131, "older": 248},
                       {"site": "qrz", "sent": 246, "waiting": 1, "confirmed": 104, "older": 1},
                       {"site": "eqsl", "sent": 245, "waiting": 1, "confirmed": 88, "older": 0},
                       {"site": "clublog", "sent": None, "waiting": None, "confirmed": None, "older": 248}]
        super().__init__(address, name, asked)

    def news(self, *whats):
        for what in whats:
            fields = {pretend.ox62.PATH: "/org/ox62/Logbook", pretend.ox62.INTERFACE: "org.ox62.Look1",
                      pretend.ox62.MEMBER: "Changed"}
            self.write_texts(pretend.ox62.SIGNAL, fields, what, "null")

    def look(self, what, args):
        self.questions.append((what, args))
        if what in self.looks:  # a test wants to hear something else
            return self.looks[what]
        return getattr(self, "look_" + what)(**{name + "_": value for name, value in args.items()})

    @staticmethod
    def part(rows, name, band=None, mode=None, since=0, until=10**12, search="", source=None, limit=100, offset=0,
             around=None):
        at = "at" if name == "contacts" else "last"
        found = [r for r in rows if (not band or r["band"] == band) and since <= r[at] <= until and
                 search in r["call"] and (not source or r["source"] == source)]
        if around is not None:
            index = next((i for i, r in enumerate(found) if r["id"] == around), 0)
            offset = max(index - limit // 2, 0)
        return {"total": len(found), "offset": offset, name: found[offset:offset + limit]}

    def look_contacts(self, **args):
        return self.part(self.contacts, "contacts", **{k[:-1]: v for k, v in args.items()})

    def look_heard(self, **args):
        return self.part(self.heard, "heard", **{k[:-1]: v for k, v in args.items()})

    def look_contact(self, id_):
        return next((c for c in self.contacts if c["id"] == id_), None)

    def look_bands(self, list_):
        there = {r["band"] for r in (self.contacts if list_ == "contacts" else self.heard)}
        return [band for band in BANDS if band in there]

    def look_contacts_map(self, band_=None, since_=0):
        out = {}
        for c in self.contacts:
            if (band_ and c["band"] != band_) or c["at"] < since_:
                continue
            confirmed = any(s["state"] == "confirmed" for s in c["sites"])
            if c["call"] not in out:
                out[c["call"]] = {**station(c["call"]), **{k: c[k] for k in (
                    "id", "hz", "band", "mode_name", "rst_sent", "rst_rcvd", "sites")}, "last": c["at"], "times": 0,
                    "confirmed": False}
            out[c["call"]]["times"] += 1
            out[c["call"]]["confirmed"] |= confirmed
        return list(out.values())

    def look_heard_map(self, band_=None, since_=0, source_=None):
        out = {}
        for h in self.heard:
            if h["km"] is not None and (not band_ or h["band"] == band_) and h["last"] >= since_ and \
                    (not source_ or h["source"] == source_):
                out.setdefault(h["call"], h)
        return list(out.values())

    def look_worked(self, calls_, band_="", mode_=""):
        out = {}
        for one in calls_:
            mine = [c for c in self.contacts if c["call"] == one["call"]]
            out[one["call"]] = {"times": len(mine), "last": max((c["at"] for c in mine), default=0),
                                "here": any(c["band"] == band_ and c["mode_name"] == mode_ for c in mine),
                                "new_country": not any(c["country"] == one["country"] for c in self.contacts)}
        return out

    def look_summary(self, by_):
        out = {}
        for c in self.contacts:
            if place := c.get(by_):
                out.setdefault(place, {"name": place, "contacts": 0, "calls": 0, "last": c["at"]})["contacts"] += 1
        return list(out.values())

    def look_sites(self):
        return self.counts

    # ---- what it's asked to do

    def obey(self, door, action, args):
        answer = super().obey(door, action, args)
        if isinstance(answer, pretend.ox62.Refused) or not hasattr(self, "do_" + action):
            return answer
        return getattr(self, "do_" + action)(args)

    def do_contact_add(self, given):
        if not given.get("time_on"):
            return pretend.ox62.Refused("Add the time first.")
        if not given.get("hz") and not given.get("band"):
            return pretend.ox62.Refused("Add the frequency first.")
        id_ = max(c["id"] for c in self.contacts) + 1
        at = calendar.timegm(time.strptime(given["qso_date"] + given["time_on"], "%Y%m%d%H%M%S"))
        self.contacts.append({"band": "20m", "hz": None, "country": "", "flag": "", "km": None, "sites": [],
                              "mode_name": given.get("mode", ""), **given, "id": id_, "at": at})
        self.contacts.sort(key=lambda c: -c["at"])
        self.news("contacts")
        return {"id": id_}

    def do_contact_change(self, given):
        self.look_contact(given["id"]).update(given)
        self.news("contacts", "contact")

    def do_contact_delete(self, given):
        self.contacts = [c for c in self.contacts if c["id"] != given["id"]]
        self.news("contacts", "contact")

    def do_heard_write(self, given):
        out = []
        for one in given["entries"]:
            if not one.get("time_on"):
                out.append({"why": "Add the time first."})
                continue
            id_ = max(h["id"] for h in self.heard) + 1
            at = calendar.timegm(time.strptime(one["qso_date"] + one["time_on"], "%Y%m%d%H%M%S"))
            self.heard.append(heard_row(id_, one["call"], at, one.get("hz", 0), one.get("band", ""),
                                        one.get("mode", ""), "", source="you", signal=one.get("signal", "")))
            out.append({"id": id_})
        self.heard.sort(key=lambda h: -h["last"])
        self.news("heard")
        return out

    def do_heard_change(self, given):
        next(h for h in self.heard if h["id"] == given["id"]).update(given)
        self.news("heard")

    def do_heard_delete(self, given):
        self.heard = [h for h in self.heard if h["id"] != given["id"]]
        self.news("heard")


class Online(pretend.Service):
    """HamQTH's names, and how the four sites are."""

    names = {"1Q7NEW": {"name": "Berta", "qth": "Hamburg", "grid": "JO43"}}

    def look(self, what, args):
        return self.names.get(args["call"], {}) if what == "callbook" else super().look(what, args)


SERVICES = {"Logbook": Logbook, "Online": Online, "Digital": pretend.Service, "Weather": pretend.Service}


def join(screen, without=()):
    """They come later than the others: a Logbook that isn't there yet is something to test as well."""
    for name, kind in SERVICES.items():
        if name not in without:
            screen.services[name] = kind(screen.bus, name, screen.asked)
    sound = screen.services["Sound"]
    sound.tell("recordings", RECORDINGS)
    screen.services["System"].tell("card", {"free_bytes": 23.6e9, "total_bytes": 31.9e9})
    screen.rest()


RECORDINGS = [
    {"file": "a.wav", "time": utc("2026-12-31 00:06"), "hz": 14_205_000, "mode": "usb", "name": "DL0CALL calling CQ",
     "was": "20m", "note": "My first station from Berlin", "seconds": 42.4, "bytes": 2_000_000},
    {"file": "b.wav", "time": utc("2026-12-30 21:03"), "hz": 6_070_000, "mode": "am", "name": "Channel 292",
     "seconds": 190.0, "bytes": 9_100_000},
    {"file": "c.wav", "time": utc("2026-12-30 20:47"), "hz": 121_500_000, "mode": "am", "name": "Emergency",
     "seconds": 9.2, "bytes": 440_000},
    {"file": "d.wav", "time": utc("2026-12-29 18:20"), "hz": 3_413_000, "mode": "usb", "name": "Shannon Volmet",
     "seconds": 60.0, "bytes": 2_900_000}]
