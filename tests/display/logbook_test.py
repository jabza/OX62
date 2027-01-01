#!/usr/bin/env python3
"""The Logbook: its lists and maps, the forms, the sites, recordings and pictures. logbook_test.py DISPLAY PARTS
[TEST]..."""

import unittest

import logbook_world as world
from pretend import ox62, wait_for
from screen_test import PARTS, Test  # noqa: F401

NOW = world.NOW


class Logbook(Test):
    options = {"settings": {"display.last_app": "logbook"}}
    page = None  # what List showed the last time

    def setUp(self):
        super().setUp()
        world.join(self.screen)
        self.logbook = self.screen.services["Logbook"]
        self.kept = self.screen.services["Settings"].kept
        if self.page:
            self.kept["display.logbook"] = {"page": self.page}
        self.open()

    def open(self):
        self.screen.press("app", "knob")
        self.assertEqual(self.shown()["app"], "logbook")
        self.screen.asks()

    def says(self, words=""):
        """What a service answers directly comes a moment after the screen rests."""
        def said():
            try:
                self.screen.says(words)
            except RuntimeError:
                self.screen.rest()
                return False
            return True
        wait_for(said, f"It never said: {words}", 5)
        self.screen.rest()  # the list behind it asks again

    def asked_of(self, *actions):
        """The requests that are one of these, without what it has Settings remember."""
        return [(action, args) for _, action, args in self.screen.asks() if action in actions]

    def saved(self, action="contact_add"):
        wait_for(lambda: any(a == action for _, a, _ in self.screen.asked), f"It never asked for {action}", 5)
        self.screen.rest()
        ((_, args),) = self.asked_of(action)
        return args

    def remembered(self, name):
        return self.kept.get("display.logbook", {}).get(name)

    def question(self, what):
        """The newest one of this kind that Logbook was asked."""
        return [args for asked, args in self.logbook.questions if asked == what][-1]

    def type_in(self, text, key="f3"):
        """Into the row that is chosen, on a real keyboard."""
        self.screen.keyboard(True)
        self.screen.press(key)
        for _ in range(65):
            self.screen.do("press erase")
        if text:
            self.screen.type(text)
        self.screen.press("enter")
        self.screen.keyboard(False)

    def go(self, rows):
        """Slowly, as a list that is turned quickly takes longer steps."""
        for _ in range(abs(rows)):
            self.screen.turn("outer", 1 if rows > 0 else -1)
            self.screen.passes(300)

    def setting(self, name, value):
        settings = self.screen.services["Settings"]
        settings.looks["settings"][name] = value
        settings.tell("settings", settings.looks["settings"])
        self.screen.rest()

    def again(self):
        """The radio is switched off and on."""
        self.screen.display.terminate()
        self.screen.display.wait(20)
        self.screen.start_display()
        self.open()

    # The rows of the form, by how many clicks they are from the callsign
    ROWS = {"sent": 1, "received": 2, "name": 3, "place": 4, "grid": 5, "theirs": 6, "yours": 7, "note": 8,
            "frequency": 9, "mode": 10, "power": 11, "my_call": 12, "my_grid": 13, "date": 14, "time": 15}

    def row(self, name, from_=None):
        self.screen.turn("outer", self.ROWS[name] - self.ROWS.get(from_, 0))


