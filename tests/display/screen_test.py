#!/usr/bin/env python3
"""What Display does with presses, turns, answers and trouble: screen_test.py DISPLAY PARTS [TEST]..."""

import sys
import unittest

import screen as s
from pretend import ox62

PROGRAM, PARTS = sys.argv.pop(1), sys.argv.pop(1)


class Test(unittest.TestCase):
    program, options = PROGRAM, {}

    def setUp(self):
        self.screen = s.Screen(self.program, **self.options)
        self.addCleanup(self.screen.close)
        self.web = ox62.Bus(self.screen.bus)
        self.addCleanup(self.web.close)
        self.screen.asks()

    def asked(self, *expected):
        self.assertEqual(self.screen.asks(), list(expected))

    def page(self, door, action, **args):
        """What the web page asks of Display."""
        answer = self.web.call("Display", door, action, args)
        self.screen.rest()
        return answer

    def shown(self):
        return self.web.look("Display", "state")

    def same(self, a, b, box=None):
        """Whether two pictures are the same, in a box of the screen."""
        if box:
            a, b = a.crop(box), b.crop(box)
        return s.difference(a, b) is None


class Keys(Test):
    def mode_after(self, key, mode, hz=14_200_000, held=False):
        self.screen.tell("Radio", "state", hz=hz, mode=mode)
        self.screen.asks()
        (self.screen.hold if held else self.screen.press)(key)
        (door, action, args), = self.screen.asks()
        self.assertEqual((door, action), ("listen", "mode"))
        return args["mode"]

    def test_ssb_held_is_digital_on_the_same_side(self):
        for mode, then in [("usb", "usb-d"), ("usb-d", "usb"), ("lsb", "lsb-d"), ("lsb-d", "lsb"), ("cw", "usb-d"),
                           ("am", "usb-d")]:
            with self.subTest(mode):
                self.assertEqual(self.mode_after("ssb", mode, held=True), then)

    def test_a_press_on_ssb_always_leaves_digital(self):
        for hz, usual, other in [(14_200_000, "usb", "lsb"), (7_100_000, "lsb", "usb")]:
            for mode, then in [("usb-d", usual), ("lsb-d", usual), (usual, other), (other, usual)]:
                with self.subTest(f"{mode} on {hz}"):
                    self.assertEqual(self.mode_after("ssb", mode, hz), then)

    def test_cw_and_am_fm(self):
        # Each row: the key, where the radio is, and the modes one press after another goes through.
        for key, hz, modes in [("cw", 14_050_000, ["usb", "cw", "cw-r", "cw"]),
                               ("am", 6_070_000, ["usb", "am", "fm", "sam", "am"]),
                               ("am", 98_500_000, ["usb", "wfm", "am", "fm", "sam", "wfm"])]:
            for before, after in zip(modes, modes[1:]):
                with self.subTest(f"{key} {before} {hz}"):
                    self.assertEqual(self.mode_after(key, before, hz), after)

    def test_the_radio_gets_what_its_keys_mean(self):
        for key, action, args in [("am", "mode", {"mode": "am"}), ("cw", "mode", {"mode": "cw"}),
                                  ("ssb", "mode", {"mode": "lsb"}), ("ab", "vfo", {"use": "other"}),
                                  ("fst", "step", {"by": 1}), ("band_up", "band", {"by": 1}),
                                  ("band_down", "band", {"by": -1})]:
            with self.subTest(key):
                self.screen.press(key)
                self.asked(("listen", action, args))

    def test_from_another_mode_ssb_begins_with_the_usual_side(self):
        for hz, mode in [(14_074_000, "usb"), (7_100_000, "lsb"), (3_700_000, "lsb"), (5_505_000, "lsb"),
                         (144_300_000, "usb")]:
            with self.subTest(hz):
                self.screen.tell("Radio", "state", hz=hz, mode="cw")
                self.screen.press("ssb")
                self.asked(("listen", "mode", {"mode": mode}))

    def test_held_keys(self):
        self.screen.hold("ab")
        self.asked(("listen", "vfo", {"copy": True}))
        self.screen.hold("fst")
        self.asked(("listen", "lock", {"on": True}))
        self.screen.hold("atu")
        self.asked(("send", "tune_atu", {}))

    def test_a_key_with_a_hold_waits_until_it_comes_up(self):
        self.screen.down("fst")
        self.asked()
        self.screen.passes(990)
        self.asked()
        self.screen.up("fst")
        self.asked(("listen", "step", {"by": 1}))
        self.screen.down("fst")
        self.screen.passes(1010)
        self.asked(("listen", "lock", {"on": True}))
        self.screen.passes(5000)
        self.screen.up("fst")
        self.asked()

    def test_band_repeats(self):
        self.screen.down("band_up")
        self.asked(("listen", "band", {"by": 1}))
        self.screen.passes(480)
        self.asked()
        self.screen.passes(30)
        self.asked(("listen", "band", {"by": 1}))
        self.screen.passes(300)
        self.asked(("listen", "band", {"by": 1}))
        self.screen.up("band_up")
        self.screen.passes(1000)
        self.asked()

    def test_the_big_knob_tunes(self):
        self.screen.turn("big", 3)
        self.asked(("listen", "nudge", {"clicks": 3, "fast": True}))
        self.screen.turn("big", -1)
        self.asked(("listen", "nudge", {"clicks": -1, "fast": True}))

    def test_locked(self):
        self.screen.tell("Radio", "state", locked=True)
        before = self.screen.picture()
        self.screen.turn("big", 1)
        self.screen.press("band_up", "am", "f1")
        self.asked()
        self.assertFalse(self.same(before, self.screen.picture(), (200, 300, 600, 345)))  # it says how to unlock
        self.screen.hold("fst")
        self.asked(("listen", "lock", {"on": False}))

    def test_a_card_does_not_keep_it_locked(self):
        self.screen.tell("Radio", "state", locked=True)
        self.page("change", "code", kind="web", code="481502", name="Phone", seconds=120)
        self.screen.press("fst", "f1")
        self.asked()
        self.screen.hold("fst")
        self.asked(("listen", "lock", {"on": False}))

    def test_fst_says_the_new_step(self):
        self.screen.press("fst")
        self.screen.tell("Radio", "state", step_hz=500)
        self.screen.says("Step 500 Hz")
        self.screen.press("fst", "fst")
        for step in (1000, 5000):
            self.screen.tell("Radio", "state", step_hz=step)
        self.screen.says("Step 5 kHz")
        self.screen.passes(1990)
        self.screen.says("Step 5 kHz")
        self.screen.passes(20)
        self.screen.says()
        self.screen.tell("Radio", "state", step_hz=100, mode="cw")  # another mode has its own
        self.screen.says()

    def test_volume_knob(self):
        self.screen.turn("volume", 5)
        self.asked(("change", "set", {"radio.volume": 35}))
        self.screen.press("volume")
        self.screen.turn("volume", 200)
        self.asked(("change", "set", {"radio.squelch": 100}))
        self.screen.press("volume")
        self.screen.turn("volume", -1)
        self.asked(("change", "set", {"radio.rf_gain": 99}))
        self.screen.press("volume")
        self.screen.turn("volume", -1)
        self.asked(("change", "set", {"radio.volume": 34}))
        self.screen.hold("volume")
        self.asked(("change", "set", {"mcp.on": False}))


