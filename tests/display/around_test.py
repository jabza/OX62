#!/usr/bin/env python3
"""What appears around the apps: the keyboard, the number pad, messages, notices, and what happens when the radio is
left alone. around_test.py DISPLAY PARTS [TEST]..."""

import unittest

from PIL import Image
from around_world import MESSAGES, TOWNS
from pretend import ox62, wait_for
from screen_test import PARTS, Test


class Around(Test):
    def says(self, words=""):
        self.screen.says(words)

    def setting(self, **values):
        settings = self.screen.services["Settings"]
        settings.looks["settings"].update({name.replace("__", "."): value for name, value in values.items()})
        settings.tell("settings", settings.looks["settings"])
        self.screen.rest()

    def radio(self, what="state", **changes):
        self.screen.tell("Radio", what, **changes)

    def f_inp(self):
        """The key of the hand microphone that opens the number pad."""
        for down in (True, False):
            self.screen.tell("Radio", "mic_key", {"key": "f_inp", "down": down})

    def opens(self, app):
        self.setting(display__last_app=app)
        self.screen.press("app", "knob")
        self.assertEqual(self.shown()["app"], app)

    def is_open(self, name):
        self.assertEqual(self.shown()["screen"], name)


class NumberPad(Around):
    def setUp(self):
        super().setUp()
        self.f_inp()
        self.is_open("number_pad")
        self.screen.asks()

    def test_digits_and_go(self):
        self.screen.type("7.074")
        self.screen.press("f5")
        self.asked(("listen", "tune", {"hz": 7_074_000}))
        self.is_open("main")

    def test_kilohertz(self):  # as shortwave stations are listed
        self.screen.type("6070")
        self.screen.press("f5")
        self.asked(("listen", "tune", {"hz": 6_070_000}))

    def test_with_a_transverter_it_is_megahertz_for_longer(self):
        self.screen.tell("Radio", "bands", {"tunes": [  # as Radio answers with transverter.1 on
            {"from_hz": 100_000, "to_hz": 55_000_000}, {"from_hz": 87_500_000, "to_hz": 137_000_000},
            {"from_hz": 432_000_000, "to_hz": 438_000_000}]})
        self.screen.type("432")
        self.screen.press("f5")
        self.asked(("listen", "tune", {"hz": 432_000_000}))

    def test_the_knob_types_too(self):
        # 1 to 5 and 6 to 0: the first one is chosen, five further is the 6.
        self.screen.press("knob")
        self.screen.turn("outer", 5)
        self.screen.press("knob", "knob")
        self.screen.press("f5")
        ((door, action, args),) = self.screen.asks()
        self.assertEqual((door, action), ("listen", "tune"))
        self.assertIn(args["hz"], (166_000,))  # more than the highest megahertz can only be kilohertz

    def test_what_makes_no_sense_goes_nowhere(self):
        self.screen.tell("Radio", "bands", {"tunes": [{"from_hz": 100_000, "to_hz": 55_000_000}]})
        for typed in (".", "0", "60"):
            with self.subTest(typed):
                self.screen.type(typed)
                self.screen.press("f5")
                self.asked()
                self.is_open("number_pad")
                for _ in typed:
                    self.screen.press("erase")

    def test_cancel(self):
        for key in ("f1", "app", "gen", "escape"):
            with self.subTest(key):
                self.screen.type("7")
                self.screen.press(key)
                self.asked()
                self.is_open("main")
                self.f_inp()
        self.f_inp()  # nothing typed: it closes
        self.is_open("main")

    def test_a_second_press_before_the_answer(self):
        self.setting(**{"display.last_app": "memories"})
        for second in ("f5", "f1", "gen"):
            with self.subTest(second):
                self.screen.press("gen", "gen", "app", "knob")  # out of what's open, and into the app used last
                self.assertEqual(self.shown(), {"screen": "memories", "app": "memories"})
                self.screen.press("f1")
                self.screen.type("7.1")
                self.screen.at_once("Radio", "nothing", None, "press f5", "press " + second)
                self.assertEqual(self.shown(), {"screen": "memories", "app": "memories"})

    def test_the_radio_says_no(self):
        self.screen.services["Radio"].refuses["tune"] = "The radio can't tune there."
        self.screen.type("75")
        self.screen.press("f5")
        self.says("The radio can't tune there.")
        self.is_open("number_pad")  # to put it right

    def test_the_big_knob_closes_it(self):
        self.screen.type("7")
        self.screen.turn("big", 1)
        self.is_open("main")
        self.asked(("listen", "nudge", {"clicks": 1, "fast": True}))

    def test_with_a_real_keyboard(self):
        self.screen.keyboard(True)
        self.screen.type("14.2")
        self.screen.press("enter")
        self.asked(("listen", "tune", {"hz": 14_200_000}))

    def test_a_real_keyboard_hides_the_keys(self):
        keys, shown = (130, 230, 670, 410), self.screen.picture()
        self.screen.keyboard(True)
        self.assertFalse(self.same(shown, self.screen.picture(), keys))
        self.screen.type("7")
        self.screen.press("knob")  # the first press only brings them back
        self.assertTrue(self.same(shown, self.screen.picture(), keys))
        self.screen.press("knob")  # and this one types a 1
        self.screen.keyboard(False)
        self.screen.press("f5")
        self.asked(("listen", "tune", {"hz": 71_000_000}))

    def test_locked(self):
        self.radio(locked=True)
        self.screen.press("f1", "f5")
        self.f_inp()
        self.asked()
        self.says("Locked. Hold FST to unlock.")


