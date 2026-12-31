"""What the pretend Stations knows for the Broadcasts app: a few real answers of the real service at 00:14 UTC on
31 December 2026, in answers/broadcasts.json. It picks from them by what is asked, as docs/services.md says."""

import json
import pathlib

NOW = 1798676081  # as Display's clock stands in the tests

RANGES = {"all": (0, 10**12), "mw": (525_000, 1_705_000), "sw": (1_705_001, 30_000_000)}
KINDS = ("numbers", "military", "marker", "jammer", "time", "other")


class World:
    def __init__(self):
        file = pathlib.Path(__file__).resolve().parent / "answers" / "broadcasts.json"
        self.known = json.loads(file.read_text())
        self.stations = self.known["stations"]
        self.many = 0  # that many more, which are on air on shortwave
        self.part_time = False
        self.asked = []  # as (what, arguments)

    def all(self):
        made = [{"country": "Made up", "id": f"Zed {i:04}/ZZZ", "iso": "", "itu": "ZZZ", "kind": "broadcast",
                 "name": f"Zed {i:04}", "freqs": [{"hz": 9_000_000 + i * 1000, "lang": "English", "mode": "am", "on": True,
                                                   "start": 0, "stop": 1440, "target": "Europe"}]}
                for i in range(self.many)]
        return self.stations + made

    def look(self, what, args):
        self.asked.append((what, args))
        return getattr(self, "look_" + what)(**{name + "_": value for name, value in args.items()})

    def some(self, first, last, now):
        """Each with only its frequencies that fit, and left out without any."""
        for station in self.all():
            freqs = [f for f in station["freqs"] if first <= f["hz"] <= last and (f["on"] or not now)]
            if freqs:
                freqs.sort(key=lambda f: not f["on"])
                later = [f["next"] for f in freqs if f.get("next")]
                yield {**station, "freqs": freqs, "best": 0, "on": sum(f["on"] for f in freqs), "times": len(freqs),
                       "next": min(later, default=None)}

    def look_global(self, part_="all", on_air_=False, country_="", from_=0, max_=200):
        found = [s for s in self.some(*RANGES[part_], on_air_) if country_ in ("", s["itu"])]
        return {"total": len(found), "from": from_, "stations": found[from_:from_ + min(max_, 200)]}

    def look_countries(self, part_="all", on_air_=False):
        found, countries = list(self.some(*RANGES[part_], on_air_)), {}
        for s in found:
            country = countries.setdefault(s["itu"], {"itu": s["itu"], "iso": s["iso"], "name": s["country"],
                                                      "stations": 0, "on": 0})
            country["stations"] += 1
            country["on"] += s["on"] > 0
        return {"stations": len(found), "countries": sorted(countries.values(), key=lambda c: c["name"])}

    def look_station(self, id_, part_="all", on_="any"):
        for s in self.some(*RANGES[part_], on_ == "now"):
            if s["id"] == id_:
                text = [special["text"] for special in self.known["special"] if special["id"] == id_]
                return {**s, "text": text[0]} if text else s
        return None

    def look_find(self, text_="", kinds_=(), on_="any", from_=0, to_=10**12, skip_=0, max_=50):
        found = [s for s in self.some(from_, to_, on_ == "now") if s["kind"] in kinds_]
        if "local" in kinds_:
            found += [{"id": "local:" + s["name"], "iso": "", "itu": "", "country": "", "kind": "local",
                       "name": s["name"], "best": 0, "on": 1, "times": 1, "next": None,
                       "freqs": [{"hz": s["hz"], "mode": s["mode"], "on": True, "next": None}]}
                      for s in self.known["local"] if from_ <= s["hz"] <= to_]
        words = text_.lower().split()
        found = [s for s in found if all(word in (s["name"] + " " + s["country"]).lower() for word in words)]
        return {"total": len(found), "rows": found[skip_:skip_ + min(max_, 200)]}

    def look_local(self, part_="all", on_air_=False):
        fm = {"all": (True, False), "fm": (True,), "am": (False,)}[part_]
        found = [s for s in self.known["local"] if (s["hz"] > 30_000_000) in fm and (s["on"] or not on_air_)]
        return {"grid": "IO91WM", "has_list": True, "part_time": self.part_time, "stations": found}

    def look_special(self, view_="guide", kind_=""):
        found = self.known["special"]
        if view_ == "guide":
            return {"stations": found}
        if kind_:
            return {"stations": [s for s in found if s["kind"] == kind_]}
        of_kind = {kind: [s for s in found if s["kind"] == kind] for kind in KINDS}
        return {"kinds": [{"kind": kind, "stations": len(of), "on": sum(s["when"] in ("on", "all_day") for s in of)}
                          for kind, of in of_kind.items() if of]}

    def look_aircraft(self, area_="europe"):
        europe, airlines = self.known["aircraft"], self.known["airlines"]
        families = {"europe": europe, "airlines": airlines, "all": europe + airlines}.get(area_, [])
        return {"area": area_, "families": families}

    def look_lists(self):
        return {"failed": False, "from": "system", "local_here": True, "made_time": NOW - 881, "message": "",
                "percent": 0, "season": "b26", "season_over": False, "updating": False}