class HandMicrophone(Test):
    def key(self, name, ms=0):
        self.screen.services["Radio"].tell("mic_key", {"key": name, "down": True})
        self.screen.rest()
        if ms:
            self.screen.passes(ms)
        self.screen.services["Radio"].tell("mic_key", {"key": name, "down": False})
        self.screen.rest()

    def test_its_keys(self):
        for name, asked in [("f1", ("change", "set", {"radio.pre": True})), ("f2", ("change", "set", {"radio.nr": True})),
                            ("f3", ("listen", "filter", {"preset": 2})), ("a_b", ("listen", "vfo", {"use": "other"})),
                            ("band_up", ("listen", "band", {"by": 1})),
                            ("up", ("listen", "nudge", {"clicks": 1, "fast": True})),
                            ("volume_down", ("change", "set", {"radio.volume": 28}))]:
            with self.subTest(name):
                self.key(name)
                self.asked(asked)
        self.key("nw")
        self.asked()

    def test_a_number_goes_to_the_band_printed_on_it(self):
        def number(key, band):
            for down in True, False:
                self.screen.services["Radio"].tell("mic_key", {"key": key, "band": band if down else "", "down": down})
                self.screen.rest()

        number("4", "40m")
        self.asked(("listen", "band", {"name": "40m"}))
        number("0", "")  # the older microphone's, for 2 m
        self.asked()
        # Among the Morse a keyboard's letter opens Chat, and a number from here doesn't.
        self.screen.tell("Radio", "state", hz=7_020_000, mode="cw", bands_part="cw")
        number("dot", "10m")
        self.asked(("listen", "band", {"name": "10m"}))
        self.assertIsNone(self.shown()["app"])
        # Where you type a frequency it's a number, also one that doesn't fit any more.
        self.key("f_inp")
        for _ in range(12):
            number("4", "40m")
        self.asked()

    def test_mode_and_memories(self):
        for mode, then in [("lsb", "usb"), ("usb", "cw"), ("usb-d", "cw"), ("cw", "cw-r"), ("cw-r", "am"), ("am", "sam"),
                           ("sam", "fm"), ("fm", "lsb"), ("wfm", "lsb")]:
            with self.subTest(mode):
                self.screen.tell("Radio", "state", mode=mode)
                self.screen.asks()
                self.key("mode")
                self.asked(("listen", "mode", {"mode": then}))
        self.key("f_inp")
        self.key("vm")  # what you're typing stays there
        self.assertEqual(self.shown()["app"], "number_pad")
        self.screen.press("app")
        self.key("vm")
        self.assertEqual(self.shown()["app"], "memories")

    def test_jobs_of_your_own(self):
        self.screen.services["Settings"].tell("settings", {"mic.f1_held": "cq", "mic.f1": "mute", "mic.up_down": "memories"})
        self.screen.rest()
        self.key("f1", 500)
        self.asked(("listen", "mute", {"on": True}))
        self.key("f1", 1100)
        self.asked(("send", "message_send", {"n": 1}))
        self.key("up")
        self.asked(("listen", "tune", {"hz": 7_074_000, "mode": "usb-d"}))