class Keyboard(Around):
    """On the page of a message, which has a text of every kind."""

    def setUp(self):
        super().setUp()
        self.radio(mode="cw")
        self.screen.tell("Sound", "messages", MESSAGES)
        self.screen.press("msg")
        self.screen.hold("f1")
        self.is_open("message")
        self.screen.asks()

    def text(self, row=0):
        self.screen.turn("outer", row)
        self.screen.press("knob")
        self.is_open("keyboard")

    def test_typing_a_name(self):
        self.text(1)
        for _ in range(2):
            self.screen.press("erase")
        self.screen.type("Call")
        self.screen.press("enter")
        self.is_open("message")
        self.asked(("change", "message_change", {"n": 1, "name": "Call"}))

    def test_the_cursor(self):
        self.text(1)
        self.screen.press("left")
        self.screen.type("x")
        self.screen.press("up")
        self.screen.type("a")
        self.screen.press("down")
        self.screen.type("z")
        self.screen.press("enter")
        self.asked(("change", "message_change", {"n": 1, "name": "aCxQz"}))

    def test_no_more_than_fits(self):
        self.text(1)
        self.screen.type("abcdefghijklmnop")
        self.screen.press("enter")
        self.asked(("change", "message_change", {"n": 1, "name": "CQabcdefghij"}))

    def test_nothing_is_no_name(self):
        self.text(1)
        self.screen.press("erase", "erase", "erase", "f5")
        self.is_open("keyboard")
        self.asked()

    def test_cancel_changes_nothing(self):
        for key in ("f1", "app", "gen", "escape"):
            with self.subTest(key):
                self.text(0)
                self.screen.type("X")
                self.screen.press(key)
                self.is_open("message")
        self.asked()

    def test_the_knob_types(self):
        self.text(1)
        before = self.screen.picture()
        self.screen.press("knob")
        self.assertFalse(self.same(before, self.screen.picture(), (0, 104, 800, 184)))
        self.screen.press("f5")
        ((_, action, args),) = self.screen.asks()
        self.assertEqual(action, "message_change")
        self.assertEqual(len(args["name"]), 3)
        self.assertTrue(args["name"].startswith("CQ"))

    def test_a_real_keyboard_hides_the_keys(self):
        self.text(1)
        keys = (0, 184, 800, 424)
        shown = self.screen.picture()
        self.screen.keyboard(True)
        hidden = self.screen.picture()
        self.assertFalse(self.same(shown, hidden, keys))
        self.screen.type("s")
        self.screen.turn("outer", 1)  # the first turn only brings them back
        self.assertTrue(self.same(shown, self.screen.picture(), keys))
        self.screen.keyboard(False)
        self.screen.press("enter")
        self.asked(("change", "message_change", {"n": 1, "name": "CQs"}))

    def test_from_the_web_page(self):
        self.text(1)
        self.assertEqual(self.shown()["typing"], "Name")
        self.screen.asked.clear()
        self.page("change", "type", text="\u00e9\n!")
        self.assertEqual(self.screen.asked, [])  # nobody at the radio has touched it
        self.screen.press("enter")
        self.asked(("change", "message_change", {"n": 1, "name": "CQ\u00e9!"}))
        self.assertNotIn("typing", self.shown())
        with self.assertRaises(ox62.Refused):
            self.page("change", "type", text="x")

    def test_a_press_from_the_page_types_but_does_not_send(self):
        self.screen.press("f1")
        self.is_open("main")
        self.screen.press("msg", "f2")  # {TO} isn't known
        self.is_open("keyboard")
        self.screen.type("n0call")
        self.page("change", "press", key="f5")
        self.says("Sending from the web page is off. It's in Settings, under Web server.")
        self.asked()


class Asking(Around):
    """What no app here asks for yet."""

    program = PARTS

    def test_a_password(self):
        self.screen.type("p")
        self.is_open("keyboard")
        self.screen.type("secret")
        self.screen.press("f5")  # too short
        self.is_open("keyboard")
        self.screen.type("1234")
        shown = self.screen.picture()
        self.screen.passes(1100)  # the last letter can be read for a second
        hidden = self.screen.picture()
        box = (20, 110, 780, 165)
        self.assertFalse(self.same(shown, hidden, box))
        self.screen.press("screenshot")
        folder = self.screen.root / "data/ox62/screenshots"
        wait_for(lambda: list(folder.glob("*.png")) and self.screen.rest() is None, "No screenshot")
        (file,) = folder.glob("*.png")
        kept = Image.open(file).convert("RGB")
        self.assertFalse(self.same(hidden, kept, box))
        self.screen.press("enter")
        self.says("secret1234")

    def test_an_address(self):
        self.screen.type("a")
        self.is_open("number_pad")
        self.screen.type("192.168.1.70")
        self.screen.press("enter")
        self.says("192.168.1.70")

    def test_a_town(self):
        self.screen.services["Stations"].looks["find_town"] = TOWNS
        self.screen.type("t")
        self.is_open("find_town")
        self.screen.press("f5")
        self.is_open("find_town")
        self.screen.type("lon")
        self.screen.press("f5")  # the ring is on the keys, not on a town
        self.asked()
        self.screen.turn("inner", -1)
        self.screen.turn("outer", -20)
        self.screen.turn("outer", -2)
        self.screen.press("knob")
        self.asked(("change", "set", {"me.grid": "IO91WM"}))
        self.says("London, IO91WM.")

    def test_a_town_with_a_real_keyboard(self):
        self.screen.services["Stations"].looks["find_town"] = TOWNS
        self.screen.keyboard(True)
        self.screen.type("t")
        self.screen.type("lon")
        lines, hidden = (30, 250, 770, 310), self.screen.picture()
        self.screen.keyboard(False)
        self.assertFalse(self.same(hidden, self.screen.picture(), lines))
        self.screen.keyboard(True)
        self.assertTrue(self.same(hidden, self.screen.picture(), lines))
        self.assertGreater(len(hidden.crop(lines).getcolors(99_999)), 20)  # it says what Enter and Esc do
        self.screen.press("enter")
        self.asked(("change", "set", {"me.grid": "IO91WM"}))

    def test_a_town_nobody_knows(self):
        self.screen.services["Stations"].looks["find_town"] = []
        self.screen.type("t")
        self.screen.type("xyz")
        self.screen.passes(1000)
        self.screen.press("enter")
        self.asked()
        self.is_open("find_town")


