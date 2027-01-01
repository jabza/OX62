#!/usr/bin/env python3
"""The Broadcasts app, on the pretend Stations of broadcasts.py: broadcasts_test.py DISPLAY PARTS [TEST]..."""

import unittest

from screen_test import PARTS, Test

NONSENSE = [None, 7, "text", [], {}, [[[]]], [None, 7, "x", {}],
            {"stations": 7, "rows": "x", "countries": {}, "kinds": 1, "families": None, "freqs": 3, "total": "many"},
            {"total": 10**30, "from": -5, "stations": [None, 1, "x", {}, {"freqs": [None, {}, {"hz": -1}, {"hz": 1e300}]}],
             "rows": [{"name": 5, "freqs": {}}], "countries": [None, {"name": [], "stations": "x"}],
             "kinds": [{"kind": 7}, None], "families": [None, {"freqs": [None, {"hz": "x"}]}]},
            {"total": 3, "from": 0, "part_time": "x", "grid": 7, "has_list": [], "stations": [
                {"id": "a", "name": "N" * 5000, "country": "C" * 5000, "iso": "zzzz", "best": 10**6, "on": -3,
                 "times": 10**9, "kind": "special", "when": "next", "start": 2**62, "stop": -(2**62), "bars": 99,
                 "hz": 5_000_000, "mode": "?", "text": "T" * 20000,
                 "freqs": [{"hz": 5_000_000, "mode": "?" * 500, "on": True, "start": -9, "stop": 10**9, "next": 2**62,
                            "lang": "L" * 500, "target": "\n\t\x01", "slots": " ", "days": "D" * 90,
                            "site_iso": "\u00e9"}] * 3}] * 3}]


class Broadcasts(Test):
    options = {"settings": {"display.last_app": "broadcasts"}}
    lists = ("Local", "Global", "Countries", "Special", "Aircraft", "Search")
    first = "Local"

    def setUp(self):
        super().setUp()
        self.stations = self.screen.services["Stations"]
        self.world = self.stations.world
        self.screen.press("app", "knob")
        self.go(self.first)

    def go(self, name):
        """To one of the lists, from the first one."""
        for _ in range(self.lists.index(name)):
            self.screen.press("f1")
        self.screen.asks()
        self.world.asked.clear()

    def chosen(self):
        """The name and the frequency of the chosen row: what Memory, Save would keep."""
        before = self.screen.asks()
        self.screen.press("f5")
        saved = self.screen.asks()
        self.screen.asked.extend(before)
        if not saved:
            return None
        ((door, action, memory),) = saved
        self.assertEqual((door, action), ("listen", "memory_add"))
        return memory["name"], memory["hz"]

    def choose(self, name):
        for _ in range(100):
            if self.chosen()[0] == name:
                return
            self.screen.turn("outer", 1)
        self.fail(f"{name} isn't in the list")

    def tune(self, hz, mode):
        self.screen.tell("Radio", "state", hz=hz, mode=mode)

    def questions(self, what):
        out = [args for asked, args in self.world.asked if asked == what]
        self.world.asked.clear()
        return out

    def kept(self):
        """What it has Settings remember."""
        values = [args["value"] for _, action, args in self.screen.asks() if action == "keep"]
        self.assertTrue(values, "It didn't keep anything")
        return values[-1]