class Lists(Logbook):
    def test_list_steps_through_the_four_pages(self):
        for page in ("heard", "recordings", "pictures", "contacts"):
            self.screen.press("f1")
            self.assertEqual(self.remembered("page"), page)

    def test_it_comes_back_to_the_page_you_were_on(self):
        self.screen.press("f1")
        self.again()
        self.screen.press("f4")
        self.says("Delete Radio Habana Cuba from Heard? | 31 December 00:12 UTC, 11.760 MHz AM. | "
                  "You can't bring it back.")

    def test_show_and_zoom_are_kept_for_each_apart(self):
        self.screen.press("f2", "f5", "f1")
        self.assertEqual((self.remembered("contacts_show"), self.remembered("contacts_zoom")), ("map", 8000))
        self.assertIsNone(self.remembered("heard_show"))
        self.screen.press("f2", "f4")
        self.assertEqual((self.remembered("heard_show"), self.remembered("heard_time")), ("map", 168))
        self.assertEqual(self.question("heard_map"), {"since": (NOW // 60) * 60 - 7 * world.DAY})

    def test_no_direction_to_your_own_square(self):
        everywhere, (lat, lon) = self.logbook.look_contacts_map, world.HERE
        self.screen.press("f2")
        there = []
        for a_bit in (0.001, -0.001):
            place = {"km": 0, "lat": lat + a_bit, "lon": lon}
            self.logbook.look_contacts_map = lambda **args: [{**everywhere(**args)[0], **place}]
            self.screen.press("gen", "app", "knob")
            there.append(self.screen.picture())
        self.assertTrue(self.same(*there, (450, 170, 790, 380)))

    def test_a_contact_is_deleted_from_inside_and_it_asks_first(self):
        self.screen.press("f3", "f5")
        self.says("Delete the contact with DL0CALL? | 31 December 00:11 UTC, 14.285 MHz USB. | "
                  "You can't bring it back.")
        self.screen.press("f2", "f3", "f4", "f1")
        self.assertEqual(self.asked_of("contact_delete"), [])
        self.screen.press("f5", "f5")
        self.assertEqual(self.asked_of("contact_delete"), [("contact_delete", {"id": 248})])
        self.says("")
        # The list again, on the one that was below it.
        self.screen.press("f3", "f5")
        self.says("Delete the contact with JA0CALL? | 30 December 23:52 UTC, 14.031 MHz CW. | "
                  "It stays on LoTW. You can't bring it back here.")

    def test_a_contact_that_cant_be_deleted_stays_open(self):
        self.logbook.refuses["contact_delete"] = "The card is full."
        self.screen.press("f3", "f5", "f5")
        self.says("The card is full.")
        self.screen.press("f2")
        self.says("Nothing has changed.")

    def test_two_presses_of_delete_in_heard_delete_nothing(self):
        self.screen.press("f1")
        self.screen.turn("outer", 1)
        self.screen.press("f4")
        self.says("Delete JA0CALL from Heard? | 14.074 MHz FT8, heard 6 times. | It comes back if it's heard again.")
        self.screen.press("f4")
        self.assertEqual(self.asked_of("heard_delete", "heard_clear"), [])
        self.screen.press("f5")
        self.assertEqual(self.asked_of("heard_delete", "heard_clear"), [("heard_delete", {"id": 1203})])

    def test_the_inner_ring_chooses_the_band(self):
        self.screen.turn("inner", 1)
        self.assertEqual(self.question("contacts")["band"], "80m")
        self.screen.turn("inner", 100)
        self.assertEqual(self.question("contacts")["band"], "10m")
        self.screen.turn("inner", -100)
        self.assertNotIn("band", self.question("contacts"))

    def test_added_by_you_comes_before_the_bands_in_heard(self):
        self.screen.press("f1")
        self.screen.turn("inner", 1)
        self.assertEqual(self.question("heard")["source"], "you")
        self.screen.turn("outer", 1)
        self.screen.press("f4")
        self.says("Delete DL0CALL from Heard? | 31 December 00:09 UTC, 14.285 MHz USB. | You can't bring it back.")
        self.screen.press("f1")
        self.screen.turn("inner", 1)
        self.assertEqual((self.question("heard").get("source"), self.question("heard")["band"]), (None, "80m"))

    def test_a_long_list_comes_in_parts(self):
        for _ in range(40):
            self.go(5)
        self.assertGreater(self.question("contacts")["offset"], 100)
        # The second is the one that has come in place of the first.
        for _ in range(2):
            chosen = self.logbook.contacts[200]
            self.screen.press("f3", "f5", "f5")
            self.assertEqual(self.asked_of("contact_delete"), [("contact_delete", {"id": chosen["id"]})])
            wait_for(lambda: chosen not in self.logbook.contacts, "It wasn't deleted", 5)
            self.screen.rest()

    def test_the_chosen_one_stays_chosen_when_others_come(self):
        self.screen.turn("outer", 2)
        for i in range(3):
            self.logbook.contacts.insert(0, world.contact(900 + i, "OK0CALL", NOW - 60 + i, 14_200_000, "20m", "USB",
                                                          "59", "59"))
        self.logbook.news("contacts")
        self.screen.rest()
        self.screen.press("f3")
        self.assertEqual(self.question("contact"), {"id": 246})

    def test_the_chosen_one_is_also_chosen_on_the_map_and_back(self):
        self.go(6)
        self.screen.press("f2", "f3")
        self.assertEqual(self.question("contact"), {"id": 242})
        self.screen.press("f5")
        self.says("Delete the contact with W0CALL? | 9 November 2025, 15:20 UTC, 28.400 MHz USB. | "
                  "It stays on LoTW. You can't bring it back here.")
        self.logbook.questions.clear()
        self.screen.press("f1", "f1", "f2", "f3")
        self.assertEqual(self.question("contact"), {"id": 242})

    def test_on_the_map_the_station_stays_chosen_when_there_is_another_contact_with_it(self):
        self.go(6)
        self.screen.press("f2")
        self.logbook.contacts.insert(0, world.contact(900, "W0CALL", NOW - 60, 14_200_000, "20m", "USB", "59", "59"))
        self.logbook.news("contacts", "contacts_map")
        self.screen.rest()
        self.screen.press("f3")
        self.assertEqual(self.question("contact"), {"id": 900})

    def test_on_the_map_the_ring_goes_from_west_to_east(self):
        self.screen.press("f2")
        self.screen.turn("outer", -100)
        seen = []
        for _ in range(5):
            self.screen.press("knob")
            seen.append(self.question("contact")["id"])
            self.screen.press("f1")
            self.screen.turn("outer", 1)
        # From the other side of the world, eastwards to yours.
        lon = [next(world.station(c["call"])["lon"] for c in self.logbook.contacts if c["id"] == id_) for id_ in seen]
        self.assertEqual(lon, sorted(lon, key=lambda one: (one + 0.12 + 180) % 360))
        self.assertEqual(len(set(seen)), 5)

    def many_on_the_map(self, number):
        self.logbook.looks["contacts_map"] = [
            {**world.station("DL0CALL"), "id": 1000 + i, "call": f"Q{i % 10}{i:03d}", "lat": i * 37 % 131 - 60 + i / 999,
             "lon": i * 83 % 359 - 179, "placed": "country" if i % 4 == 0 else "grid", "confirmed": i % 3 == 0}
            for i in range(number)]
        self.logbook.news("contacts_map")
        self.screen.rest()

    def test_only_what_changes_on_the_map_is_drawn_and_it_looks_the_same(self):
        # A click draws only a few pieces of the map again. Zooming draws all of it.
        self.screen.press("f2")
        for zoom in range(3):
            with self.subTest(zoom=zoom):
                self.many_on_the_map(500)
                self.screen.turn("outer", -1000)
                self.screen.turn("outer", 180)
                for clicks in 1, 1, -1, 40, 2, -90, 1, 1:
                    before = self.screen.picture()
                    self.screen.turn("outer", clicks)
                there = self.screen.picture()
                self.assertFalse(self.same(before, there, (16, 173, 446, 385)))
                self.screen.press("f5", "f5", "f5")
                self.assertTrue(self.same(there, self.screen.picture(), (16, 173, 446, 385)))
            self.screen.press("f5")

    def test_a_click_is_as_quick_with_a_thousand_stations_on_the_map(self):
        self.screen.press("f2")

        def work(number):  # the least of three, as other programs get in the way
            self.many_on_the_map(number)
            took = []
            for _ in range(3):
                begin = self.screen.worked()
                for i in range(30):
                    self.screen.turn("outer", 1 if i % 6 < 3 else -1)
                took.append(self.screen.worked() - begin)
            return min(took)

        # Twice as long when all of them are drawn again, a quarter longer when only a few are.
        self.assertLess(work(1000), 1.6 * work(10))

    def test_without_a_place_the_map_says_so(self):
        self.screen.press("f2")
        there = self.screen.picture()
        self.screen.tell("Stations", "place", {"grid": "", "lat": None, "lon": None})
        self.assertFalse(self.same(there, self.screen.picture(), (20, 175, 440, 380)))

    def test_nothing_here(self):
        self.logbook.contacts, self.logbook.heard = [], []
        self.logbook.news("contacts", "heard")
        self.screen.rest()
        self.screen.press("f3")
        self.says("There are no contacts here yet.")
        self.screen.press("f1")
        for key, words in (("f3", "There are no stations here yet."), ("f4", "There's nothing here to delete.")):
            self.screen.press(key)
            self.says(words)
        self.screen.press("knob", "f2", "knob", "f2")
        self.assertEqual(self.asked_of("contact_delete", "heard_delete", "tune"), [])

    def words_in_the_middle(self):
        """Where the lines in an empty list begin and end: [(left, right), ...]."""
        picture = self.screen.picture().crop((30, 180, 770, 380)).convert("L").point(lambda light: 255 * (light > 60))
        rows = [picture.crop((0, y, picture.width, y + 1)).getbbox() for y in range(picture.height)]
        lines = []
        for before, row in zip([None, *rows], rows):
            if row and not before:
                lines.append([row[0], row[2]])
            elif row:
                lines[-1] = [min(lines[-1][0], row[0]), max(lines[-1][1], row[2])]
        return lines

    def test_an_empty_list_only_speaks_of_what_there_is(self):
        """The map has no New, and Digital modes isn't built."""
        self.logbook.contacts, self.logbook.heard = [], []
        self.logbook.news("contacts", "heard")
        self.screen.rest()
        for _ in ("contacts", "heard"):
            what, help = self.words_in_the_middle()
            self.assertLess(help[1] - help[0], what[1] - what[0], "more than: New adds one.")
            self.screen.press("f2")
            self.assertEqual(len(self.words_in_the_middle()), 1)
            self.screen.press("f2", "f1")

    def test_without_a_callsign_it_opens_on_heard(self):
        self.setting("me.call", "")
        self.again()
        self.screen.press("f4")
        self.says("Delete Radio Habana Cuba from Heard? | 31 December 00:12 UTC, 11.760 MHz AM. | "
                  "You can't bring it back.")


class NewContact(Logbook):
    def setUp(self):
        super().setUp()
        self.screen.press("f5")

    def test_what_it_fills_in_by_itself(self):
        self.type_in("dl0call")
        self.screen.press("f2")
        self.assertEqual(self.saved(), {
            "call": "DL0CALL", "rst_sent": "59", "rst_rcvd": "59", "name": "Anna", "qth": "Berlin",
            "gridsquare": "JO62", "my_reference": "G/AB-123", "hz": 14_100_000, "mode": "USB", "tx_pwr": "5",
            "station_callsign": "N0CALL", "my_gridsquare": "IO91WM", "qso_date": "20261231", "time_on": "001441",
            "at_off": NOW, "filled": ["name", "qth", "gridsquare"]})
        self.says("Saved to Contacts.")
        # The list opens on it.
        self.screen.press("f3", "f5")
        self.says("Delete the contact with DL0CALL? | 31 December 00:14 UTC, 14.100 MHz USB. | "
                  "You can't bring it back.")

    def test_the_power_is_what_it_really_sends_with(self):
        self.setting("transmit.watts", 8)
        for plugged_in, watts in ((False, "5"), (True, "8")):  # the battery gives no more
            self.screen.tell("Radio", "power", plugged_in=plugged_in)
            self.type_in("dl0call")
            self.screen.press("f2")
            self.assertEqual(self.saved()["tx_pwr"], watts)
            self.screen.press("f5")

    def test_it_says_where_it_goes(self):
        self.setting("logbook.lotw.on", True)
        self.setting("logbook.qrz.on", True)
        self.type_in("dl0call")
        self.screen.press("f2")
        self.says("Saved. It goes to LoTW and QRZ in an hour.")
        self.setting("logbook.auto_sync", False)
        self.screen.press("f5")
        self.type_in("dl0call")
        self.screen.press("f2")
        self.says("Saved. It goes to LoTW and QRZ with Sync now.")

    def test_without_a_callsign_nothing_is_saved(self):
        self.screen.press("f2")
        self.says("Add their callsign first.")
        self.assertEqual(self.asked_of("contact_add"), [])

    def test_what_isnt_a_callsign_isnt_taken(self):
        self.screen.keyboard(True)
        self.screen.press("f3")
        self.screen.type("abc")
        self.screen.press("enter")
        self.says("That isn't a callsign.")
        self.screen.type("/")
        self.screen.press("enter")
        self.assertEqual(self.shown()["screen"], "keyboard")

    def test_two_presses_save_it_once(self):
        self.type_in("dl0call")
        self.screen.do("press f2")
        self.screen.do("press f2")
        self.saved()

    def test_the_radio_is_followed_until_theres_a_callsign(self):
        self.screen.tell("Radio", "state", hz=7_030_000, mode="cw", send_hz=7_031_000)
        self.type_in("ok0call")
        self.screen.tell("Radio", "state", hz=21_200_000, mode="usb", send_hz=21_200_000)
        self.screen.passes(120_000)
        self.screen.press("f2")
        given = self.saved()
        self.assertEqual((given["hz"], given["mode"], given["rst_sent"], given["time_on"], given["at_off"]),
                         (7_031_000, "CW", "599", "001441", NOW + 120))

    def test_a_name_from_hamqth(self):
        self.type_in("1q7new")
        self.screen.turn("outer", 1)
        self.screen.press("f2")
        given = self.saved()
        self.assertEqual((given["name"], given["qth"], given["gridsquare"]), ("Berta", "Hamburg", "JO43"))

    def test_another_callsign_takes_the_name_away_again(self):
        self.type_in("dl0call")
        self.type_in("1q0abc")
        self.screen.press("f2")
        given = self.saved()
        self.assertFalse({"name", "qth", "filled"} & set(given))

    def test_what_somebody_typed_isnt_called_filled_in(self):
        self.type_in("dl0call")
        self.row("name")
        self.type_in("Anna Maria")
        self.screen.press("f2")
        given = self.saved()
        self.assertEqual((given["name"], given["filled"]), ("Anna Maria", ["qth", "gridsquare"]))

    def test_your_own_that_somebody_emptied_is_said(self):
        self.type_in("dl0call")
        for row in "yours", "my_call", "my_grid":
            self.row(row)
            self.type_in("")
            self.screen.turn("outer", -self.ROWS[row])
        self.screen.press("f2")
        given = self.saved()
        self.assertEqual((given["my_reference"], given["station_callsign"], given["my_gridsquare"]), ("", "", ""))

    def test_somebody_away_from_home_gets_only_the_name(self):
        self.type_in("dl0call/p")
        self.screen.press("f2")
        given = self.saved()
        self.assertEqual((given.get("name"), given.get("qth"), given.get("gridsquare")), ("Anna", None, None))
        self.assertEqual(given["filled"], ["name"])

    def test_the_ring_brings_the_last_ones_heard(self):
        self.screen.turn("inner", 1)
        self.screen.press("f2")
        given = self.saved()
        self.assertEqual((given["call"], given["gridsquare"]), ("JA0CALL", "PM95"))

    def test_a_refusal_keeps_the_form_and_goes_to_the_row(self):
        self.type_in("dl0call")
        self.logbook.refuses["contact_add"] = "That time is still to come."
        self.screen.press("f2")
        self.says("That time is still to come.")
        self.screen.press("f3")
        self.assertEqual(self.shown()["screen"], "number_pad")
        self.screen.press("f1")
        self.logbook.refuses.clear()
        self.screen.asks()
        self.screen.press("f2")
        self.saved()

    def test_every_ring(self):
        self.type_in("dl0call")
        for row, clicks in {"sent": -1, "received": 2, "mode": 1, "power": -3, "frequency": 1}.items():
            self.row(row)
            self.screen.turn("inner", clicks)
            self.screen.turn("outer", -self.ROWS[row])
        self.screen.press("f2")
        given = self.saved()
        # 59 is the last but two: one more than the strongest one there is stays there.
        self.assertEqual((given["rst_sent"], given["rst_rcvd"], given["tx_pwr"], given["mode"], given["band"]),
                         ("58", "59+20", "3.5", "LSB", "17m"))
        self.assertNotIn("hz", given)

    def test_what_a_paper_log_says(self):
        self.type_in("dl0call")
        for typed, given in (("14", {"band": "20m"}), ("7", {"band": "40m"}), ("14.0", {"hz": 14_000_000}),
                             ("7123", {"hz": 7_123_000}), ("1296", {"hz": 1_296_000_000}), ("70.2", {"hz": 70_200_000})):
            with self.subTest(typed):
                self.row("frequency")
                self.type_in(typed)
                self.screen.turn("outer", -self.ROWS["frequency"])
                draft = self.remembered("contact")["given"]
                self.assertEqual({key: draft[key] for key in ("band", "hz") if key in draft}, given)

    def test_back_asks_about_what_isnt_saved(self):
        self.type_in("dl0call")
        self.screen.press("f1")
        self.says("Save the contact with DL0CALL?")
        self.screen.press("f1")  # Cancel
        self.assertEqual(self.shown()["screen"], "logbook")
        self.screen.press("f1", "f5")
        self.saved()
        self.screen.press("f5")
        self.type_in("dl0call")
        self.screen.press("f1", "f4")
        self.assertEqual(self.asked_of("contact_add"), [])
        self.screen.press("f5", "f2")
        self.says("Add their callsign first.")

    def test_what_the_radio_filled_in_is_nothing_to_ask_about(self):
        self.screen.press("f1")
        self.says("")

    def test_leaving_any_other_way_keeps_it(self):
        self.type_in("dl0call")
        self.row("note")
        self.type_in("From a hill")
        for leave in (lambda: self.screen.press("gen"), lambda: None):
            leave()
            self.again()
            self.screen.press("f5")
            draft = self.remembered("contact")
            self.assertEqual((draft["call"], draft["given"]["notes"]), ("DL0CALL", "From a hill"))
        self.screen.press("f2")
        self.assertEqual(self.saved()["notes"], "From a hill")
        self.assertIsNone(self.remembered("contact"))

    def test_saved_hours_later_it_has_no_end(self):
        self.type_in("dl0call")
        self.screen.passes(2 * 3_600_000)
        self.screen.turn("outer", 1)  # this only wakes the screen
        self.screen.press("f2")
        given = self.saved()
        self.assertEqual((given["time_on"], given["hz"]), ("001441", 14_100_000))
        self.assertNotIn("at_off", given)

    def test_your_hill_is_forgotten_after_six_hours(self):
        self.screen.press("f1")
        self.logbook.contacts = [c for c in self.logbook.contacts if c["at"] < NOW - 6 * world.HOUR]
        self.logbook.contacts[0]["my_reference"] = "G/AB-123"
        self.screen.press("f5")
        self.type_in("ok0call")
        self.screen.press("f2")
        self.assertEqual(self.saved()["my_reference"], "")

    def test_a_clock_that_nobody_has_set_says_nothing(self):
        self.screen.press("f1")
        self.screen.tell("System", "clock", {"set_by": None, "offset_s": 0, "zone": "Europe/London"})
        self.screen.press("f5")
        self.type_in("dl0call")
        self.screen.press("f2")
        given = self.saved()
        self.assertFalse({"qso_date", "time_on", "at_off"} & set(given))
        self.says("Add the time first.")

    def test_without_your_callsign_the_form_says_so(self):
        before = self.screen.picture()
        self.setting("me.call", "")
        self.assertFalse(self.same(before, self.screen.picture(), (20, 402, 700, 420)))


class WhileTalking(Logbook):
    """Holding APP on a voice frequency of a ham band."""

    def setUp(self):
        super().setUp()
        self.screen.press("gen")
        self.screen.hold("app")

    def test_only_the_callsign_is_left_to_type(self):
        self.assertEqual((self.shown()["app"], self.shown()["screen"]), ("logbook", "keyboard"))
        self.screen.keyboard(True)
        self.screen.type("dl0call")
        self.screen.press("enter", "f2")
        given = self.saved()
        self.assertEqual((given["call"], given["hz"], given["mode"], given["rst_sent"], given["time_on"]),
                         ("DL0CALL", 14_100_000, "USB", "59", "001441"))
        self.says("Saved to Contacts.")
        self.assertEqual(self.shown()["screen"], "main")

    def test_cancel_and_back_leave_nothing(self):
        self.screen.press("f1")
        self.assertEqual(self.shown()["screen"], "logbook")
        self.screen.press("f1")
        self.assertEqual(self.shown()["screen"], "main")
        self.assertEqual(self.asked_of("contact_add"), [])

    def test_it_goes_on_with_the_one_not_saved_yet(self):
        self.screen.keyboard(True)
        self.screen.type("dl0call")
        self.screen.press("enter", "gen")
        self.assertEqual(self.shown()["screen"], "main")
        for _ in range(2):  # and again inside it
            self.screen.hold("app")
            self.assertEqual(self.shown()["screen"], "logbook")
        self.screen.press("f2")
        self.assertEqual(self.saved()["call"], "DL0CALL")
        self.assertEqual(self.shown()["screen"], "main")

    def test_the_first_time_after_a_start(self):
        self.again()
        self.screen.press("gen")
        self.screen.hold("app")
        self.assertEqual(self.shown()["screen"], "keyboard")


class Earlier(Logbook):
    """Contacts from another day."""

    def setUp(self):
        super().setUp()
        self.screen.press("f5")
        self.type_in("dl0call")

    def test_a_contact_from_2019(self):
        self.row("date")
        self.type_in("20190503")
        self.screen.turn("outer", 1)
        self.type_in("1431")
        self.row("frequency", "time")
        self.screen.turn("inner", 1)
        self.type_in("7")
        self.screen.press("f2")
        given = self.saved()
        self.assertEqual({key: given.get(key) for key in ("qso_date", "time_on", "band", "hz", "mode", "tx_pwr",
                                                          "at_off", "my_reference")},
                         {"qso_date": "20190503", "time_on": "143100", "band": "40m", "hz": None, "mode": None,
                          "tx_pwr": None, "at_off": None, "my_reference": ""})

    def one_from_2019(self):
        self.row("date")
        self.type_in("20190503")
        self.screen.turn("outer", 1)
        self.type_in("1431")
        self.row("frequency", "time")
        self.type_in("7")
        self.screen.turn("outer", 1)
        self.screen.turn("inner", 1)  # SSB, then LSB
        self.screen.turn("inner", 2)
        self.screen.press("f2")
        self.saved()

    def test_the_list_opens_on_it(self):
        self.one_from_2019()
        self.says("Saved to Contacts.")
        self.assertEqual(self.logbook.contacts[-1]["id"], 249)
        self.screen.press("f3")
        self.assertEqual(self.question("contact"), {"id": 249})

    def test_the_list_opens_on_it_on_another_band(self):
        self.screen.press("f1", "f4")
        self.screen.turn("inner", 1)
        band = self.question("contacts")["band"]
        self.assertNotEqual(band, "40m")
        self.screen.press("f5")
        self.type_in("dl0call")
        self.one_from_2019()
        self.says("Saved to Contacts.")
        self.screen.press("f3")
        self.assertEqual(self.question("contact"), {"id": 249})

    def test_the_next_one_goes_on_from_there(self):
        self.one_from_2019()
        self.screen.press("f5")
        self.type_in("ok0call")
        self.screen.press("f2")
        self.assertEqual({k: v for k, v in self.saved().items() if k in ("qso_date", "time_on", "band", "mode")},
                         {"qso_date": "20190503", "band": "40m", "mode": "LSB"})
        self.says("Add the time first.")
        # The ring is on Time now, and its first click brings the last one's.
        self.screen.turn("inner", 1)
        self.screen.turn("inner", 4)
        self.screen.press("f2")
        self.assertEqual(self.saved()["time_on"], "143500")

    def test_it_ends_when_you_leave_or_send(self):
        def leave():
            self.screen.press("gen", "app", "knob")

        def send():
            self.screen.tell("Radio", "state", on_air=True)
            self.screen.tell("Radio", "state", on_air=False)

        self.one_from_2019()
        for end in (send, leave):
            with self.subTest(end.__name__):
                end()
                self.screen.press("f5")
                self.type_in("ok0call")
                draft = self.remembered("contact")["given"]
                self.assertEqual((draft["qso_date"], draft["hz"]), ("20261231", 14_100_000))
                self.screen.press("f1", "f4", "f5")
                self.type_in("ok0call")
                self.one_from_2019()

    def test_back_to_today_everything_is_there_again(self):
        self.row("date")
        self.screen.turn("inner", -1)
        self.assertFalse({"hz", "mode", "tx_pwr", "time_on"} & set(self.remembered_after_the_ring()))
        self.screen.turn("inner", 1)
        given = self.remembered_after_the_ring()
        self.assertEqual((given["hz"], given["mode"], given["time_on"]), (14_100_000, "USB", "001441"))

    def remembered_after_the_ring(self):
        self.screen.turn("outer", 1)
        self.screen.turn("outer", -1)
        return self.remembered("contact")["given"]

    def test_a_time_still_to_come_was_yesterday(self):
        self.row("time")
        self.type_in("2350")
        self.screen.press("f2")
        given = self.saved()
        # Not half an hour ago: what the radio says is still right, and it ends now.
        self.assertEqual((given["qso_date"], given["time_on"], given["hz"], given["at_off"]),
                         ("20261230", "235000", 14_100_000, NOW))

    def test_the_time_takes_the_date_with_it_past_midnight(self):
        self.row("time")
        self.screen.turn("inner", -15)
        self.screen.press("f2")
        given = self.saved()
        self.assertEqual((given["qso_date"], given["time_on"]), ("20261230", "235900"))

    def test_dates_that_cant_be(self):
        self.row("date")
        self.screen.keyboard(True)
        for typed, words in (("20190231", "There's no such date. Type it like 2019-05-03."),
                             ("19291231", "The logbook goes back to 1930."),
                             ("20270101", "That time is still to come."),
                             ("20990101", "That time is still to come.")):  # over 32 bits, as the radio counts
            with self.subTest(typed):
                self.screen.press("f3")
                self.screen.type(typed)
                self.screen.press("enter")
                self.says(words)
                self.screen.press("escape")
                self.screen.passes(20_000)


class PastMidnight(Logbook):
    MIDNIGHT = 1798761600  # the end of 31 December 2026, UTC

    def until(self, time):
        """The time goes on, and somebody turns a knob now and then, or the radio would switch itself off."""
        self.screen.passes((time - self.now) * 1000)
        self.now = time
        self.screen.turn("outer", 1)
        self.screen.turn("outer", -1)

    def test_a_contact_over_midnight(self):
        self.now = NOW
        self.until(self.MIDNIGHT - 120)
        self.screen.press("f5")
        self.type_in("dl0call")
        self.until(self.MIDNIGHT + 180)
        self.screen.press("f2")
        given = self.saved()
        self.assertEqual((given["qso_date"], given["time_on"], given["hz"]), ("20261231", "235800", 14_100_000))
        self.assertAlmostEqual(given["at_off"], self.MIDNIGHT + 180, delta=2)
        # It wasn't an earlier one, so the next is from now.
        self.until(self.MIDNIGHT + 300)
        self.screen.press("f5")
        self.type_in("ok0call")
        self.screen.press("f2")
        given = self.saved()
        self.assertEqual((given["qso_date"], given["time_on"][:4], given["hz"]), ("20270101", "0005", 14_100_000))


class FromActivity(Logbook):
    """What Activity's Log opens, with what is known there."""

    program = PARTS

    def open(self):
        self.screen.asks()

    def test_it_begins_with_what_is_known(self):
        self.screen.type("l")
        self.screen.press("f2")
        given = self.saved()
        self.assertEqual({key: given[key] for key in ("call", "hz", "mode", "reference", "time_on")},
                         {"call": "DL0CALL", "hz": 7_144_000, "mode": "LSB", "reference": "DE-0123",
                          "time_on": "001441"})

    def test_another_one_that_isnt_saved_yet(self):
        self.kept["display.logbook"] = {"contact": {"id": 0, "call": "OK0CALL", "given": {
            "call": "OK0CALL", "hz": 14_100_000, "mode": "USB", "qso_date": "20261231", "time_on": "000100"}}}
        self.screen.type("l")
        self.says("Save the contact with OK0CALL? | It isn't saved yet.")
        self.screen.press("f5")
        self.assertEqual(self.saved()["call"], "OK0CALL")
        self.screen.press("f2")
        self.assertEqual(self.saved()["call"], "DL0CALL")
        self.assertIsNone(self.remembered("contact"))

    def test_without_a_callsign_its_only_heard(self):
        self.setting("me.call", "")
        self.screen.type("l")
        self.screen.press("f2")
        ((entry,),) = [self.saved("heard_write")["entries"]]
        self.assertEqual((entry["call"], entry["hz"], entry["mode"], entry["note"]),
                         ("DL0CALL", 7_144_000, "LSB", "DE-0123"))


class Saved(Logbook):
    """Contacts that are saved already."""

    def test_only_what_is_changed_is_sent(self):
        self.screen.press("knob", "f2")
        self.says("Nothing has changed.")
        self.row("name")
        self.type_in("Hans")
        self.screen.press("f2")
        self.assertEqual(self.saved("contact_change"), {"id": 248, "name": "Hans"})

    def test_what_was_filled_in_goes_with_the_wrong_callsign(self):
        self.logbook.contacts[0]["filled"] = ["name", "gridsquare"]
        self.logbook.news("contact")
        self.screen.press("knob")
        self.type_in("1q0abc")
        self.screen.press("f2")
        self.assertEqual(self.saved("contact_change"), {"id": 248, "call": "1Q0ABC", "name": "", "gridsquare": ""})

    def test_one_on_a_site_is_locked_apart_from_its_paper_card(self):
        self.screen.turn("outer", 1)
        self.screen.press("knob", "f2")
        self.says("It's on LoTW, so it can't be changed here.")
        # It opened on Paper card received.
        self.screen.turn("outer", 1)
        self.screen.press("f3")
        self.says("It's on LoTW, so it can't be changed here.")
        self.screen.turn("outer", -1)
        self.screen.press("f3")
        self.screen.turn("inner", -11)
        self.screen.press("f2")
        self.assertEqual(self.saved("contact_change"), {"id": 247, "qsl_rcvd": "Y", "qslrdate": "20261220"})

    def test_its_marks_alone_lock_it_too(self):
        marks = [{"lotw_qsl_sent": "Y"}, {"eqsl_qsl_rcvd": "Y"}, {"qrzcom_qso_upload_status": "M"},
                 {"clublog_qso_upload_status": "Y"}, {"app_ox62_clublog_match_date": "20261230"},
                 {"qrzcom_qso_download_status": "Y"}]
        one = self.logbook.contacts[0]
        for mark in marks:
            with self.subTest(mark):
                self.logbook.contacts[0] = {**one, **mark, "sites": []}
                self.logbook.news("contacts", "contact")
                self.screen.press("knob", "f3")
                self.assertEqual(self.shown()["screen"], "logbook")  # the card: one press puts today in
                self.screen.press("f1")
                self.says("Save the changes to DL0CALL?")
                self.screen.press("f4")
                self.screen.passes(20_000)

    def test_it_can_be_sent_while_the_form_is_open(self):
        self.screen.press("knob")
        self.row("name")
        self.type_in("Hans")
        self.logbook.contacts[0]["sites"][0]["state"] = "sending"
        self.logbook.news("contact")
        self.screen.rest()
        self.screen.press("f3")
        self.says("It's on LoTW, so it can't be changed here.")

    def test_one_that_is_deleted_meanwhile(self):
        self.screen.press("knob")
        self.logbook.do_contact_delete({"id": 248})
        self.screen.rest()
        self.says("That entry isn't there any more.")
        self.screen.press("f3")
        self.assertEqual(self.question("contact"), {"id": 247})

    def test_a_contest_number_stays_behind_the_report(self):
        self.logbook.contacts[0]["rst_sent"] = "59 001"
        self.logbook.news("contact")
        self.screen.press("knob")
        self.row("sent")
        self.screen.turn("inner", -1)
        self.screen.press("f2")
        self.assertEqual(self.saved("contact_change"), {"id": 248, "rst_sent": "58 001"})


class Heard(Logbook):
    page = "heard"

    def test_what_you_heard_yourself(self):
        self.screen.tell("Stations", "here", name="Channel 292", kind="broadcast")
        self.screen.tell("Radio", "state", hz=6_070_000, mode="am", send_hz=6_070_000)
        self.screen.tell("Radio", "meter", dbm=-73)
        self.screen.tell("Radio", "meter", dbm=-110)
        self.screen.press("f5", "f2")
        self.assertEqual(self.saved("heard_write")["entries"], [{
            "call": "Channel 292", "signal": "S9", "hz": 6_070_000, "mode": "AM", "qso_date": "20261231",
            "time_on": "001441"}])
        self.says("Saved to Heard.")

    def test_the_strongest_moment_was_on_another_frequency(self):
        self.screen.tell("Radio", "meter", dbm=-40)
        self.screen.tell("Radio", "state", hz=6_070_000, mode="am")
        self.screen.tell("Radio", "meter", dbm=-103)
        self.screen.press("f5")
        self.type_in("Channel 292")
        self.assertEqual(self.remembered("heard_new")["given"]["signal"], "S4")

    def test_one_from_another_day_has_nothing_from_the_radio(self):
        self.screen.tell("Stations", "here", name="Channel 292", kind="broadcast")
        self.screen.press("f5")
        self.type_in("speedbird 12")
        self.screen.turn("outer", -2)
        self.type_in("20190503")
        self.screen.press("f2")
        self.assertEqual(self.saved("heard_write")["entries"],
                         [{"call": "speedbird 12", "qso_date": "20190503"}])
        # It can't be saved like that, and the ring is on what is missing.
        self.says("Add the time first.")
        self.type_in("1431")
        self.screen.press("f2")
        self.assertEqual(self.saved("heard_write")["entries"],
                         [{"call": "speedbird 12", "qso_date": "20190503", "time_on": "143100"}])

    def test_a_line_that_is_refused(self):
        self.logbook.do_heard_write = lambda given: [{"why": "That entry is saved already."}]
        self.screen.press("f5")
        self.type_in("dl0call")
        self.screen.press("f2")
        self.says("That entry is saved already.")
        self.assertEqual(self.saved("heard_write")["entries"][0]["call"], "DL0CALL")
        self.screen.press("f3")
        self.assertEqual(self.shown()["screen"], "keyboard")

    def test_what_a_decoder_read_can_only_get_a_name(self):
        self.screen.turn("outer", 1)
        self.screen.press("f3")
        self.screen.turn("outer", 1)
        self.screen.press("f3")
        self.says("The radio measured this.")
        self.screen.turn("outer", 1)
        self.type_in("Taro")
        self.screen.press("f2")
        self.assertEqual(self.saved("heard_change"), {"id": 1203, "name": "Taro"})

    def test_listen_to_it(self):
        self.screen.press("f3", "f4", "f1")
        self.screen.turn("outer", 1)
        self.screen.press("f3", "f4")
        self.assertEqual(self.asked_of("tune"), [("tune", {"hz": 11_760_000, "mode": "am"}),
                                                 ("tune", {"hz": 14_074_000, "mode": "usb-d"})])
        self.assertEqual(self.shown()["app"], "logbook")

    def test_back_asks_with_other_words(self):
        self.screen.press("f5")
        self.type_in("Radio Habana Cuba")
        self.screen.press("f1")
        self.says("Save Radio Habana Cuba to Heard?")


class Sites(Logbook):
    def setUp(self):
        super().setUp()
        self.screen.services["Settings"].tell("secrets", {"logbook.qrz.key": True})
        self.screen.press("f4")

    def site(self, number):
        self.screen.turn("outer", number)
        self.screen.press("f3")

    def test_sync_now_needs_a_site(self):
        self.screen.press("f2")
        self.says("Turn on a site first.")
        self.assertEqual(self.asked_of("sync"), [])
        self.setting("logbook.qrz.on", True)
        self.screen.passes(20_000)
        self.screen.press("f2")
        self.assertEqual(self.asked_of("sync"), [("sync", {})])

    def test_turning_one_on(self):
        self.site(1)
        self.screen.press("f3")
        self.asked(("change", "set", {"logbook.qrz.on": True}))
        self.screen.turn("inner", 1)
        self.asked()
        self.screen.turn("inner", -1)
        self.asked(("change", "set", {"logbook.qrz.on": False}))

    def test_a_key_goes_to_settings_and_nowhere_else(self):
        self.site(1)
        self.screen.turn("outer", 1)
        before = self.screen.picture()
        self.type_in("ABCD-1234")
        self.asked(("change", "set_secret", {"name": "logbook.qrz.key", "value": "ABCD-1234"}))
        self.assertNotIn("ABCD", str(self.kept) + self.screen.log())
        self.screen.passes(20_000)
        self.assertTrue(self.same(before, self.screen.picture(), (20, 170, 780, 420)))

    def test_what_each_site_needs(self):
        needs = [[("logbook.lotw.user", "me"), ("logbook.lotw.password", "secret")],
                 [("logbook.qrz.key", "secret")],
                 [("logbook.eqsl.user", "me"), ("logbook.eqsl.password", "secret"), ("logbook.eqsl.place", "home")],
                 [("logbook.clublog.token", "secret")]]
        for number, rows in enumerate(needs):
            self.site(1 if number else 0)
            self.screen.turn("outer", 2 if number == 0 else 1)
            for name, text in rows:
                self.type_in(text)
                secret = text == "secret"
                self.asked(("change", "set_secret" if secret else "set",
                            {"name": name, "value": text} if secret else {name: text}))
                self.screen.turn("outer", 1)
            self.screen.press("f1")

    def test_older_contacts(self):
        self.site(1)
        self.screen.turn("outer", 3)
        self.screen.press("f3")
        self.says("Turn on Send contacts first.")
        self.setting("logbook.qrz.on", True)
        self.screen.press("f3")
        self.says("Send 1 older contact to QRZ? | Once they are there, they can't be changed here any more.")
        self.screen.press("f5")
        self.assertEqual(self.asked_of("send_older"), [("send_older", {"site": "qrz"})])

    def test_test_says_what_came_of_it(self):
        self.site(1)
        self.screen.press("f4")
        self.assertEqual(self.asked_of("site_test"), [("site_test", {"site": "qrz"})])
        self.says("QRZ works.")
        self.screen.services["Online"].refuses["site_test"] = "QRZ says that this key isn't right."
        self.screen.press("f4")
        self.says("QRZ says that this key isn't right.")

    def test_without_a_login_theres_nothing_to_test_or_forget(self):
        self.site(3)
        for key, words in (("f4", "Add your login first."), ("f2", "There's no login to forget.")):
            self.screen.press(key)
            self.says(words)
        self.assertEqual(self.asked_of("site_test"), [])

    def test_forgetting_a_login_asks_first(self):
        self.site(1)
        self.screen.press("f2")
        self.says("Forget your login for QRZ? | Nothing more is sent there until you add it again. "
                  "Your contacts stay.")
        self.screen.press("f1")
        self.asked()
        self.screen.press("f2", "f5")
        self.asked(("change", "set_secret", {"name": "logbook.qrz.key", "value": ""}))


class Files(Logbook):
    page = "recordings"

    def test_playing(self):
        self.screen.turn("outer", 1)
        self.screen.press("f3")
        self.asked(("listen", "play", {"file": "b.wav", "from_s": 0}))
        self.screen.tell("Sound", "state", playing={"file": "b.wav", "at_s": 77.0, "of_s": 190.0})
        self.screen.turn("inner", 2)
        self.screen.turn("inner", -20)
        self.asked(("listen", "play", {"file": "b.wav", "from_s": 87.0}),
                   ("listen", "play", {"file": "b.wav", "from_s": 0.0}))
        self.screen.press("f3")
        self.asked(("listen", "play_stop", {}))
        self.screen.press("gen")
        self.asked(("listen", "play_stop", {}))

    def test_recording(self):
        sound = self.screen.services["Sound"]
        sound.does["record"] = {"file": "e.wav"}
        self.screen.press("f5")
        self.screen.tell("Sound", "state", recording={"file": "e.wav", "since": NOW})
        self.asked(("listen", "record", {}))
        self.screen.press("f3")
        self.says("Stop the recording first.")
        self.screen.press("f5")
        self.asked(("listen", "record_stop", {"file": "e.wav"}))
        self.says("Recording saved in Logbook.")
        self.screen.tell("Sound", "state", recording=None)
        self.screen.press("f5")
        self.screen.tell("Sound", "state", recording={"file": "e.wav", "since": NOW})
        self.screen.asks()
        self.screen.press("gen")
        self.asked(("listen", "record_stop", {"file": "e.wav"}))

    def test_leaving_doesnt_stop_what_was_begun_elsewhere(self):
        self.screen.tell("Sound", "state", recording={"file": "web.wav", "since": NOW})
        self.screen.press("gen")
        self.asked()

    def test_deleting_one(self):
        self.screen.turn("outer", 1)
        self.screen.press("f4")
        self.says("Delete this recording? | Channel 292, 3:10. You can't bring it back.")
        self.screen.press("f5")
        self.asked(("change", "recording_delete", {"file": "b.wav"}))

    def test_what_is_typed_is_saved(self):
        self.screen.press("f2")
        self.type_in("My own name")
        self.asked(("change", "recording_change", {"file": "a.wav", "name": "My own name",
                                                   "note": "My first station from Berlin"}))
        self.screen.turn("outer", 1)
        self.type_in("")
        self.asked(("change", "recording_change", {"file": "a.wav", "name": "My own name", "note": ""}))
        self.screen.passes(20_000)
        self.screen.press("f1")
        self.says("")

    def test_your_time_is_where_system_says_you_are(self):
        self.screen.tell("System", "clock", zone="Asia/Tokyo", offset_s=9 * 3600)
        self.screen.services["Digital"].tell("pictures", [
            {"file": "sstv.png", "path": "/nowhere.png", "time": NOW + 60, "hz": 14_230_000, "kind": "Robot 36"}])
        self.screen.press("f1", "f4")
        self.says("Delete this picture? | Robot 36, 31 Dec 09:15. You can't bring it back.")

    def test_the_year_where_you_are(self):
        self.screen.tell("System", "clock", zone="Asia/Tokyo", offset_s=9 * 3600)
        self.screen.passes(16 * world.HOUR * 1000)  # it's 2027 in Japan, but not for UTC
        self.screen.turn("outer", 1)  # this only wakes the screen
        self.screen.services["Digital"].tell("pictures", [
            {"file": "sstv.png", "path": "/nowhere.png", "time": NOW + 16 * world.HOUR, "hz": 14_230_000,
             "kind": "Robot 36"}])
        self.screen.press("f1", "f4")
        self.says("Delete this picture? | Robot 36, 1 Jan 01:14. You can't bring it back.")

    def test_pictures_belong_to_who_made_them(self):
        self.screen.services["Digital"].tell("pictures", [
            {"file": "sstv.png", "path": "/nowhere.png", "time": NOW + 60, "hz": 14_230_000, "kind": "Robot 36"}])
        self.screen.services["Weather"].tell("pictures", [
            {"file": "chart.png", "path": "/nowhere.png", "time": NOW, "hz": 7_880_000, "kind": "Weather chart"}])
        self.screen.press("f1", "f4")
        self.says("Delete this picture? | Robot 36, 31 Dec 00:15. You can't bring it back.")
        self.screen.press("f5")
        self.asked(("change", "keep", {"name": "display.logbook", "value": {"page": "pictures"}}),
                   ("change", "picture_delete", {"file": "sstv.png"}))
        self.screen.turn("outer", 1)
        self.screen.press("f2")
        self.type_in("Storm")
        self.asked(("change", "picture_change", {"file": "chart.png", "name": "Storm", "note": ""}))

    def test_most_pictures_go_while_you_look(self):
        self.screen.services["Digital"].tell("pictures", [
            {"file": f"sstv{i}.png", "path": "/nowhere.png", "time": NOW - i, "kind": "Robot 36"} for i in range(30)])
        self.screen.press("f1")
        self.screen.turn("outer", 28)
        self.screen.services["Digital"].tell("pictures", [
            {"file": "sstv0.png", "path": "/nowhere.png", "time": NOW, "kind": "Robot 36"}])
        self.screen.rest()
        self.screen.press("f4", "f5")
        self.assertEqual(self.asked_of("picture_delete"), [("picture_delete", {"file": "sstv0.png"})])

    def test_a_screenshot_and_its_name(self):
        self.screen.press("f1")
        self.screen.hold("gen")
        wait_for(lambda: self.web.look("Display", "pictures"), "There is no screenshot")
        self.screen.rest()
        self.screen.press("f2")
        self.type_in("My screen")
        wait_for(lambda: self.web.look("Display", "pictures")[0]["name"] == "My screen", "It has no name")
        self.screen.press("f1", "f3", "f2", "f3", "f4", "f5")
        self.assertEqual(self.shown()["screen"], "logbook")
        self.screen.press("f1", "f4", "f5")
        wait_for(lambda: not self.web.look("Display", "pictures"), "It's still there")

    def test_no_pictures_yet(self):
        self.screen.press("f1", "f3")
        self.says("There are no pictures yet.")


class Trouble(Logbook):
    NONSENSE = (None, 7, "x", [], [None, 7, "x", [[]]], {}, {"total": 1e300, "contacts": 7, "heard": {}},
                {"total": -5, "offset": 1e18, "contacts": [None, {"id": "x", "call": 7, "at": 1e300, "km": "far"}],
                 "heard": [[], {"id": -1, "last": -1e300, "hz": "a", "lat": 1e9, "lon": None}]},
                [{"call": "\u202e" * 50, "lat": 90, "lon": 180, "km": 1e300, "id": 5, "time": -1e18, "seconds": -1e300,
                  "file": 7, "site": "lotw", "fetched": 1e300, "older": -1}],
                {"id": 248, "call": "W" * 5000, "at": NOW, "qso_date": "99999999", "time_on": "9999", "name": "é" * 3000,
                 "sites": [None, {"site": "qrz", "state": "refused", "reason": "x" * 5000}], "filled": [None, 7]})

    def everywhere(self):
        """Every page, with everything that can be done there that changes nothing."""
        for _ in range(4):
            self.screen.press("f2")
            self.screen.turn("outer", 1)
            self.screen.turn("inner", 1)
            self.screen.press("knob")
            self.screen.turn("outer", -1)
            self.screen.turn("inner", 3)
            self.screen.press("gen", "app", "knob", "f1")

    def test_answers_that_make_no_sense(self):
        whats = ("contacts", "contacts_map", "contact", "heard", "heard_map", "bands", "worked", "summary", "sites")
        for nonsense in self.NONSENSE:
            with self.subTest(str(nonsense)[:60]):
                self.logbook.looks = {what: nonsense for what in whats}
                self.logbook.news(*whats)
                for name, what in (("Online", "sites"), ("Digital", "pictures"), ("Weather", "pictures"),
                                   ("Sound", "recordings"), ("System", "card"), ("Settings", "secrets"),
                                   ("Stations", "country_of")):
                    self.screen.services[name].tell(what, nonsense)
                self.screen.rest()
                self.everywhere()
        self.assertEqual(self.shown()["app"], "logbook")

    def test_what_was_kept_makes_no_sense(self):
        for nonsense in (7, [], "x", {"page": 7, "contacts_show": [], "contacts_zoom": "x", "heard_time": {},
                                      "contact": {"id": "x", "typed": {"0": 7, "9": "x"}, "radio": [], "filled": 1}},
                         {"contact": {"id": 0, "call": "DL0CALL", "typed": {"0": "DL0CALL", "9": "99z", "14": "x"},
                                      "radio": {"at": 1e300, "hz": "x"}, "filled": {"hz": -1}, "before": [1]}}):
            with self.subTest(str(nonsense)[:60]):
                self.kept["display.logbook"] = nonsense
                self.again()
                self.everywhere()

    def test_a_part_that_restarts(self):
        self.screen.turn("outer", 2)
        before = self.screen.picture()
        self.screen.stop("Logbook")
        self.screen.rest()
        self.assertTrue(self.same(before, self.screen.picture(), (20, 170, 780, 385)))
        self.screen.press("f5")
        self.type_in("dl0call")
        self.screen.press("f2")
        self.assertEqual(self.shown()["screen"], "logbook")
        world.join(self.screen, without=("Online", "Digital", "Weather"))
        self.logbook = self.screen.services["Logbook"]
        self.screen.passes(20_000)
        self.screen.asks()
        self.screen.press("f2")
        self.assertEqual(self.saved()["call"], "DL0CALL")

    def test_text_that_is_too_long_stays_in_its_place(self):
        def around():
            """What's right of the list, and all of the buttons."""
            whole = self.screen.picture()
            return [whole.crop(box).tobytes() for box in ((784, 120, 800, 426), (0, 426, 800, 480), (0, 0, 800, 118))]

        before = around()
        one = self.logbook.contacts[0]
        one.update(name="N" * 300, qth="Q" * 300, notes="M" * 300, country="C" * 300, mode_name="Olivia 8/250",
                   rst_sent="59 001 001 001", reference="DE-0123")
        self.logbook.news("contacts", "contact")
        self.screen.rest()
        self.assertEqual(around(), before)
        self.screen.press("knob")
        self.assertEqual(around()[0::2], before[0::2])


class Late(Test):
    """The services aren't there yet."""

    options = {"settings": {"display.last_app": "logbook"}}

    def test_it_opens_and_fills_when_they_come(self):
        self.screen.press("app", "knob")
        self.screen.press("f1", "f1", "f1", "f1")
        before = self.screen.picture()
        world.join(self.screen)
        self.assertFalse(self.same(before, self.screen.picture(), (20, 170, 780, 385)))


if __name__ == "__main__":
    unittest.main(verbosity=2)