class Messages(Around):
    def setUp(self):
        super().setUp()
        self.screen.tell("Sound", "messages", MESSAGES)

    def test_a_press_sends_it(self):
        self.screen.press("msg", "f1")
        self.assertIn(("send", "message_send", {"n": 1}), self.screen.asks())

    def test_the_hint_does_not_cover_the_next_screen(self):
        self.screen.press("msg")
        self.says("A press sends it. Hold to change it.")
        self.screen.passes(1000)
        self.screen.hold("f1")
        self.is_open("message")
        self.says()

    def test_one_second_is_no_seconds(self):
        self.radio(mode="cw")
        self.screen.press("msg")
        self.screen.hold("f3")
        self.is_open("message")
        starts = []
        for text in ("EE", "PARIS PARIS"):  # 1 and 6 seconds at 18 words per minute, both up to the right edge
            self.screen.tell("Sound", "messages", [{**one, "text": text} for one in MESSAGES])
            line = self.screen.picture().crop((400, 298, 790, 322))
            starts.append(line.convert("L").point(lambda level: 255 if level > 60 else 0).getbbox()[0])
        self.assertGreater(starts[0] - starts[1], 5)  # the s

    def test_an_empty_one_never_sends(self):
        self.screen.press("msg", "f5")
        self.assertNotIn("message_send", [action for _, action, _ in self.screen.asks()])

    def test_their_callsign_is_asked_once(self):
        self.radio(mode="cw")
        self.screen.press("msg")
        self.screen.asks()
        self.screen.press("f2")
        self.is_open("keyboard")
        self.screen.type("n0")
        self.screen.press("f5")  # that's too short
        self.is_open("keyboard")
        self.asked()
        self.screen.type("call")
        self.screen.press("f5")
        self.asked(("send", "message_send", {"n": 2, "his": "N0CALL"}))
        self.screen.press("f3")
        self.asked(("send", "message_send", {"n": 3, "his": "N0CALL"}))
        self.radio(hz=14_102_000)  # someone else
        self.screen.press("f3")
        self.is_open("keyboard")
        self.asked()

    def test_the_page(self):
        self.radio(mode="cw")
        self.screen.press("msg")
        self.screen.hold("f3")
        self.is_open("message")
        self.screen.asks()
        self.screen.turn("outer", 2)
        self.screen.press("knob")
        self.asked(("change", "message_change", {"n": 3, "repeat": False}))
        self.screen.turn("outer", 1)
        self.screen.turn("inner", 1)
        self.asked(("change", "message_change", {"n": 3, "wait_s": 30}))
        self.screen.turn("inner", -2)  # from there, without waiting for Sound
        self.asked(("change", "message_change", {"n": 3, "wait_s": 20}))

    def test_recording(self):
        self.screen.press("msg")
        self.screen.hold("f1")
        self.screen.asks()
        self.screen.press("f5")
        self.asked(("change", "message_record", {"n": 1}))
        self.screen.tell("Sound", "state", message={"n": 1, "state": "recording", "left_s": 41, "level_db": -20})
        self.screen.press("f5")
        self.asked(("change", "message_record_stop", {"keep": True}))
        self.screen.press("f1")
        self.asked(("change", "message_record_stop", {"keep": False}))
        self.screen.press("gen")  # away from it: nothing is kept
        self.asked(("change", "message_record_stop", {"keep": False}))

    def test_as_long_as_its_button_says(self):
        self.screen.press("msg")
        button, page = [], []
        for seconds in (3, 3.2, 4):
            self.screen.tell("Sound", "messages", [{**one, "seconds": seconds} for one in MESSAGES])
            button.append(self.screen.picture().crop((0, 428, 160, 480)).tobytes())
        self.screen.hold("f1")
        for seconds in (3, 3.2, 4):
            self.screen.tell("Sound", "messages", [{**one, "seconds": seconds} for one in MESSAGES])
            page.append(self.screen.picture().crop((0, 230, 400, 270)).tobytes())
        for (three, a_bit_more, four) in (button, page):
            self.assertEqual(three, a_bit_more)
            self.assertNotEqual(three, four)

    def test_leaving_ends_what_it_plays(self):
        self.screen.press("msg")
        self.screen.hold("f1")
        self.screen.asks()
        self.screen.press("f2")
        self.asked(("listen", "play", {"message": 1}))
        self.screen.tell("Sound", "state", playing={"message": 1, "at_s": 1, "of_s": 60})
        self.screen.press("gen")
        self.asked(("listen", "play_stop", {}))

    def test_deleting_asks_first(self):
        self.screen.press("msg")
        self.screen.hold("f1")
        self.screen.asks()
        self.screen.press("f4")
        self.says("Delete this recording? | You'll have to say it again.")
        self.screen.press("f1")
        self.asked()
        self.screen.press("f4", "f5")
        self.asked(("change", "message_clear", {"n": 1}))


class HoldingAKey(Around):
    def test_app_opens_the_one_for_this_frequency(self):
        name = self.screen.services["Stations"].looks["name"]
        name["198000"] = {"name": "BBC Radio 4", "kind": "local", "detail": "", "mode": "am", "hz": 198_000}
        self.radio(hz=198_000, mode="am")
        self.screen.hold("app")
        self.assertEqual(self.shown()["app"], "broadcasts")
        self.radio(hz=14_200_000, mode="usb-d")
        self.screen.press("gen")
        self.screen.hold("app")
        self.says("No app for this frequency. Press APP for all of them.")
        self.is_open("main")

    def test_without_stations_the_band_has_to_do(self):
        self.screen.stop("Stations")
        self.radio(hz=6_070_000, mode="am")
        self.screen.hold("app")
        self.assertEqual(self.shown()["app"], "broadcasts")