class EveryList(Broadcasts):
    def test_the_first_time_it_opens_on_local(self):
        self.assertEqual(self.chosen(), ("Rinse FM", 106_800_000))

    def test_where_nothing_is_near_it_opens_on_global_the_first_time(self):
        self.world.known["local"] = []
        self.again(None)
        self.screen.press("f1")
        self.assertEqual(self.kept()["list"], "countries")
        self.again({"list": "local"})  # chosen by you, so it stays
        self.screen.press("f1")
        self.assertEqual(self.kept()["list"], "global")

    def test_list_steps_through_all_six(self):
        for name in ("global", "countries", "special", "aircraft", "search"):
            self.screen.press("f1")
            self.assertEqual(self.kept()["list"], name)
        self.screen.press("app")  # the keyboard of Search, given up
        self.screen.press("f1")
        self.assertEqual(self.kept()["list"], "local")

    def test_it_never_moves_the_radio_by_itself(self):
        for _ in range(6):
            self.screen.press("f1", "f1")
            self.screen.turn("outer", 3)
            self.screen.turn("inner", 2)
            self.screen.hold("knob")
            self.screen.passes(61_000)
        doors = {(door, action) for door, action, _ in self.screen.asks()}
        self.assertLessEqual(doors, {("change", "keep")})

    def test_the_middle_button_and_the_double_knob_do_the_same(self):
        for key in ("knob", "f3"):
            self.screen.press(key)
            self.asked(("listen", "tune", {"hz": 106_800_000, "mode": "wfm"}))
            self.assertEqual(self.shown()["app"], "broadcasts")

    def test_a_refusal_is_shown_as_it_is(self):
        for service, action, key in (("Radio", "tune", "knob"), ("Settings", "memory_add", "f5")):
            with self.subTest(action):
                self.screen.passes(20_000)
                before = self.screen.picture()
                self.screen.services[service].refuses[action] = "Wait until the radio has finished sending."
                self.screen.press(key)
                self.assertFalse(self.same(before, self.screen.picture(), (100, 180, 700, 420)))

    def test_what_was_kept_is_used(self):
        for kept, chosen in (({"list": "aircraft", "area": "airlines"}, 3_007_000),
                             ({"list": "global", "global_part": "mw", "on_air": True}, 1_071_000),
                             ({"list": 7, "area": [], "on_air": "x"}, 106_800_000)):
            with self.subTest(kept):
                self.again(kept)
                self.assertEqual(self.chosen()[1], chosen)

    def test_grouped_by_country_from_before_is_countries_now(self):
        self.again({"list": "global", "by_country": True})
        self.assertIsNone(self.chosen())
        self.screen.press("f1")
        self.assertEqual(self.kept()["list"], "special")

    def again(self, kept):
        """A radio that has just been switched on."""
        self.screen.display.terminate()
        self.screen.display.wait(20)
        self.screen.services["Settings"].looks["kept"] = kept
        self.screen.start_display()
        self.screen.press("app", "knob")
        self.screen.asks()

    def test_it_comes_back_to_where_you_were(self):
        self.screen.press("f1")
        self.choose("Radio Habana Cuba")
        self.screen.press("knob")
        self.screen.turn("outer", 2)
        name, hz = self.chosen()
        self.assertEqual(name, "Radio Habana Cuba")
        self.screen.press("gen", "app", "knob")
        self.assertEqual(self.chosen(), (name, hz))
        self.screen.press("f1")  # Back
        self.assertEqual(self.chosen()[0], "Radio Habana Cuba")

    def test_without_stations(self):
        self.screen.press("gen")
        self.screen.stop("Stations")
        self.screen.passes(5000)
        self.screen.press("app", "knob")
        for _ in range(6):
            self.assertIsNone(self.chosen())
            self.screen.press("knob", "f2", "f4", "f3", "f1")
            self.screen.turn("outer", 1)
            self.screen.turn("inner", 1)
            self.screen.passes(400)
        while self.shown()["app"] != "broadcasts":
            self.screen.press("app")
        self.screen.start("Stations")
        self.screen.passes(3000)
        for _ in range(6):
            if self.chosen() == ("Rinse FM", 106_800_000):
                return
            self.screen.press("f1")
        self.fail("It didn't notice Stations")

    def test_an_empty_list_says_what_helps(self):
        """Turning Filter to All only when it isn't, and so on: three different sentences."""
        self.world.stations = []
        self.screen.press("f1")
        words = [self.screen.picture()]  # nothing on air now
        self.screen.press("f4")
        words.append(self.screen.picture())  # no lists
        self.screen.press("f2")
        words.append(self.screen.picture())  # nothing in this part
        for i, one in enumerate(words):
            for other in words[:i]:
                self.assertFalse(self.same(one, other, (0, 172, 800, 385)))
        self.screen.asks()  # what it kept
        self.screen.press("knob")
        self.asked()

    def test_the_rows_stay_when_stations_restarts(self):
        self.screen.press("f1")
        self.choose("Delhi Radio")
        with_it = self.screen.picture()
        self.screen.stop("Stations")
        self.assertEqual(self.chosen()[0], "Delhi Radio")
        self.assertTrue(self.same(with_it, self.screen.picture(), (0, 120, 800, 385)))
        self.screen.start("Stations")
        self.screen.passes(3000)
        self.assertEqual(self.chosen()[0], "Delhi Radio")

    def test_nonsense(self):
        whats = ("local", "global", "countries", "special", "aircraft", "find", "station", "lists")
        for answer in NONSENSE:
            with self.subTest(str(answer)[:60]):
                for what in whats:
                    self.stations.looks[what] = answer
                self.stations.news(*whats)
                self.screen.rest()
                for _ in range(6):
                    self.screen.press("knob", "f4", "knob", "f2", "f5", "f1")
                    self.screen.turn("outer", 2)
                    self.screen.turn("inner", 1)
                    self.screen.type("a")
                    self.screen.passes(300)
                self.screen.picture()
                while self.shown()["app"] != "broadcasts":
                    self.screen.press("app")
                    self.screen.press("knob")

    def test_the_clock_is_not_set(self):
        self.screen.press("f1")
        self.screen.asks()
        self.world.asked.clear()
        self.screen.tell("System", "clock", set_by=None)
        self.assertEqual({q["on_air"] for q in self.questions("global")}, {False})
        self.choose("Ballsmacker Radio")  # not on air now
        self.screen.press("f4")
        self.assertEqual(self.questions("global"), [])
        self.assertEqual([a for a in self.screen.asks() if a[1] == "keep"], [])
        self.screen.tell("System", "clock", set_by="internet")
        self.assertEqual({q["on_air"] for q in self.questions("global")}, {True})