class Talking(Test):
    def test_only_while_it_is_held(self):
        self.screen.down("talk")
        self.asked(("send", "start", {"why": "talk", "sound": "mic", "hold_ms": 1000}))
        self.screen.passes(310)
        self.asked(("send", "hold", {"id": 1}))
        self.screen.up("talk")
        self.asked(("send", "stop", {"id": 1}))
        self.screen.passes(2000)
        self.asked()

    def test_press_to_start_and_to_stop(self):
        self.screen.services["Settings"].tell("settings", {"transmit.talk": "press"})
        self.screen.rest()
        self.screen.press("talk")
        self.asked(("send", "start", {"why": "talk", "sound": "mic", "hold_ms": 1000}))
        self.screen.tell("Radio", "state", sending={"why": "talk", "by": "ox62-display", "name": "", "since": 0})
        self.screen.press("talk")
        self.asked(("send", "stop", {"id": 1}))

    def test_two_quick_presses_start_and_stop(self):
        self.screen.services["Settings"].tell("settings", {"transmit.talk": "press"})
        self.screen.rest()
        self.screen.at_once("Radio", "state", self.screen.services["Radio"].looks["state"], "press talk", "press talk")
        self.assertEqual([action for _, action, _ in self.screen.asks()], ["start", "stop"])
        self.screen.passes(2000)
        self.asked()

    def test_after_a_no_the_next_press_starts(self):
        self.screen.services["Settings"].tell("settings", {"transmit.talk": "press"})
        self.screen.rest()
        self.screen.services["Radio"].refuses["start"] = "The battery is empty."
        self.screen.press("talk")
        self.screen.says("The battery is empty.")
        del self.screen.services["Radio"].refuses["start"]
        self.screen.press("talk")
        self.screen.asks()
        self.screen.services["Radio"].refuses["hold"] = "3 minutes is the limit. Press again."
        self.screen.passes(310)
        self.asked(("send", "hold", {"id": 1}))
        self.screen.passes(2000)
        self.asked()  # it's over, so there is nothing more to hold
        self.screen.press("talk")
        self.assertEqual([action for _, action, _ in self.screen.asks()], ["start"])

    def test_a_headset_that_goes_away_ends_it(self):
        for talk in ("hold", "press"):
            with self.subTest(talk):
                self.screen.services["Settings"].tell("settings", {"transmit.talk": talk})
                self.screen.tell("Sound", "state", headset_mic=True)
                self.screen.down("talk")
                if talk == "press":
                    self.screen.up("talk")
                self.asked(("send", "start", {"why": "talk", "sound": "linux", "hold_ms": 1000}))
                self.screen.tell("Sound", "state", headset_mic=False)
                self.asked(("send", "stop", {"id": 1}))
                self.screen.says("The headset is gone, so sending stopped.")
                self.screen.tell("Sound", "state", headset_mic=True)
                self.screen.passes(2000)
                self.asked()
                self.screen.up("talk")
                self.asked()

    def test_a_headset_goes_with_sound(self):
        self.screen.tell("Sound", "state", headset_mic=True)
        self.screen.down("talk")
        self.screen.asks()
        self.screen.stop("Sound")
        self.screen.rest()
        self.asked(("send", "stop", {"id": 1}))

    def test_a_message_that_goes_out_only_ends(self):
        for talk in ("hold", "press"):
            with self.subTest(talk):
                self.screen.services["Settings"].tell("settings", {"transmit.talk": talk})
                self.screen.tell("Sound", "state", message={"n": 1, "state": "sending", "left_s": 5})
                self.screen.tell("Radio", "state", sending={"id": 5, "why": "message", "by": "sound", "name": "", "since": 0})
                self.screen.press("talk")
                self.asked(("send", "message_stop", {}))

    def test_while_mcp_listens_the_first_press_only_ends_that(self):
        self.screen.press("escape")
        self.screen.tell("Radio", "state", borrowed={"by": "mcp", "why": "listening"}, hz=7_074_000)
        self.screen.asked.clear()
        self.screen.down("talk")
        self.assertEqual(self.screen.asked, [("listen", "touched", {})])
        self.screen.tell("Radio", "state", borrowed=None, hz=14_100_000)
        self.screen.passes(1000)
        self.screen.up("talk")
        self.asked()
        self.screen.down("talk")
        self.assertEqual([action for _, action, _ in self.screen.asks()], ["start"])
        self.screen.up("talk")

    def test_radio_says_no(self):
        self.screen.services["Radio"].refuses["start"] = "RX only is on."
        before = self.screen.picture()
        self.screen.down("talk")
        self.screen.passes(400)
        self.screen.up("talk")
        self.assertEqual([action for _, action, _ in self.screen.asks()], ["start"])
        self.assertFalse(self.same(before, self.screen.picture(), (200, 300, 600, 345)))

    def test_a_touch_only_stops_the_web_page(self):
        self.screen.tell("Radio", "state", sending={"why": "talk", "by": "ox62-web", "name": "Phone", "since": 0})
        self.screen.asked.clear()
        self.screen.turn("big", 1)
        self.screen.press("band_up")
        self.asked()

    def web_sends(self, on):
        phone = {"id": 7, "why": "talk", "by": "web", "name": "Phone", "since": 0}
        self.screen.tell("Radio", "state", sending=phone if on else None)

    def test_the_rest_of_that_touch_does_nothing(self):
        for key in ("app", "fst", "atu", "ab", "volume", "band_up", "talk"):
            with self.subTest(key):
                self.web_sends(True)
                self.screen.down(key)
                self.web_sends(False)
                self.screen.passes(2000)
                self.screen.up(key)
                self.asked()
                self.assertEqual(self.shown()["screen"], "main")
        self.screen.press("band_up")
        self.asked(("listen", "band", {"by": 1}))
        self.web_sends(True)
        self.screen.turn("big", 1)
        self.web_sends(False)
        self.screen.passes(100)
        self.screen.turn("big", 5)
        self.asked()
        self.screen.passes(500)
        self.screen.turn("big", 1)
        self.asked(("listen", "nudge", {"clicks": 1, "fast": True}))

    def test_radio_hears_of_that_touch_at_once(self):
        self.screen.turn("big", 1)
        self.web_sends(True)
        self.screen.asked.clear()
        self.screen.turn("big", 1)  # the last one was just now
        self.assertEqual(self.screen.asked, [("listen", "touched", {})])

    def test_a_letter_only_stops_the_web_page_too(self):
        self.screen.press("app")
        self.web_sends(True)
        self.screen.asked.clear()
        self.screen.type("a")
        self.assertEqual(self.screen.asked, [("listen", "touched", {})])