class Notices(Around):
    def test_a_part_that_restarts(self):
        self.screen.stop("Stations")
        self.says()
        self.screen.start("Stations")
        self.screen.rest()
        self.says("Station names stopped and has restarted.")
        self.screen.passes(6000)
        self.says()
        self.screen.stop("Radio")
        self.screen.start("Radio")
        self.screen.rest()
        self.says("The radio part has restarted.")

    def test_a_part_that_keeps_stopping(self):
        self.setting(display__last_app="broadcasts")
        self.screen.press("app")
        works, tiles = self.screen.picture(), (0, 66, 800, 424)
        for _ in range(2):
            self.screen.stop("Stations")
            self.screen.start("Stations")
            self.screen.rest()
            self.screen.passes(6000)
        self.assertTrue(self.same(works, self.screen.picture(), tiles))
        self.screen.stop("Stations")
        self.screen.passes(4000)
        self.says()
        self.screen.passes(1500)
        wrong = "Station names keeps stopping. See System, About, Fault reports."
        self.says(wrong)
        self.screen.passes(6000)
        self.assertFalse(self.same(works, self.screen.picture(), tiles))
        self.screen.press("knob")
        self.says(wrong)
        self.is_open("apps")
        self.screen.start("Stations")
        self.screen.rest()
        self.screen.press("knob")
        self.is_open("broadcasts")

    def test_three_stops_in_an_hour_are_no_trouble(self):
        for _ in range(3):
            self.screen.passes(400_000)
            self.screen.stop("Stations")
            self.screen.passes(1000)
            self.screen.start("Stations")
            self.screen.rest()
            self.says("Station names stopped and has restarted.")

    def test_the_screen_itself(self):
        self.screen.display.kill()
        self.screen.display.wait()
        self.screen.start_display()
        self.says("The screen has restarted.")
        self.screen.display.terminate()
        self.screen.display.wait()
        self.screen.start_display()
        self.says()

    def test_a_bad_antenna_once_in_each_transmission(self):
        sending = {"id": 5, "why": "talk", "by": "ox62-display", "name": "", "since": 0}
        bad = "Bad antenna match, so the power is lower."
        for _ in range(2):
            self.radio(sending=sending, lowered=False)
            self.says()
            self.radio(lowered=True)
            self.says(bad)
            self.screen.passes(6100)
            self.radio(lowered=False)
            self.radio(lowered=True)
            self.says()
            self.radio(sending=None, lowered=False)

    def test_what_the_radio_warns_of(self):
        """In every app, and again and again while it lasts. One that comes and goes is said once."""
        hot = "The radio is hot. Let it rest."
        self.says()
        self.radio(warning=hot)
        self.says(hot)
        for app in "broadcasts", "logbook", "memories":
            with self.subTest(app):
                self.radio(warning=None)
                self.screen.passes(300_000)
                self.says()
                self.screen.press("escape")  # the falling letters have come
                self.opens(app)
                self.radio(warning=hot)
                self.says(hot)
        for on in (False, True) * 5:
            self.screen.passes(1000)
            self.radio(warning=hot if on else None)
        self.says()
        # Whoever talks hears of it again after half a minute, and nobody else before five.
        self.screen.passes(60_000)
        self.says()
        self.radio(sending={"id": None, "why": "talk", "by": "radio", "name": None})
        self.says(hot)
        self.screen.passes(10_000)
        self.says()
        self.screen.passes(19_000)
        self.says()
        self.screen.passes(2000)
        self.says(hot)
        # Another one doesn't wait for that.
        self.radio(warning="The power supply is too low.")
        self.says("The power supply is too low.")

    def test_no_morse_tone_in_bluetooth_headphones(self):
        words = "Bluetooth headphones don't have your own Morse tone."
        key = {"id": None, "why": "morse", "by": "radio", "name": None}
        self.radio(mode="cw", sending=key)
        self.says()
        self.radio(sending=None)
        self.screen.tell("Sound", "state", output="headset")
        self.radio(sending={**key, "id": 4})  # a message, which plays there
        self.says()
        self.radio(sending=key)
        self.says(words)
        self.screen.passes(10_000)
        self.radio(sending=None)
        self.radio(sending=key)
        self.says()  # once is enough
        self.radio(sending=None)
        self.screen.tell("Sound", "state", output="speaker")
        self.screen.tell("Sound", "state", output="headset")
        self.radio(sending=key)
        self.says(words)

    def test_the_tuner(self):
        self.screen.tell("Radio", "atu", {"tuning": False, "swr": 1.2, "result": "matched"})
        self.says()  # that was before
        for result, words in [("matched", "Tuned. SWR 1.3"), ("did_not_start", "The tuner didn't start."),
                              ("no_match", "No match found. Try the other antenna or a new length.")]:
            self.screen.tell("Radio", "atu", {"tuning": True, "swr": None, "result": None})
            self.says("Tuning...")
            self.screen.tell("Radio", "atu", {"tuning": False, "swr": 1.32, "result": result})
            self.says(words)

    def test_mcp_borrows_the_radio(self):
        self.screen.passes(10_000)
        self.radio(hz=7_074_000, borrowed={"by": "mcp", "why": "listening"})
        self.says("MCP is listening on 7.074 MHz. Touch anything to stop it.")
        self.screen.turn("big", 1)
        self.radio(borrowed=None)
        self.says("You have the radio back.")
        self.screen.passes(10_000)
        self.radio(borrowed={"by": "mcp", "why": "listening"})
        self.screen.passes(5100)
        self.says()
        self.radio(borrowed=None)  # by itself
        self.says()

    def test_the_web_page(self):
        self.radio(control={"who": "web", "name": "Phone"})
        self.says("Phone is in control. Touch anything to take over.")
        self.screen.passes(6000)
        self.radio(sending={"id": 7, "why": "talk", "by": "web", "name": "Phone", "since": 0})
        self.screen.press("am")
        self.radio(sending=None, control={"who": "radio", "name": ""})
        self.screen.tell("Radio", "stopped", {"id": 7, "name": "Phone", "why": "Someone is at the radio."})
        self.says("Stopped Phone, you have control.")
        self.screen.tell("Radio", "stopped", {"id": 8, "name": "Phone",
                                              "why": "The connection dropped, so the radio stopped."})
        self.says("Phone's connection dropped, so it stopped sending.")

    def test_talking_that_ends_early(self):
        self.screen.tell("Radio", "stopped", None)
        self.screen.down("talk")
        self.screen.tell("Radio", "stopped", {"id": 1, "name": None, "why": "RX only is on, so nothing can be sent."})
        self.says("RX only is on, so nothing can be sent.")
        self.screen.up("talk")

    def test_the_battery(self):
        self.radio("power", percent=5)
        self.says("Battery 5%. Plug the radio in.")
        self.screen.passes(6100)
        self.radio("power", percent=4)
        self.says()
        self.screen.passes(294_000)
        self.says("Battery 4%. Plug the radio in.")
        self.radio("power", switching_off_in_s=24)
        self.says("The battery is empty | Switching off in 24 seconds. | Plug the radio in to keep it on.")
        self.screen.asks()
        self.screen.press("f1", "app", "gen", "escape")
        self.asked()
        self.says("The battery is empty | Switching off in 24 seconds. | Plug the radio in to keep it on.")
        self.radio("power", switching_off_in_s=20, plugged_in=True, weak_charger=True)
        self.says("The battery is empty | Switching off in 20 seconds. | This charger is too weak to keep it on.")
        self.radio("power", switching_off_in_s=None, weak_charger=False)
        self.says("Plugged in, so the radio stays on.")
        self.radio("power", switching_off_in_s=9, plugged_in=False)
        self.screen.press("f5")
        self.asked(("change", "switch_off", {}))
        before = self.screen.picture()
        self.radio("power", switching_off_in_s=0)
        self.assertFalse(self.same(before, self.screen.picture(), (0, 0, 800, 60)))  # nothing but its words

    def test_the_battery_goes_before_a_code(self):
        self.radio("power", percent=1, switching_off_in_s=30)
        self.page("change", "code", kind="web", code="482916", name="Phone", seconds=120)
        self.says("The battery is empty | Switching off in 30 seconds. | Plug the radio in to keep it on.")
        self.radio("power", percent=1, switching_off_in_s=None)
        self.says('Let a new device in | Type this at x6200.local on "Phone".')

    def test_the_chip(self):
        self.radio("chip", answering=False)
        self.says("The radio chip isn't answering.")
        self.radio("chip", answering=False, gone=True)
        self.says("The radio chip doesn't answer | Switch off, wait 10 seconds, and switch on again. | "
                  "Press GEN to go on without it. Settings and the web page still work.")
        self.screen.press("f1", "app")
        self.is_open("main")
        self.screen.press("gen")
        self.says("The radio chip isn't answering.")
        self.screen.press("app")
        self.is_open("apps")
        self.radio("chip", answering=True, gone=False, firmware="1.0.7", expected=False)
        self.says("Radio firmware 1.0.7 isn't the one OX62 was tested with. See Updates.")
        self.screen.passes(6100)
        self.radio("chip", expected=True)
        self.radio("chip", expected=False)
        self.says()

    def test_the_chip_with_half_its_firmware(self):  # it may not start again, so nobody says "Switch off"
        self.screen.tell("System", "versions", {"radio_firmware": {"unfinished": True}})
        self.radio("chip", answering=False, gone=True)
        self.says("The radio chip isn't answering.")
        self.screen.press("app")
        self.is_open("apps")

    def test_one_code_at_a_time(self):
        self.radio(sending={"id": 1, "why": "talk", "by": "radio", "name": None}, on_air=True)
        with self.assertRaisesRegex(ox62.Refused, "The radio is sending. Try again."):
            self.page("change", "code", kind="web", code="482916", name="Phone", seconds=120)
        self.radio(sending=None, on_air=False)
        self.page("change", "code", kind="web", code="482916", name="Phone", seconds=120)
        with self.assertRaisesRegex(ox62.Refused, "Another code is on the screen."):
            self.page("change", "code", kind="mcp", code="482916", name="Laptop", seconds=120)
        self.page("change", "code", kind="bluetooth", code="", name="", seconds=0)  # that isn't its own
        self.says('Let a new device in | Type this at x6200.local on "Phone".')
        self.page("change", "code", kind="web", code="", name="", seconds=0)
        self.says()
        self.page("change", "code", kind="mcp", code="482916", name="Laptop", seconds=120)
        self.says('Let MCP in | Type this on the web page to add "Laptop". | It can listen and tune. It can never transmit.')

    def test_a_radio_with_a_name_of_its_own(self):
        for name, address in (("shack", "shack.local"), ("", "x6200.local")):
            self.screen.tell("System", "network", radio_name=name)
            self.page("change", "code", kind="web", code="482916", name="Phone", seconds=120)
            self.says(f'Let a new device in | Type this at {address} on "Phone".')
            self.page("change", "code", kind="web", code="", name="", seconds=0)

    def test_ssh(self):
        self.page("change", "code", kind="ssh", code="h7Km-p3Wt-x9Rd", name="root@192.168.1.50", seconds=300)
        self.says("SSH is on | Off again when you restart. | User root | Password h7Km-p3Wt-x9Rd | "
                  "Address x6200.local or 192.168.1.50")
        self.screen.press("f5")
        self.asked(("change", "ssh", {"on": False}))

    def test_a_minute_before_the_sleep_timer(self):
        self.screen.tell("System", "sleep", {"off_at": 1, "last_minute": True})
        self.says("Switching off in 1 minute. Press any button to stay on.")
        self.screen.press("volume")
        self.assertIn(("change", "stay_on", {}), self.screen.asks())
        self.screen.tell("System", "sleep", {"off_at": None, "last_minute": False})
        self.says()

    def test_mcp_without_connections(self):
        self.setting(mcp__on=False)
        self.screen.services["Mcp"].looks["connections"] = []
        self.screen.press("app", "f4")
        self.says("MCP is on. Add a connection on the web page.")
        self.screen.hold("volume")
        self.says("MCP is off.")
        self.screen.services["Mcp"].looks["connections"] = [{"name": "Laptop"}]
        self.screen.hold("volume")
        self.says("MCP is on.")

    def test_a_screenshot_has_no_secrets(self):
        self.page("change", "code", kind="web", code="482916", name="Phone", seconds=120)
        self.screen.press("screenshot")
        folder = self.screen.root / "data/ox62/screenshots"
        wait_for(lambda: list(folder.glob("*.png")) and self.screen.rest() is None, "No screenshot")
        (file,) = folder.glob("*.png")
        kept, now = Image.open(file).convert("RGB"), self.screen.picture()
        code = (200, 230, 600, 290)
        self.assertFalse(self.same(kept, now, code))
        self.assertEqual(len(kept.crop((260, 240, 540, 280)).getcolors(100_000)), 1)
        self.assertTrue(self.same(kept, now, (0, 66, 119, 116)))