class Local(Broadcasts):
    def test_the_ring_passes_over_the_headings(self):
        seen = {self.chosen()}
        for _ in range(60):
            self.screen.passes(1000)  # not turned quickly
            self.screen.turn("outer", 1)
            seen.add(self.chosen())
        self.assertEqual(len(seen), len(self.world.known["local"]))

    def test_filter(self):
        for part in ("fm", "am", "all"):
            self.screen.press("f2")
            self.assertEqual(self.kept()["local_part"], part)
            self.assertEqual(self.questions("local")[-1]["part"], part)
            self.assertEqual(self.chosen()[1] < 30_000_000, part != "fm")  # with All it stays on the same one

    def test_show_only_when_one_is_not_on_all_day(self):
        self.screen.press("f4")
        self.asked()
        self.world.part_time = True
        self.world.known["local"][0]["on"] = False
        self.stations.news("local")
        self.screen.rest()
        self.assertEqual(self.chosen()[0], "BBC Radio 2")  # the next one is chosen
        self.screen.press("f4")
        self.assertFalse(self.kept()["on_air"])
        self.screen.turn("outer", -5)
        self.assertEqual(self.chosen()[0], "Rinse FM")


class Global(Broadcasts):
    first = "Global"

    def test_filter_and_show(self):
        self.assertEqual(self.chosen()[0], "4XZ Israeli Navy")
        for part in ("mw", "sw", "all"):
            self.screen.press("f2")
            self.assertEqual(self.kept()["global_part"], part)
            self.assertEqual(self.questions("global"), [{"part": part, "on_air": True, "from": 0, "max": 200}])
        self.screen.press("f4")
        self.assertFalse(self.kept()["on_air"])
        self.assertEqual(self.questions("global"), [{"part": "all", "on_air": False, "from": 0, "max": 200}])

    def test_a_filter_keeps_the_chosen_one_or_the_next(self):
        self.choose("Channel 292")
        self.screen.press("f2")  # medium wave, where it isn't
        self.assertEqual(self.chosen()[0], "China Radio Int.")
        self.screen.press("f2")
        self.assertEqual(self.chosen()[0], "China Radio Int.")

    def test_one_frequency_tunes(self):
        self.choose("Delhi Radio")
        self.screen.press("f3")
        self.asked(("listen", "tune", {"hz": 10_084_000, "mode": "usb"}))

    def test_several_open_and_back_returns(self):
        self.choose("AIR Akashvani Ext.Sce")
        self.screen.press("f3")
        self.asked()
        self.assertEqual(self.questions("station")[-1], {"id": "AIR Akashvani Ext.Sce/IND", "on": "now"})
        self.screen.turn("outer", 1)
        self.screen.press("f3")
        self.asked(("listen", "tune", {"hz": 15_410_000, "mode": "am"}))
        self.screen.press("f1")
        self.assertEqual(self.chosen()[0], "AIR Akashvani Ext.Sce")
        self.screen.press("f3", "escape")
        self.assertEqual(self.chosen()[0], "AIR Akashvani Ext.Sce")
        self.screen.press("f1")
        self.assertEqual(self.kept()["list"], "countries")

    def test_the_inner_ring_picks_one_of_its_frequencies(self):
        self.choose("AIR Akashvani Ext.Sce")
        self.screen.turn("inner", 1)
        self.assertEqual(self.chosen()[1], 15_410_000)
        self.screen.press("knob")
        self.asked(("listen", "tune", {"hz": 15_410_000, "mode": "am"}))
        self.screen.turn("inner", 1)  # around again
        self.assertEqual(self.chosen()[1], 1_071_000)
        self.screen.turn("inner", -1)
        self.screen.passes(60_000)
        self.stations.news("global")
        self.screen.rest()
        self.assertEqual(self.chosen()[1], 15_410_000)  # the minute doesn't take it back
        self.screen.turn("outer", 1)
        self.screen.turn("outer", -1)
        self.screen.press("knob")  # opens again
        self.asked()

    def test_the_inner_ring_does_nothing_on_other_rows(self):
        self.choose("Delhi Radio")
        before = self.screen.picture()
        self.screen.turn("inner", 1)
        self.assertTrue(self.same(before, self.screen.picture()))

    def test_it_opens_on_the_station_the_radio_is_on(self):
        self.tune(15_410_500, "am")
        self.screen.press("gen", "app", "knob")
        self.assertEqual(self.chosen(), ("AIR Akashvani Ext.Sce", 15_410_000))  # and saves the one it's on
        self.screen.press("knob")
        self.assertEqual(self.chosen()[1], 15_410_000)

    def hold_app(self, hz):
        self.screen.press("gen")
        self.tune(hz, "am")
        self.stations.looks["name"][str(hz)] = here = {"name": "AIR Akashvani", "kind": "broadcast", "detail": "", "hz": hz}
        self.screen.tell("Stations", "here", **here)
        self.screen.hold("app")

    def test_opened_for_the_station_you_are_on_no_filter_hides_it(self):
        self.screen.press("f2")
        self.assertEqual(self.kept()["global_part"], "mw")
        self.hold_app(1_071_000)  # there it is
        self.assertEqual(self.questions("global")[-1]["part"], "mw")
        self.assertEqual(self.chosen(), ("AIR Akashvani Ext.Sce", 1_071_000))
        self.hold_app(15_410_000)
        self.assertEqual(self.questions("global")[-1]["part"], "all")
        self.assertEqual(self.chosen(), ("AIR Akashvani Ext.Sce", 15_410_000))

    def test_when_the_chosen_one_goes_off_air_the_next_is_chosen(self):
        self.choose("Delhi Radio")
        self.world.stations = [s for s in self.world.stations if s["name"] != "Delhi Radio"]
        self.stations.news("global")
        self.screen.rest()
        self.assertEqual(self.chosen()[0], "funklust")
        self.world.stations = []
        self.stations.news("global")
        self.screen.rest()
        self.assertIsNone(self.chosen())
        self.screen.press("knob")
        self.asked()

    def test_the_chosen_one_stays_when_others_come(self):
        self.choose("Delhi Radio")
        self.world.stations = [{**self.world.stations[0], "name": f"A {i}", "id": f"A {i}"} for i in range(9)] \
            + self.world.stations
        self.stations.news("global")
        self.screen.rest()
        self.assertEqual(self.chosen()[0], "Delhi Radio")

    def test_thousands_of_rows_cost_no_more_than_a_few(self):
        self.screen.press("f4")  # with those that aren't on air now, to have some of every kind

        def work(many):
            self.world.many = many
            self.stations.news("global")
            self.screen.rest()
            while self.questions("global"):  # the next part of it
                self.screen.rest()
            self.screen.turn("outer", 9999)
            self.assertEqual(self.chosen()[0], f"Zed {many - 1:04}")
            begin = self.screen.worked()
            for i in range(40):  # small steps: little is drawn, so a look at every row would show
                self.screen.turn("outer", 1 if i % 2 else -1)
                self.screen.turn("inner", 1)
            return self.screen.worked() - begin

        few = work(30)
        self.assertLess(work(3000), 1.5 * few)

    def test_a_name_that_is_cut_stands_whole_in_the_status_line(self):
        station = self.world.stations[0]
        status = (0, 380, 500, 400)
        pictures = []
        for name in ("Radio Somewhere", "Radio Somewhere Else", "The Voice of the Islands and the Highlands",
                     "The Voice of the Islands and the Lowlands"):
            self.world.stations = [{**station, "name": name}]
            self.stations.news("global")
            self.screen.rest()
            pictures.append(self.screen.picture())
        self.assertTrue(self.same(*pictures[:2], status))  # both fit in their row
        self.assertFalse(self.same(*pictures[1:3], status))
        self.assertFalse(self.same(*pictures[2:], status))

    def test_a_long_list_comes_in_parts(self):
        self.world.many = 600
        self.stations.news("global")
        self.screen.rest()
        self.assertEqual([q["from"] for q in self.questions("global")], [0, 200, 400, 600])
        self.screen.turn("outer", 2000)
        self.assertEqual(self.chosen()[0], "Zed 0599")
        self.stations.news("global")
        self.screen.rest()
        self.assertEqual([q["from"] for q in self.questions("global")][-4:], [0, 200, 400, 600])
        self.assertEqual(self.chosen()[0], "Zed 0599")

    def test_turning_quickly_goes_further(self):
        self.world.many = 600
        self.stations.news("global")
        self.screen.rest()
        for _ in range(10):
            self.screen.turn("outer", 1)
            self.screen.passes(300)
        slowly = self.chosen()[0]
        self.assertEqual(slowly, "Delhi Radio")
        for _ in range(30):
            self.screen.turn("outer", 1)
            self.screen.passes(10)
        self.assertGreater(self.chosen()[0], "Zed 0100")

    def test_a_shorter_list_right_before_a_press(self):
        self.world.many = 300
        self.stations.news("global")
        self.screen.rest()
        self.screen.turn("outer", 2000)
        self.screen.asks()
        self.world.many = 0
        self.screen.at_once("Stations", "here", self.stations.looks["here"], "turn outer 1", "press knob", "turn inner 1")
        self.stations.news("global")
        self.screen.turn("outer", 1)
        self.screen.press("knob")
        self.assertLessEqual({hz["hz"] for _, a, hz in self.screen.asks() if a == "tune"}, {9_299_000, 3_965_000})

    def test_a_stations_frequencies_follow_the_filter(self):
        self.choose("Shannon Volmet")
        self.screen.press("knob")
        self.world.asked.clear()
        self.screen.press("f2")
        self.assertEqual(self.questions("station")[-1], {"id": "Shannon Volmet/IRL", "on": "now", "part": "mw"})
        self.assertIsNone(self.chosen())
        self.screen.press("f2", "f4")
        self.assertEqual(self.questions("station")[-1], {"id": "Shannon Volmet/IRL", "on": "any", "part": "sw"})

    def test_a_stations_frequencies_are_asked_again_on_the_minute(self):
        self.choose("Shannon Volmet")
        self.screen.press("knob")
        self.world.asked.clear()
        self.screen.passes(18_000)
        self.assertEqual(self.questions("station"), [])  # the clock was at 41 seconds
        self.screen.passes(4000)
        self.assertEqual(len(self.questions("station")), 1)
        self.screen.passes(50_000)
        self.assertEqual(self.questions("station"), [])

    def test_a_memory_has_a_name_that_settings_takes(self):
        self.world.stations[0]["name"] = "é" * 40
        self.world.stations[0]["freqs"] = self.world.stations[0]["freqs"][:1]
        self.stations.news("global")
        self.screen.rest()
        self.screen.press("f5")
        self.asked(("listen", "memory_add", {"hz": 2_680_000, "mode": "cw", "name": "é" * 31}))