class WebPage(Test):
    def test_rx_only_goes_off_at_the_radio_only(self):
        self.screen.services["Settings"].tell("settings", {"transmit.rx_only": True})
        self.screen.press("app")
        self.screen.asks()
        self.page("change", "press", key="f5")
        self.asked()
        self.screen.says("Change this at the radio.")
        self.screen.press("f5")
        self.asked(("change", "set", {"transmit.rx_only": False}))
        self.page("change", "press", key="f5")
        self.asked(("change", "set", {"transmit.rx_only": True, "user": "ox62-web"}))

    def test_it_is_not_locked(self):
        self.screen.tell("Radio", "state", locked=True)
        self.page("change", "press", key="app")
        self.assertEqual(self.shown()["screen"], "apps")
        self.page("change", "turn", knob="volume", clicks=5)
        self.asked(("change", "set", {"radio.volume": 35, "user": "ox62-web"}))

    def test_a_press_through_change_never_sends(self):
        self.screen.services["Settings"].tell("settings", {"web.transmit": "away"})
        self.screen.rest()
        self.page("change", "press", key="atu", how="hold")
        self.asked()
        with self.assertRaises(ox62.Refused):
            self.page("change", "press", key="talk", how="press")
        self.page("change", "press", key="fst", how="press")
        self.asked(("listen", "step", {"by": 1}))

    def test_a_press_through_send(self):
        with self.assertRaises(ox62.Refused):  # Transmit is off on a new radio
            self.page("send", "press", key="atu", how="hold", name="Phone")
        self.asked()
        self.screen.services["Settings"].tell("settings", {"web.transmit": "home"})
        self.screen.rest()
        self.page("send", "press", key="atu", how="hold", name="Phone")
        [(door, action, args)] = self.screen.asks()
        self.assertEqual((door, action, args["name"]), ("send", "tune_atu", "Phone"))
        self.assertTrue(args["user"])
        with self.assertRaises(ox62.Refused):
            self.page("send", "press", key="talk", how="press", name="Phone")
        self.asked()

    def test_what_a_page_changes_is_said_to_be_the_pages(self):
        """Settings and System say no to it where only whoever is at the radio may change something."""
        def changed():
            return [args for door, _, args in self.screen.asks() if door == "change"]
        self.screen.press("atu")
        [mine] = changed()
        self.assertNotIn("user", mine)
        self.page("change", "press", key="atu", how="press")
        [pages] = changed()
        self.assertEqual(pages["user"], "ox62-web")
        self.screen.press("atu")
        [mine] = changed()
        self.assertNotIn("user", mine)

    def test_the_page_does_not_count_as_a_touch(self):
        self.screen.asked.clear()
        self.page("change", "turn", knob="big", clicks=2)
        self.assertEqual(self.screen.asked, [("listen", "nudge", {"clicks": 2, "fast": True})])

    def test_nonsense(self):
        for action, args in [("press", {"key": "power"}), ("turn", {"knob": "left", "clicks": 1})]:
            with self.assertRaises(ox62.Refused):
                self.page("change", action, **args)
        for action, args in [("press", {}), ("press", {"key": 5}), ("turn", {"knob": "big", "clicks": "many"}),
                             ("tell", {"text": None}), ("code", {"code": "123456"})]:
            with self.assertRaises(ox62.Failed):
                self.page("change", action, **args)
        self.page("change", "turn", knob="outer", clicks=-(2**31))
        self.page("change", "tell", text="\u0000\x1b[31m \U0001f600 " + "W" * 5000, kind="shout")
        self.asked()

    def test_state_follows(self):
        self.assertEqual(self.shown(), {"screen": "main", "app": None})
        self.screen.press("app")
        self.assertEqual(self.shown(), {"screen": "apps", "app": "apps"})
        self.screen.press("app")
        self.assertEqual(self.shown(), {"screen": "main", "app": None})


class Levels(Test):
    options = {"settings": {"display.last_app": "memories"}}

    def test_app_and_the_front_buttons(self):
        self.screen.press("app", "knob")
        self.assertEqual(self.shown()["app"], "memories")
        self.screen.press("app")
        self.assertEqual(self.shown()["app"], "apps")
        self.screen.press("knob", "gen")
        self.assertEqual(self.shown()["screen"], "main")
        self.screen.press("app", "knob", "escape")
        self.assertEqual(self.shown()["screen"], "main")

    def test_the_menu_only_has_what_is_built(self):
        for clicks in (-50, 50):
            self.screen.press("app")
            self.screen.turn("outer", clicks)
            self.screen.press("knob")
            self.assertNotIn(self.shown()["app"], (None, "apps"))
            self.screen.press("gen")

    def test_the_menu_pages(self):
        self.screen.press("app")
        self.screen.turn("outer", -50)
        first = self.screen.picture()
        pages = 0  # those with an app that is built
        while not pages or not self.same(first, self.screen.picture()):
            self.screen.press("f1")
            pages += 1
            self.assertLess(pages, 3)
        for _ in range(pages - 1):
            self.screen.press("f1")
        self.screen.turn("outer", 50)
        self.screen.press("f1")
        self.assertTrue(self.same(first, self.screen.picture()))


class Choosing(Test):
    program = PARTS

    def test_the_middle_button_is_the_double_knob(self):
        self.screen.type("4")
        for key in ("knob", "f3"):
            self.screen.press(key)
            self.asked(("listen", "tune", {"hz": 254_955_000}))
            self.screen.turn("outer", -1)
            self.screen.press(key)
            self.asked(("listen", "tune", {"hz": 254_945_000}))
            self.screen.turn("outer", 1)


    def test_a_lone_button_is_on_the_left(self):
        self.screen.type("u")
        self.screen.press("f1")
        self.screen.says("N0CALL/12")
        self.screen.turn("outer", 1)
        self.screen.press("f3")  # nothing is there
        self.screen.says("N0CALL/12")
        self.screen.press("knob")
        self.screen.says("N0CALL/11")

    def test_nobody_is_chosen_yet(self):
        self.screen.type("b")
        for key in "f1", "knob":
            self.screen.press(key)
            self.screen.says("Choose first.")
            self.screen.passes(6100)