class Saying(Around):
    """A short message is about the screen that is open, and never lies on what is being used."""
    HINT = "A press sends it. Hold to change it."

    def refused(self, *keys):
        self.screen.services["Radio"].refuses["step"] = "The radio is busy."
        self.screen.press(*keys, "fst")
        self.says("The radio is busy.")

    def test_it_goes_with_its_screen(self):
        self.screen.tell("Sound", "messages", MESSAGES)
        for how, key in (("hold", "f1"), ("hold", "msg"), ("hold", "key"), ("press", "app"), ("press", "dfn"),
                         ("press", "gen")):
            with self.subTest(how + " " + key):
                self.refused("msg")
                getattr(self.screen, how)(key)
                self.says()
                self.screen.press("gen", "gen")

    def test_the_hint_of_the_messages(self):
        self.screen.tell("Sound", "messages", MESSAGES)
        self.screen.press("msg")
        self.says(self.HINT)
        self.screen.hold("f1")
        self.is_open("message")
        self.says()

    def test_another_page_of_settings(self):
        self.setting(display__last_app="settings")
        self.screen.press("app", "knob")
        self.refused("f1")
        self.screen.press("f2")
        self.says()

    def test_what_the_same_press_said_stays(self):
        self.setting(display__last_app="memories")
        self.screen.press("app", "knob", "f1")  # Go to
        self.is_open("number_pad")
        self.screen.type("7.1")
        self.radio("chip", answering=False)
        self.screen.press("f5")
        self.says("The radio chip isn't answering.")

    def test_news_of_the_radio_stays(self):
        self.page("change", "tell", text="It went wrong.", kind="err")
        self.screen.press("app")
        self.says("It went wrong.")
        self.screen.press("knob")
        self.says("It went wrong.")

    def test_it_is_above_the_keys(self):
        """The whole pad, the box you type in and all keys look the same with a message as without."""
        def number_pad():
            self.f_inp()
            return 128

        def keyboard():
            self.screen.tell("Sound", "messages", MESSAGES)
            self.radio(mode="cw")
            self.screen.press("msg")
            self.screen.hold("f1")
            self.screen.press("knob")
            return 116

        for theme in "matrix", "xiegu", "1bit":
            for opened in number_pad, keyboard:
                with self.subTest(theme + " " + opened.__name__):
                    self.setting(display__theme=theme)
                    top = opened()
                    self.is_open(opened.__name__)
                    self.screen.passes(10_000)
                    before = self.screen.picture()
                    for words, kind in (("The radio can't tune there.", "warn"),
                                        ("The radio can't tune there, and this one is so long that it needs two "
                                         "lines on the screen.", "err")):
                        self.page("change", "tell", text=words, kind=kind)
                        now = self.screen.picture()
                        self.assertTrue(self.same(before, now, (0, top, 800, 480)))
                        self.assertFalse(self.same(before, now, (0, 0, 800, top)))
                    self.screen.passes(10_000)
                    self.screen.press("gen", "gen")

    def test_the_step_is_said_in_an_app_too(self):
        self.setting(display__last_app="memories")
        self.screen.press("app", "knob", "fst")
        self.asked(("change", "set", {"display.last_app": "memories"}), ("listen", "step", {"by": 1}))
        self.radio(step_hz=500)
        self.says("Step 500 Hz")