class Countries(Broadcasts):
    first = "Countries"

    def open(self, name):
        names = [c["name"] for c in self.world.look("countries", {"on_air": True})["countries"]]
        self.screen.turn("outer", -100)
        for _ in range(names.index(name)):
            self.screen.turn("outer", 1)
        self.world.asked.clear()
        self.screen.press("f3")

    def test_open_and_back(self):
        self.open("India")
        self.assertEqual(self.questions("global")[-1]["country"], "IND")
        self.assertEqual(self.chosen()[0], "AIR Akashvani Ext.Sce")
        self.choose("Kolkata Radio")
        self.screen.press("knob")
        self.assertEqual(self.chosen()[0], "Kolkata Radio")
        self.screen.press("f1")
        self.assertEqual(self.chosen()[0], "Kolkata Radio")
        self.screen.press("f1")
        self.assertIsNone(self.chosen())
        self.asked()
        self.screen.press("knob")
        self.assertEqual(self.questions("global")[-1]["country"], "IND")  # it returned to the same country
        self.assertEqual(self.chosen()[0], "Kolkata Radio")

    def test_memory_needs_a_station(self):
        self.screen.press("f5")
        self.asked()

    def test_the_filter_is_the_one_of_global(self):
        self.screen.press("f2")
        self.assertEqual(self.kept()["global_part"], "mw")
        self.assertEqual(self.questions("countries")[-1], {"part": "mw", "on_air": True})