class StopOnACard(Test):
    program = PARTS

    def test_it_works_while_locked(self):
        for key in "f1", "escape":
            with self.subTest(key):
                self.screen.type("6")
                self.screen.tell("Radio", "state", locked=True)
                self.screen.press(key)
                self.screen.says("Stopped.")
                self.screen.tell("Radio", "state", locked=False)
                self.screen.press("escape")


class Gliding(Test):
    """How the others make room when a row or a line comes in: maps/ui-parts.md, "Lists glide"."""
    program = PARTS
    HIGH, TOP = 29, 173  # of a row, of the list
    ACROSS = (16, 768)   # without the mark that says where you are in the list

    def opened(self, sheet):
        self.screen.glides()
        self.screen.type(sheet)

    def rows(self, picture, first=0, last=6):
        (left, right), top, foot = self.ACROSS, self.TOP + first * self.HIGH, self.TOP + (last + 1) * self.HIGH
        return picture.crop((left, top, right, foot))

    def below(self, now, end, first=0, last=6):
        """How many dots these rows are under their place at the end. Above it is less than 0."""
        now, end = self.rows(now, first, last), self.rows(end, first, last)
        w, h = now.size
        for dots in sorted(range(-h + self.HIGH, h - self.HIGH + 1), key=abs):
            up, down = max(-dots, 0), max(dots, 0)
            if self.same(now.crop((0, down, w, h - up)), end.crop((0, up, w, h - down))):
                return dots
        self.fail("These rows are nowhere")

    def way(self, letter):
        """Pictures at 0, 100 and 200 ms after it, and long after."""
        self.screen.type(letter)
        pictures = [self.screen.picture()]
        for ms in 100, 100, 1000:
            self.screen.passes(ms)
            pictures.append(self.screen.picture())
        return pictures

    def ways(self, letter):
        *now, end = self.way(letter)
        return [self.below(one, end) for one in now]

    def test_one_row(self):
        for theme in "matrix", "xiegu", "1bit":
            with self.subTest(theme):
                self.screen.tell("Settings", "settings", **{"display.theme": theme})
                self.opened("b")
                before = self.screen.picture()
                pictures = self.way("a")
                self.assertTrue(self.same(before, pictures[0], (16, 173, 768, 376)))
                self.assertEqual([self.below(one, pictures[-1]) for one in pictures[:3]], [self.HIGH, 6, 0])
                self.screen.press("escape")

    def test_where_the_newest_is_at_the_top(self):
        self.opened("u")
        self.assertEqual(self.ways("a"), [-self.HIGH, -6, 0])

    def test_three_rows_soon_after_each_other(self):
        self.opened("b")
        places = []
        for _ in range(3):
            self.screen.type("a")
            places.append(self.screen.picture())
            self.screen.passes(50)
        places.append(self.screen.picture())
        self.screen.passes(170)
        almost = self.screen.picture()
        self.screen.passes(1000)
        end = self.screen.picture()
        self.assertTrue(self.same(self.rows(almost), self.rows(end)))
        # Each goes on from where they were: 29 dots more, and none of them jumps.
        self.assertEqual([self.below(one, end) for one in places[2:]], [50, 25])
        self.screen.type("a")
        self.assertEqual(self.below(self.screen.picture(), end, 0, 5), 0)

    def test_a_row_between_the_others(self):
        self.opened("b")
        before = self.screen.picture()
        start, half, done, end = self.way("m")
        self.assertTrue(self.same(self.rows(before), self.rows(start)))
        self.assertEqual([self.below(one, end, 0, 2) for one in (start, half, done)], [self.HIGH, 6, 0])
        for one in start, half, done:
            self.assertEqual(self.below(one, end, 4, 6), 0)
        gap = lambda picture: self.rows(picture, 3, 3).crop((0, 6, 752, self.HIGH))
        self.assertTrue(self.same(gap(half), gap(end)))
        self.assertFalse(self.same(gap(start), gap(end)))

    def test_a_row_that_goes(self):
        self.opened("u")
        start, half, done, end = self.way("d")
        self.assertEqual([self.below(one, end, 3, 6) for one in (start, half, done)], [self.HIGH, 6, 0])
        self.assertEqual(self.below(start, end, 0, 2), 0)

    def test_while_scrolled_back(self):
        self.opened("b")
        self.screen.turn("outer", -4)  # the first click takes the lowest one
        for letter in "al":
            before = self.screen.picture()
            for one in self.way(letter):
                self.assertTrue(self.same(self.rows(before), self.rows(one)))
        self.screen.press("knob")
        self.screen.says("N0CALL/12")

    def test_past_the_last_row_it_follows_again(self):
        self.opened("b")
        self.screen.turn("outer", 1)
        self.screen.type("a")
        self.screen.press("knob")
        self.screen.says("N0CALL/12")
        self.screen.turn("outer", 1)
        self.screen.turn("outer", 1)
        self.screen.passes(7000)
        self.screen.press("knob")
        self.screen.says("Choose first.")
        self.screen.passes(7000)
        self.assertEqual(self.ways("a"), [self.HIGH, 6, 0])

    def test_what_is_chosen_stays_where_it_is(self):
        self.opened("u")
        self.screen.turn("outer", 1)
        self.screen.turn("outer", 1)
        before = self.screen.picture()
        for one in self.way("a"):
            self.assertTrue(self.same(self.rows(before), self.rows(one)))
        self.screen.press("knob")
        self.screen.says("N0CALL/10")

    def test_over_the_very_first_one_the_newest_comes_in(self):
        self.opened("u")
        self.screen.press("knob")
        self.screen.says("N0CALL/12")
        self.screen.turn("outer", 1)
        self.screen.turn("outer", -1)
        self.screen.type("a")
        self.screen.passes(200)
        self.screen.press("knob")
        self.screen.says("N0CALL/12")  # chosen, so it's still the same one, a row further down
        self.screen.turn("outer", -1)
        self.screen.press("knob")
        self.screen.says("N0CALL/13")

    def test_the_ring_never_waits(self):
        self.opened("u")
        self.screen.turn("outer", 6)
        self.screen.turn("outer", 1)
        first = self.screen.picture()
        self.screen.press("knob")
        self.screen.says("N0CALL/5")
        self.screen.passes(50)
        self.screen.turn("outer", 1)
        second = self.screen.picture()
        self.screen.press("knob")
        self.screen.says("N0CALL/4")
        self.screen.passes(400)
        end = self.screen.picture()
        self.assertEqual(self.below(second, end, 0, 5), 14 + self.HIGH)
        self.screen.turn("outer", -1)
        self.assertTrue(self.same(self.rows(first, 2, 5), self.rows(self.screen.picture(), 0, 3)))

    def test_fifty_at_once_and_another_order(self):
        for sheet in "bu":
            for letter in "fo":
                with self.subTest(sheet + letter):
                    self.opened(sheet)
                    self.assertEqual(self.ways(letter), [0, 0, 0])
                    self.screen.press("escape")

    def test_the_oldest_ones_go(self):
        self.opened("b")
        self.assertEqual(self.ways("l"), [self.HIGH, 6, 0])

    def test_nothing_is_drawn_once_it_stands_still(self):
        self.opened("b")
        self.screen.type("na")
        self.screen.passes(100)
        self.screen.type("n")
        with self.assertRaises(RuntimeError):
            self.screen.says("0")
        self.screen.passes(100)
        self.screen.type("n")
        self.screen.passes(5000)
        self.screen.type("n")
        self.screen.says("0")

    def test_it_ends_in_time_when_the_radio_is_busy(self):
        self.opened("b")
        self.screen.type("a")
        self.screen.passes(200)  # with no picture on the way
        now = self.screen.picture()
        self.screen.passes(1000)
        self.assertTrue(self.same(now, self.screen.picture(), (0, 120, 800, 480)))

    def test_text(self):
        """Six lines of 24 dots; four are there at first."""
        box = (180, 204, 620, 348)

        def down(now, end):
            now, end = now.crop(box), end.crop(box)
            for dots in range(0, 97):
                if self.same(now.crop((0, dots, 440, 144)), end.crop((0, 0, 440, 144 - dots))):
                    return dots
            self.fail("This text is nowhere")

        self.opened("w")
        for letter, places in (("a", [0, 0, 0]), ("a", [0, 0, 0]), ("a", [24, 5, 0]), ("l", [24, 5, 0]),
                               ("c", [0, 0, 0]), ("f", [0, 0, 0]), ("o", [0, 0, 0])):
            with self.subTest(letter):
                *now, end = self.way(letter)
                self.assertEqual([down(one, end) for one in now], places)