class StopWorks(Around):
    """A button that says Stop, and Esc while something is sent, work while the buttons are locked."""

    def setUp(self):
        super().setUp()
        self.screen.tell("Sound", "messages", MESSAGES)
        self.screen.press("msg")
        self.screen.passes(10_000)
        self.radio(locked=True)
        self.screen.asks()

    def message(self, state, n=1):
        self.screen.tell("Sound", "state", message=state and {"n": n, "state": state, "left_s": 3})
        self.screen.asks()

    def test_escape(self):
        for state in "sending", "waiting":
            with self.subTest(state):
                self.message(state, 2)
                self.screen.press("escape")
                self.asked(("send", "message_stop", {}))
                self.says()
        self.message(None)
        self.screen.press("escape")
        self.asked()
        self.says("Locked. Hold FST to unlock.")

    def test_escape_does_not_close_the_screen(self):
        self.radio(locked=False)
        self.screen.hold("msg")
        self.is_open("messages")
        self.message("sending")
        self.screen.press("gen", "msg")
        self.screen.press("escape")
        self.asked(("send", "message_stop", {}))

    def test_as_the_finger_comes_down(self):
        self.message("sending")
        self.screen.down("f1")
        self.asked(("send", "message_stop", {}))
        self.screen.passes(1500)  # and nothing more when it stays there
        self.screen.up("f1")
        self.asked()

    def test_the_button_does_nothing_right_after(self):
        self.radio(locked=False)
        self.message("sending")
        self.screen.press("f1")
        self.asked(("send", "message_stop", {}))
        self.message(None)
        self.screen.passes(400)
        self.screen.down("f1")  # too soon, however long the finger stays
        self.screen.passes(300)
        self.screen.up("f1")
        self.asked()
        self.screen.press("f1")
        self.asked(("send", "message_send", {"n": 1}))

    def test_whatever_is_on_the_button_then(self):
        self.radio(locked=False)
        self.message("sending")
        self.screen.press("f1")
        self.asked(("send", "message_stop", {}))
        self.message(None)
        self.radio(locked=False, mode="cw")  # now it's the one in Morse
        self.screen.asks()
        self.screen.press("f1")
        self.asked()
        self.screen.passes(500)
        self.screen.press("f1")
        self.asked(("send", "message_send", {"n": 1}))

    def test_escape_in_another_app(self):
        """No button says Stop there, and a message goes on all the same."""
        for locked in False, True:
            for state in "sending", "waiting":
                with self.subTest(state, locked=locked):
                    self.radio(locked=False)
                    self.opens("broadcasts")
                    self.message(state, 2)
                    self.radio(locked=locked)
                    self.screen.asks()
                    self.screen.press("escape")
                    self.asked(("send", "message_stop", {}))
                    self.assertEqual(self.shown()["app"], "broadcasts")  # it did nothing else
                    self.says("The message has stopped.")
        self.message(None)
        self.radio(locked=False)
        self.screen.press("escape")
        self.assertNotEqual(self.shown()["app"], "broadcasts")
        self.asked()

    def test_escape_under_a_question(self):
        self.radio(locked=False)
        self.message("sending")
        self.page("change", "code", kind="web", code="482916", name="Phone", seconds=120)
        self.screen.press("escape")  # meant for the message, whose Stop was there a moment ago
        self.says('Let a new device in | Type this at x6200.local on "Phone".')
        self.screen.passes(600)
        self.screen.press("escape")  # the question has it first
        self.says()
        self.asked()
        self.screen.press("escape")
        self.asked(("send", "message_stop", {}))

    def test_what_a_front_button_brought_is_meant(self):
        self.setting(display__last_app="memories")
        self.radio(locked=False)
        self.message("sending", 5)
        self.screen.press("f5")
        self.asked(("send", "message_stop", {}))
        self.screen.press("app", "knob", "f5")
        self.assertIn("memory_add", [action for _, action, _ in self.screen.asks()])

    def test_a_recording_in_playback(self):
        self.radio(locked=False)
        self.screen.press("gen", "knob")
        self.screen.tell("Sound", "state", message=None, recording={"file": "x.wav", "since": 1798676081})
        self.radio(locked=True)
        self.screen.asks()
        self.screen.press("f1")
        self.asked()
        self.screen.press("f2")
        self.asked(("listen", "record_stop", {}))