class Special(Broadcasts):
    first = "Special"

    def test_scheduled(self):
        first = self.world.known["special"][0]
        self.assertEqual(self.chosen()[0], first["name"])
        self.screen.press("f3")
        self.assertEqual(self.questions("station")[-1], {"id": first["id"], "on": "any"})
        self.screen.press("f1")
        self.screen.press("f2")
        self.asked()

    def test_back_and_then_the_other_view(self):
        self.screen.press("f3", "f1", "f4")
        self.assertEqual(self.questions("special")[-1], {"view": "kinds"})

    def test_the_other_view_keeps_the_station(self):
        self.choose("The Squeaky Wheel")
        self.screen.press("f4")
        self.assertTrue(self.kept()["by_kind"])
        self.assertIsNone(self.chosen())  # the kinds
        self.screen.press("f3")
        self.assertEqual(self.questions("special")[-1], {"view": "kinds", "kind": "marker"})
        self.assertEqual(self.chosen()[0], "The Squeaky Wheel")
        self.screen.press("f4")
        self.assertEqual(self.chosen()[0], "The Squeaky Wheel")

    def test_a_long_sentence_moves_along(self):
        self.world.known["special"][0]["text"] = "One " * 60
        self.world.known["special"][1]["text"] = "Short."
        self.stations.news("special")
        self.screen.rest()
        line = (0, 400, 800, 424)
        begin = self.screen.picture()
        self.screen.passes(2000)
        self.assertTrue(self.same(begin, self.screen.picture(), line))
        self.screen.passes(3000)
        self.assertFalse(self.same(begin, self.screen.picture(), line))
        self.screen.turn("outer", 1)
        begin = self.screen.picture()
        self.screen.passes(5000)
        self.assertTrue(self.same(begin, self.screen.picture(), line))