class Memories(Test):
    options = {"settings": {"display.last_app": "memories"}}

    def setUp(self):
        super().setUp()
        self.screen.press("app", "knob")
        self.screen.asks()

    def test_opens_on_the_one_the_radio_is_on(self):
        self.screen.press("knob")
        self.asked(("listen", "tune", {"hz": 14_100_000, "mode": "usb"}))

    def test_a_press_is_for_what_was_just_turned_to(self):
        self.screen.turn("outer", 1)
        self.screen.press("knob")
        second = self.screen.asks()
        self.screen.turn("outer", -1)
        self.screen.at_once("Radio", "nothing", None, "turn outer 1", "press knob")  # as when Display was busy
        self.asked(*second)

    def test_the_middle_button_plays_the_chosen_one(self):
        self.screen.turn("outer", -9)
        self.screen.press("f3")
        self.asked(("listen", "tune", {"hz": 8_957_000, "mode": "usb"}))
        self.assertEqual(self.shown()["app"], "memories")

    def test_moving_one(self):
        self.screen.press("f2")  # Edit
        self.screen.turn("outer", -1)
        self.asked(("change", "memory_move", {"id": 9, "to": 2}))
        self.screen.press("f4", "f5")  # not now
        self.asked()
        self.screen.turn("outer", -5)
        self.asked(("change", "memory_move", {"id": 9, "to": 1}))
        self.screen.press("f3")  # Put here
        self.asked()
        self.screen.turn("outer", 1)
        self.screen.press("knob")
        self.asked(("listen", "tune", {"hz": 8_957_000, "mode": "usb"}))

    def test_edit_twice_leaves_it_where_it_is(self):
        self.screen.press("f2", "f2")
        self.screen.turn("outer", -1)
        self.asked()
        self.screen.press("f3")
        self.assertEqual([a for _, a, _ in self.screen.asks()], ["tune"])

    def test_renaming(self):
        self.screen.press("f2", "f1")
        self.screen.type("x")
        self.screen.press("enter")
        ((door, action, args),) = self.screen.asks()
        self.assertEqual((door, action, args["id"]), ("change", "memory_change", 9))
        self.assertTrue(args["name"].endswith("x"))
        self.screen.turn("outer", -1)  # still editing
        self.asked(("change", "memory_move", {"id": 9, "to": 2}))
        self.screen.press("f1", "app")  # given up
        self.asked()

    def test_going_to_a_frequency(self):
        self.screen.press("f1")
        self.screen.type("7.1")
        self.screen.press("enter")
        ((door, action, args),) = self.screen.asks()
        self.assertEqual((door, action, args["hz"]), ("listen", "tune", 7_100_000))
        self.assertEqual(self.shown()["app"], "memories")

    def test_deleting_asks_first(self):
        self.screen.press("f4", "f1")
        self.asked()
        self.screen.press("f4", "app")  # also says no
        self.asked()
        self.assertEqual(self.shown()["app"], "memories")
        self.screen.press("f4", "f5")
        self.asked(("change", "memory_delete", {"id": 9}))

    def test_the_next_one_is_chosen_after_deleting(self):
        rows = self.screen.services["Settings"].looks["memories"]
        self.screen.turn("outer", -9)
        self.screen.press("f4", "f5")
        self.asked(("change", "memory_delete", {"id": rows[0]["id"]}))
        self.screen.tell("Settings", "memories", rows[1:])
        self.screen.press("knob")
        self.asked(("listen", "tune", {"hz": rows[1]["hz"], "mode": rows[1]["mode"]}))

    def test_somebody_else_moves_them(self):
        rows = self.screen.services["Settings"].looks["memories"]
        self.screen.turn("outer", -9)
        self.screen.tell("Settings", "memories", rows[1:] + rows[:1])
        self.screen.press("knob")
        self.asked(("listen", "tune", {"hz": rows[0]["hz"], "mode": rows[0]["mode"]}))

    def test_a_question_goes_with_its_screen(self):
        self.screen.press("f4")
        self.page("change", "press", key="gen")  # takes the question away
        self.page("change", "press", key="gen")
        self.screen.press("f5")
        self.asked(("listen", "memory_add", {"hz": 14_100_000, "mode": "usb"}))

    def test_a_turn_right_after_they_have_gone(self):
        some = [{"id": i, "hz": 5_000_000 + i, "mode": "usb", "name": "Name " * 40} for i in range(49)]
        for _ in range(10):
            self.screen.tell("Settings", "memories", some)
            self.screen.turn("outer", -50)
            self.screen.turn("outer", 30)
            self.screen.at_once("Settings", "memories", some[:2], "turn outer -9", "press knob")
            tuned = [args["hz"] for _, action, args in self.screen.asks() if action == "tune"]
            # The press may still have been before the news, on the row that was there.
            self.assertLessEqual(set(tuned), {5_000_021, 5_000_030, 5_000_000, 5_000_001})

    def test_saving(self):
        self.screen.press("f5")
        self.asked(("listen", "memory_add", {"hz": 14_100_000, "mode": "usb"}))
        self.screen.tell("Stations", "here", name="Shannon Volmet", kind="volmet")
        self.screen.press("f5")
        self.asked(("listen", "memory_add", {"hz": 14_100_000, "mode": "usb", "name": "Shannon Volmet"}))

    def test_the_one_that_was_saved_is_chosen(self):
        rows = self.screen.services["Settings"].looks["memories"]
        self.screen.tell("Radio", "state", hz=3_700_000, mode="lsb")
        self.screen.press("f5")
        self.screen.tell("Settings", "memories", rows + [{"id": 77, "hz": 3_700_000, "mode": "lsb", "name": "New"}])
        self.screen.press("f4", "f5")
        self.assertIn(("change", "memory_delete", {"id": 77}), self.screen.asks())

    def test_saving_one_that_is_there_already_chooses_it(self):
        self.screen.services["Settings"].refuses["memory_add"] = "Already in Memories, as Shannon Volmet."
        self.screen.tell("Radio", "state", hz=8_957_000, mode="usb")
        self.screen.press("f5", "f2")
        self.screen.turn("outer", 1)
        self.assertIn(("change", "memory_move", {"id": 4, "to": 2}), self.screen.asks())

    def test_one_that_could_not_be_saved_does_not_move_the_choice_later(self):
        self.screen.services["Settings"].refuses["memory_add"] = "Memories is full. Delete one first."
        self.screen.tell("Radio", "state", hz=3_700_000, mode="lsb")
        self.screen.press("f5")
        self.screen.says("Memories is full. Delete one first.")
        self.screen.asks()
        self.screen.tell("Radio", "state", hz=8_957_000, mode="usb")  # onto another memory, with the big knob
        self.screen.press("knob")
        self.asked(("listen", "tune", {"hz": 14_100_000, "mode": "usb"}))

    def test_none(self):
        self.screen.tell("Settings", "memories", [])
        self.screen.press("knob", "f2", "f3", "f4")
        self.screen.turn("outer", 1)
        self.asked()
        self.screen.press("f5")
        self.asked(("listen", "memory_add", {"hz": 14_100_000, "mode": "usb"}))

    def test_many_and_hostile_ones(self):
        rows = [{"id": i, "hz": 5_000_000 + i, "mode": "usb", "name": "Name " * 40} for i in range(20_000)]
        rows[3:6] = [None, {"id": "x", "hz": [], "mode": 7}, {"name": {"a": 1}}]

        def work(rows):  # of going from one end to the other
            self.screen.tell("Settings", "memories", rows)
            begin = self.screen.worked()
            for i in range(20):
                self.screen.turn("outer", 20_000 if i % 2 else -20_000)
            return self.screen.worked() - begin

        self.assertLess(work(rows), 5 * work(rows[:20]))
        for nonsense in ({"a": 1}, "text", None, [[[]]]):
            self.screen.services["Settings"].tell("memories", nonsense)
            self.screen.rest()
            self.screen.press("knob", "f4", "f1", "gen", "app", "knob")
        self.assertEqual(self.shown()["app"], "memories")