class LastMinute(Around):
    """The minute before the sleep timer switches the radio off."""
    WORDS = "Switching off in 1 minute. Press any button to stay on."

    def begins(self):
        self.screen.tell("System", "sleep", {"off_at": 1, "last_minute": True})
        self.page("change", "tell", text=self.WORDS, kind="warn")  # as System does
        self.says(self.WORDS)
        self.screen.asks()

    def ends(self):
        self.screen.tell("System", "sleep", {"off_at": None, "last_minute": False})
        self.says()
        self.screen.passes(1000)

    def test_a_touch_only_keeps_it_on(self):
        for name, deed in (("button", lambda: self.screen.press("f1")),
                           ("key", lambda: self.screen.press("band_up")),
                           ("held", lambda: self.screen.hold("fst")),
                           ("big", lambda: self.screen.turn("big", 2)),
                           ("outer", lambda: self.screen.turn("outer", 1)),
                           ("letter", lambda: self.screen.type("e"))):
            with self.subTest(name):
                self.begins()
                deed()
                self.assertEqual({one[1] for one in self.screen.asks()} - {"touched"}, {"stay_on"})
                self.ends()

    def test_what_also_works_in_the_dark(self):
        self.begins()
        self.screen.turn("volume", 1)
        asked = self.screen.asks()
        self.assertIn(("change", "stay_on", {}), asked)
        self.assertIn(("change", "set", {"radio.volume": 31}), asked)
        self.ends()
        self.begins()
        self.screen.down("talk")
        self.assertIn("start", [action for _, action, _ in self.screen.asks()])
        self.screen.up("talk")

    def test_the_next_press_works_again(self):
        self.begins()
        self.screen.press("band_up")
        self.ends()
        self.screen.asks()
        self.screen.press("band_up")
        self.asked(("listen", "band", {"by": 1}))

    def test_it_is_seen(self):
        self.setting(display__off_after_min=5, display__rain=False)
        self.screen.passes(5 * 60_000)
        self.screen.shows("dark", 0)
        self.begins()
        self.screen.shows("screen", 70)


class LeftAlone(Around):
    options = {"settings": {"display.rain_after_min": 5, "display.dim_after_min": 2, "display.off_after_min": 10,
                            "display.brightness": 70, "display.dim_to": 20}}

    def minutes(self, minutes):
        self.screen.passes(minutes * 60_000)

    def shows(self, what, light):
        self.screen.shows(what, light)

    def test_light_rain_and_dark(self):
        screen = self.screen.picture()
        self.shows("screen", 70)
        self.minutes(2)
        self.shows("screen", 20)
        self.minutes(3)
        self.shows("rain", 20)
        self.assertFalse(self.same(screen, self.screen.picture()))
        self.minutes(5)
        self.shows("dark", 0)
        self.assertEqual(self.screen.picture().getcolors(), [(800 * 480, (0, 0, 0))])
        self.screen.press("f1")
        self.shows("screen", 70)
        self.asked()  # it only woke it
        self.screen.press("f2")
        self.assertEqual(len(self.screen.asks()), 1)

    def test_while_it_is_only_dimmed_too(self):
        self.minutes(2)
        self.shows("screen", 20)
        self.page("change", "press", key="f2")  # the page doesn't know that it's dimmed
        self.assertEqual(len(self.screen.asks()), 1)
        for minutes in 2, 4:
            self.minutes(minutes)
            self.shows("screen", 20)
            self.screen.press("f2")
            self.asked()
            self.shows("screen", 70)
            self.screen.press("f2")
            self.assertEqual(len(self.screen.asks()), 1)

    def test_all_three_are_off_at_first(self):
        self.setting(display__dim_after_min=0, display__off_after_min=0, display__rain=False)
        self.minutes(24 * 60)
        self.shows("screen", 70)

    def test_the_first_turn_only_wakes_it(self):
        self.minutes(5)
        self.screen.turn("big", 3)
        self.shows("screen", 70)
        self.asked()
        self.screen.passes(600)
        self.screen.turn("big", 1)
        self.asked(("listen", "nudge", {"clicks": 1, "fast": True}))

    def test_talking_and_the_volume_work_at_once(self):
        self.minutes(5)
        self.screen.turn("volume", 1)
        self.asked(("change", "set", {"radio.volume": 31}))
        self.shows("screen", 70)
        self.minutes(5)
        self.screen.down("talk")
        self.asked(("send", "start", {"why": "talk", "sound": "mic", "hold_ms": 1000}))
        self.shows("screen", 70)
        self.screen.up("talk")

    def test_stop_works_at_once(self):
        messages = [{"n": 1, "name": "CQ", "text": "CQ", "seconds": 3, "recorded": 0, "repeat": True, "wait_s": 120}]
        self.screen.tell("Sound", "messages", messages)
        self.screen.press("msg")
        for minutes, shows in ((5, "rain"), (10, "dark")):
            with self.subTest(shows):
                self.screen.tell("Sound", "state", message={"n": 1, "state": "waiting", "left_s": 100})
                self.screen.asks()
                self.minutes(minutes)
                self.shows(shows, 20 if shows == "rain" else 0)
                self.screen.press("f1")
                self.asked(("send", "message_stop", {}))
                self.shows("screen", 70)
                self.screen.tell("Sound", "state", message={"n": 1, "state": "waiting", "left_s": 100})
                self.minutes(minutes)
                self.screen.tell("Sound", "state", message=None)
                self.screen.press("f1")  # it has ended meanwhile, so this only wakes the screen
                self.asked()
                self.shows("screen", 70)

    def test_what_has_to_be_seen(self):
        for service, what, on, off in [
                ("Radio", "state", {"sending": {"id": 7, "why": "talk", "by": "web", "name": "Phone"}}, {"sending": None}),
                ("Radio", "power", {"percent": 5}, {"percent": 80})]:
            with self.subTest(what):
                self.minutes(5)
                self.shows("rain", 20)
                self.screen.tell(service, what, **on)
                self.shows("screen", 70)
                self.minutes(30)
                self.shows("screen", 70)
                self.screen.tell(service, what, **off)
                self.minutes(4)
                self.shows("screen", 20)
        self.minutes(6)
        self.shows("dark", 0)
        self.page("change", "code", kind="web", code="482916", name="Phone", seconds=120)
        self.shows("screen", 70)

    def test_messages(self):
        self.minutes(5)
        self.page("change", "tell", text="Saved to Memories.", kind="ok")
        self.shows("rain", 20)
        self.page("change", "tell", text="It went wrong.", kind="err")
        self.shows("screen", 70)

    def test_listening_from_the_web_page_does_not_wake_it(self):
        self.minutes(5)
        self.radio(hz=7_100_000)
        self.shows("rain", 20)
        self.page("change", "press", key="am")  # but a press on the picture of this screen does
        self.shows("screen", 70)
        self.asked()

    def test_only_on_battery(self):
        self.setting(display__save_on_battery_only=True)
        self.radio("power", plugged_in=True)
        self.minutes(11)
        self.shows("rain", 70)
        self.radio("power", plugged_in=False)
        self.shows("dark", 0)

    def test_without_rain(self):
        self.setting(display__rain=False)
        self.minutes(9)
        self.shows("screen", 20)