class Aircraft(Broadcasts):
    first = "Aircraft"

    def test_areas(self):
        for area in ("africa", "americas", "asia", "airlines", "all", "europe"):
            self.screen.press("f2")
            self.assertEqual(self.kept()["area"], area)
            self.assertEqual(self.questions("aircraft"), [{"area": area}])

    def test_a_frequency_without_a_station_has_the_familys_name(self):
        self.assertEqual(self.chosen(), ("Shannon HFDL (ID7)", 2_998_000))
        self.screen.turn("outer", 2)
        self.assertEqual(self.chosen(), ("Volmet Europe", 5_640_000))
        self.screen.press("knob")
        self.asked(("listen", "tune", {"hz": 5_640_000, "mode": "usb"}))

    def test_no_word_about_scan_until_there_is_a_scanner(self):
        before = self.screen.picture()
        self.screen.press("f4")
        if self.shown()["app"] != "scanner":
            self.assertTrue(self.same(before, self.screen.picture()))


class WithScanner(Broadcasts):
    program, first = PARTS, "Aircraft"

    def test_scan_opens_it_on_the_aircraft(self):
        self.screen.press("f4")
        self.assertEqual(self.shown()["app"], "scanner")


class Search(Broadcasts):
    first = "Search"

    def look_for(self, words):
        self.screen.type(words)
        self.screen.press("enter")

    def test_the_keyboard_opens_at_once(self):
        self.look_for("akashvani")
        self.assertEqual(self.questions("find")[-1]["text"], "akashvani")
        self.assertEqual(self.chosen()[0], "AIR Akashvani Ext.Sce")  # the first one that was found
        self.screen.turn("outer", -1)
        self.assertIsNone(self.chosen())
        self.screen.press("f3")
        self.screen.type(" zz")
        self.screen.press("enter")
        self.assertEqual(self.questions("find")[-2]["text"], "akashvani zz")
        self.assertIsNone(self.chosen())

    def test_other_words_after_a_look_at_a_station(self):
        self.look_for("shannon volmet")
        self.screen.press("f3")  # its frequencies
        self.assertEqual(len(self.questions("station")), 1)
        self.screen.press("f1")
        self.screen.turn("outer", -9)
        self.screen.press("f3")
        self.screen.type(" x")
        self.screen.press("enter")
        self.assertIn("shannon volmet x", [q["text"] for q in self.questions("find")])

    def test_given_up(self):
        self.screen.press("app")
        self.assertIsNone(self.chosen())
        self.asked()
        self.screen.turn("outer", 3)
        self.screen.press("f3", "app")
        self.assertEqual(self.questions("find"), [])

    def test_filter(self):
        self.look_for("a")
        self.screen.press("f2")
        self.assertEqual((self.questions("find")[-1]["from"], self.chosen()[1] > 80_000_000), (87_500_000, True))
        self.screen.press("f2")
        question = self.questions("find")[-1]
        self.assertEqual((question["from"], question["to"]), (525_000, 1_705_000))
        self.screen.press("f2")
        question = self.questions("find")[-1]
        self.assertEqual((question["from"], question["to"]), (1_705_001, 30_000_000))
        self.assertEqual([a for a in self.screen.asks() if a[1] == "keep"], [])  # it goes with the words

    def test_none_on_air_now(self):
        self.look_for("ballsmacker")
        self.assertEqual([(q["on"], q["max"]) for q in self.questions("find")], [("now", 200), ("any", 0)])
        self.screen.press("f4")
        self.assertEqual(self.questions("find")[-1]["on"], "any")
        self.screen.turn("outer", 1)
        self.assertEqual(self.chosen()[0], "Ballsmacker Radio")

    def test_typing_in_any_list_goes_to_search(self):
        self.screen.press("app")
        for step in range(5):
            self.screen.press("f1")
            with self.subTest(step):
                self.world.asked.clear()
                self.screen.type("buz")
                self.assertEqual(self.questions("find"), [])
                self.screen.type("zerr")
                self.screen.press("erase")
                self.screen.passes(300)
                self.assertEqual({q["text"] for q in self.questions("find")}, {"buzzer"})
                self.screen.press("enter")
                self.assertEqual(self.chosen()[0], "The Buzzer")
                self.screen.turn("outer", -1)
                self.screen.press(*["erase"] * 7)
                self.screen.passes(300)
                for _ in range(step + 1):
                    self.screen.press("f1")

    def test_the_words_go_when_the_app_closes(self):
        self.look_for("akashvani")
        self.screen.press("gen", "app", "knob")
        self.assertIsNone(self.chosen())
        self.screen.press("knob")  # the box: the keyboard opens
        self.look_for("buzzer")
        self.assertEqual(self.questions("find")[-1]["text"], "buzzer")

    def test_it_is_asked_again_on_the_minute(self):
        self.look_for("akashvani")
        self.world.asked.clear()
        self.screen.passes(22_000)
        self.assertEqual(len(self.questions("find")), 1)
        self.assertEqual(self.chosen()[0], "AIR Akashvani Ext.Sce")

    def test_an_older_answer_does_not_come_back(self):
        self.look_for("akashvani")
        self.screen.turn("outer", -5)
        self.screen.press(*["erase"] * 9)
        self.screen.type("buzzer")
        self.screen.passes(300)
        self.screen.turn("outer", 1)
        self.assertEqual(self.chosen()[0], "The Buzzer")


if __name__ == "__main__":
    unittest.main(verbosity=2)