class Cards(Test):
    options = {"settings": {"display.theme": "xiegu"}}  # nothing in it moves with the clock

    def test_a_code(self):
        plain = self.screen.picture()
        self.page("change", "code", kind="web", code="481502", name="Phone", seconds=120)
        self.screen.press("band_up", "am")  # waits for an answer
        self.asked()
        self.screen.passes(119_000)
        self.assertFalse(self.same(plain, self.screen.picture(), (200, 150, 600, 400)))
        self.screen.passes(1500)
        self.assertTrue(self.same(plain, self.screen.picture(), (0, 116, 800, 480)))
        self.page("change", "code", kind="mcp", code="481502", name="Laptop", seconds=120)
        self.page("change", "code", kind="mcp", code="", name="", seconds=0)
        self.assertTrue(self.same(plain, self.screen.picture(), (0, 116, 800, 480)))
        for wrong in ("", "12345x", "123456789"):
            with self.assertRaises(ox62.Refused):
                self.page("change", "code", kind="web", code=wrong, name="", seconds=9)

    def test_a_message_goes_away_by_itself(self):
        plain = self.screen.picture()
        self.page("change", "tell", text="Saved.", kind="ok")
        self.screen.passes(2900)
        self.assertFalse(self.same(plain, self.screen.picture(), (0, 116, 800, 480)))
        self.screen.passes(200)
        self.assertTrue(self.same(plain, self.screen.picture(), (0, 116, 800, 480)))

    def test_a_screenshot_never_has_the_code(self):
        saved = []
        for code in ("481502", "777777"):
            self.page("change", "code", kind="web", code=code, name="Phone", seconds=120)
            self.screen.hold("gen")
            s.pretend.wait_for(lambda: self.web.look("Display", "pictures"), "no screenshot")
            [picture] = self.web.look("Display", "pictures")
            self.assertEqual((picture["hz"], picture["kind"]), (14_100_000, "screenshot"))
            saved.append(s.Image.open(self.screen.root / "data/ox62/screenshots" / picture["file"]).convert("RGB"))
            self.assertEqual(saved[-1].size, (800, 480))
            shown = self.screen.picture()
            self.assertFalse(self.same(saved[-1], shown, (200, 150, 600, 400)))
            for wrong in ("../" + picture["file"], "/etc/hostname", "", ".", "nothing.png"):
                with self.assertRaises((ox62.Refused, ox62.Failed)):
                    self.page("change", "picture_delete", file=wrong)
            self.page("change", "picture_delete", file=picture["file"])
            self.assertEqual(self.web.look("Display", "pictures"), [])
            self.screen.passes(4000)
        self.assertTrue(self.same(*saved, (120, 116, 680, 428)))