class PowerButton(Around):
    """A short press makes the screen dark, until somebody touches the radio."""
    presses = 0

    def button(self):
        self.presses += 1
        self.screen.tell("Radio", "power_button", {"presses": self.presses})

    def test_dark_and_back(self):
        self.screen.shows("screen", 70)
        for name, touch in (("button", lambda: self.screen.press("f1")), ("itself", self.button),
                            ("big", lambda: self.screen.turn("big", 2)), ("letter", lambda: self.screen.type("e"))):
            with self.subTest(name):
                self.button()
                self.screen.shows("dark", 0)
                self.screen.passes(3_600_000)
                self.screen.shows("dark", 0)
                self.screen.asks()
                touch()
                self.screen.shows("screen", 70)
                self.asked()  # and nothing else
                self.screen.passes(1000)
                self.screen.shows("screen", 70)

    def test_from_the_rain(self):
        self.screen.passes(5 * 60_000)
        self.screen.shows("rain", 70)
        self.button()
        self.screen.shows("dark", 0)

    def test_stop_and_talking_always_work(self):
        self.screen.tell("Sound", "messages", MESSAGES)
        self.screen.press("msg")
        self.screen.tell("Sound", "state", message={"n": 1, "state": "sending", "left_s": 3})
        self.button()
        self.screen.shows("dark", 0)
        self.screen.asks()
        self.screen.press("f1")
        self.asked(("send", "message_stop", {}))
        self.screen.shows("screen", 70)
        self.screen.tell("Sound", "state", message=None)
        self.button()
        self.screen.asks()
        self.screen.down("talk")
        self.asked(("send", "start", {"why": "talk", "sound": "mic", "hold_ms": 1000}))
        self.screen.shows("screen", 70)
        self.screen.up("talk")

    def test_what_goes_on_meanwhile(self):
        """FT8 may send every half minute, and it stays dark. What has to be answered doesn't wait."""
        self.button()
        self.radio(sending={"id": 7, "why": "digital", "by": "digital", "name": None}, on_air=True)
        self.screen.shows("dark", 0)
        self.radio(sending=None, on_air=False)
        self.screen.shows("dark", 0)
        for name, seen in (
                ("hand microphone", {"sending": {"id": None, "why": "talk", "by": "radio", "name": None}}),):
            with self.subTest(name):
                self.radio(**seen)
                self.screen.shows("screen", 70)
                self.radio(sending=None)
        self.button()
        self.screen.shows("dark", 0)
        self.page("change", "code", kind="web", code="482916", name="Phone", seconds=120)
        self.screen.shows("screen", 70)

    def test_a_radio_that_restarts(self):
        """It counts from nothing again, and that's no press."""
        self.button()
        self.screen.press("f1")
        self.screen.shows("screen", 70)
        self.screen.stop("Radio")
        self.screen.start("Radio")
        self.screen.rest()
        self.screen.shows("screen", 70)
        self.presses = 0
        self.button()
        self.screen.shows("dark", 0)

    def test_the_last_minute_of_the_sleep_timer(self):
        self.screen.tell("System", "sleep", {"off_at": 1, "last_minute": True})
        self.screen.asks()
        self.button()  # "Press any button to stay on."
        self.asked(("change", "stay_on", {}))
        self.screen.shows("screen", 70)


class Alone(Around):
    options = {"without": ("Settings", "Stations", "Sound", "System", "Mcp")}

    def test_every_screen_without_a_single_service(self):
        self.f_inp()
        self.is_open("number_pad")
        self.screen.stop("Radio")
        self.screen.type("7.074")
        self.screen.press("f5")
        self.is_open("number_pad")  # nobody took it
        self.screen.press("f1")
        self.screen.hold("app")
        self.screen.hold("key")
        self.screen.press("msg")
        self.screen.hold("f1")
        self.screen.hold("volume")
        self.is_open("main")


if __name__ == "__main__":
    unittest.main(verbosity=2)