class Trouble(Test):
    def test_a_service_that_dies(self):
        before = self.screen.picture()
        self.screen.stop("Radio")
        self.screen.rest()
        self.assertTrue(self.same(before, self.screen.picture()))  # a restart isn't worth a flicker
        self.screen.press("band_up")
        self.screen.start("Radio")
        self.screen.rest()
        self.screen.tell("Radio", "state", hz=7_074_000)
        self.assertFalse(self.same(before, self.screen.picture(), (270, 70, 460, 112)))

    def test_values_that_make_no_sense(self):
        state = dict(self.screen.services["Radio"].looks["state"])
        for nonsense in (None, 5, "text", [], {}, {key: None for key in state}, {key: "x" for key in state},
                         {key: [1] for key in state}, {**state, "hz": 1e300, "span_hz": -1},
                         {**state, "hz": -5, "span_hz": 1e-9, "low_hz": 1e9, "step_hz": 3},
                         {**state, "sending": {"why": 1, "name": 2, "since": "x"}}):
            with self.subTest(nonsense):
                for what in ("state", "meter", "power", "chip"):
                    self.screen.services["Radio"].tell(what, nonsense)
                for what in ("here", "place"):
                    self.screen.services["Stations"].tell(what, nonsense)
                for what in ("network", "bluetooth", "clock", "gps", "sleep"):
                    self.screen.services["System"].tell(what, nonsense)
                self.screen.services["Mcp"].tell("state", nonsense)
                for centre, span in ((14_100_000, 96_000), (1e300, 96_000), (14_100_000, 1e-9), (-5, float("nan"))):
                    self.screen.lines(1, centre, span)
                self.screen.press("app", "app")
        self.assertEqual(self.shown()["screen"], "main")

    def test_dbus_goes_away(self):
        """Display ends by itself, and systemd starts it again with the rest. It doesn't crash on its way out."""
        self.screen.press("app")
        self.screen.down("talk")
        self.screen.daemon.kill()
        self.screen.daemon.wait()
        self.assertEqual(self.screen.display.wait(20), 1, self.screen.log())
        self.assertNotIn("terminate", self.screen.log())

    def test_a_refusal_is_shown_as_it_is(self):
        before = self.screen.picture()
        self.screen.services["Radio"].refuses["nudge"] = "Wait until the radio has finished sending."
        self.screen.turn("big", 1)
        self.assertFalse(self.same(before, self.screen.picture(), (200, 300, 600, 345)))


class Alone(Test):
    options = {"without": s.SERVICES}

    def test_nobody_is_there_yet(self):
        before = self.screen.picture()
        self.screen.press("app", "app", "fst", "f1", "f5")
        self.screen.turn("big", 1)
        self.screen.turn("volume", 1)
        for name in s.SERVICES:
            self.screen.start(name)
        self.screen.rest()
        s.pretend.wait_for(lambda: self.screen.rest() or not self.same(before, self.screen.picture(), (0, 0, 800, 116)),
                           "It didn't notice the services")


if __name__ == "__main__":
    unittest.main(verbosity=2)
