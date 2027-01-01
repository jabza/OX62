#!/usr/bin/env python3
"""The main screen: its five rows of buttons, the double knob, Playback, and what stands on the signals.

    main_test.py DISPLAY PARTS [TEST]..."""

import sys
import unittest

import screen as s
from main_world import ANSWER, MESSAGES, NAMES, QSO, READING
from pretend import ox62

PROGRAM, PARTS = sys.argv.pop(1), sys.argv.pop(1)

VOLUME_BOX, KNOB_BOX = (0, 350, 278, 384), (0, 388, 278, 422)
BUTTONS = [(2 + 160 * i, 429, 158 + 160 * i, 479) for i in range(5)]
WATERFALL = (0, 249, 800, 427)
MORSE_BOX = (180, 318, 794, 420)
SMALL_LINE = (500, 70, 794, 90)
SPEED = (70, 76, 150, 110)
TUNING_BARS = (152, 76, 262, 110)


class Main(unittest.TestCase):
    options = {}
    program = PROGRAM

    def setUp(self):
        self.screen = s.Screen(self.program, **self.options)
        self.addCleanup(self.screen.close)
        self.screen.lines(4)
        self.screen.asks()

    def asked(self, *expected):
        self.assertEqual(self.screen.asks(), list(expected))

    def shown(self):
        with ox62.Bus(self.screen.bus) as web:
            return web.look("Display", "state")

    def app(self):
        return self.shown()["app"]

    def setting(self, **values):
        settings = self.screen.services["Settings"]
        self.screen.tell("Settings", "settings",
                         {**settings.looks["settings"], **{name.replace("__", "."): v for name, v in values.items()}})

    def radio(self, what="state", **changes):
        self.screen.tell("Radio", what, **changes)

    def turn_slowly(self, knob, clicks):
        """Clicks right after each other count as turned quickly."""
        self.screen.passes(100)
        self.screen.turn(knob, clicks)

    def filter_moves(self):
        """Radio does what it's asked, and says so before it answers."""
        radio = self.screen.services["Radio"]
        obey = radio.obey

        def with_edges(door, action, args):
            answer = obey(door, action, args)
            if action == "filter" and "low_hz" in args and answer is None:
                radio.tell("state", {**radio.looks["state"], **args})
            return answer

        radio.obey = with_edges

    def same(self, a, b, box=None):
        if box:
            a, b = a.crop(box), b.crop(box)
        return s.difference(a, b) is None

    def changes(self, box, *do):
        """Whether each of these changes what is in a box of the screen, and the same twice doesn't."""
        before = self.screen.picture()
        self.assertTrue(self.same(before, self.screen.picture(), box), "it changes by itself")
        for one in do:
            one()
            now = self.screen.picture()
            self.assertFalse(self.same(before, now, box))
            before = now


class Rows(Main):
    def test_gen(self):
        for key, expected in [("f1", {"radio.agc": "slow"}), ("f1", {"radio.agc": "fast"}), ("f1", {"radio.agc": "off"}),
                              ("f1", {"radio.agc": "auto"}), ("f2", {"radio.pre": True}), ("f2", {"radio.pre": False}),
                              ("f3", {"radio.att": True}), ("f4", {"display.waterfall": "3d"}),
                              ("f4", {"display.waterfall": "2d"})]:
            self.screen.press(key)
            self.asked(("change", "set", expected))
        self.screen.press("f5")
        self.asked(("listen", "memory_add", {"hz": 14_100_000, "mode": "usb"}))
        self.screen.says("Saved to Memories.")

    def test_a_number_goes_to_the_inner_ring(self):
        for row, key, setting, value in [("key", "f1", "morse.wpm", 19), ("key", "f2", "morse.tone_hz", 610),
                                         ("key", "f4", "morse.tone_volume", 31), ("key", "f5", "morse.break_in_ms", 210),
                                         ("dfn", "f2", "radio.nr_strength", 25), ("dfn", "f4", "radio.nb_strength", 15)]:
            with self.subTest(setting):
                self.screen.press("gen", row)
                self.asked()
                before = self.screen.picture()
                self.screen.press(key)
                after = self.screen.picture()
                self.asked()  # it only says whose the knob is now
                self.assertFalse(self.same(before, after, KNOB_BOX))
                self.assertFalse(self.same(before, after, BUTTONS[int(key[1]) - 1]))
                self.turn_slowly("inner", 1)
                self.asked(("change", "set", {setting: value}))

    def test_the_outer_ring_and_gen_take_it_back(self):
        self.screen.press("dfn", "f2")
        self.screen.turn("outer", 1)  # from Zoom, where it was
        self.screen.turn("inner", 1)
        self.assertEqual(self.screen.asks()[0][1], "filter")
        self.screen.press("f2", "gen")
        self.screen.turn("inner", 1)
        self.assertEqual(self.screen.asks()[0][1], "filter")
        self.screen.press("dfn", "f2", "msg")  # another row leaves it with the ring
        self.screen.turn("inner", 1)
        self.asked(("change", "set", {"radio.nr_strength": 25}))

    def test_a_long_way_goes_faster(self):
        self.screen.press("dfn", "f2")
        self.screen.turn("inner", 2)  # 21 steps from 0 to 100
        self.asked(("change", "set", {"radio.nr_strength": 30}))
        self.screen.press("key", "f4")
        self.screen.turn("inner", 2)  # quickly: 101 steps
        self.asked(("change", "set", {"morse.tone_volume": 40}))
        self.screen.turn("inner", -100)
        self.asked(("change", "set", {"morse.tone_volume": 0}))
        self.screen.turn("inner", -1)
        self.asked()  # it's there already

    def test_dfn_switches(self):
        self.screen.press("dfn", "f1", "f3", "f5", "f5")
        self.asked(*[("change", "set", one) for one in ({"radio.nr": True}, {"radio.nb": True}, {"radio.notch": True},
                                                        {"radio.notch": False})])

    def test_presets(self):
        self.screen.press("dfl")
        for n, key in enumerate(("f1", "f2", "f3"), 1):
            self.screen.press(key)
            self.asked(("listen", "filter", {"preset": n}))
        self.changes(BUTTONS[1], lambda: self.radio(preset=2), lambda: self.setting(filter__voice__2__high_hz=3000))

    def test_no_chat_before_there_is_one(self):
        self.screen.press("key")
        before = self.screen.picture()
        words = [max(before.crop((x0 + 6, y0 + 6, x1 - 6, y1 - 6)).convert("L").tobytes()) > 100
                 for x0, y0, x1, y1 in BUTTONS]
        self.assertEqual(words, [True, True, False, True, True])
        self.screen.press("f3")
        self.screen.says()
        self.asked()
        self.assertTrue(self.same(before, self.screen.picture()))
        self.radio(mode="cw", hz=14_030_000)
        self.screen.type("q")
        self.screen.says()
        self.asked()
        self.assertIsNone(self.app())

    def test_the_row_stays_behind_an_app(self):
        self.screen.press("dfl")
        before = self.screen.picture()
        self.screen.press("app", "app")
        self.screen.press("dfl")
        self.assertTrue(self.same(before, self.screen.picture(), (0, 428, 800, 480)))


class Filter(Main):
    def setUp(self):
        super().setUp()
        self.filter_moves()
        self.screen.press("dfl", "f4")

    def test_width(self):
        self.turn_slowly("inner", 1)  # 100 to 2600, both edges move
        self.asked(("listen", "filter", {"low_hz": 50, "high_hz": 2650}))
        self.turn_slowly("inner", 1)
        self.asked(("listen", "filter", {"low_hz": 0, "high_hz": 2700}))
        self.turn_slowly("inner", 1)  # the low one is at its end
        self.asked(("listen", "filter", {"low_hz": 0, "high_hz": 2800}))
        self.screen.turn("inner", 1)  # quickly
        self.asked(("listen", "filter", {"low_hz": 0, "high_hz": 3300}))

    def test_radio_has_the_last_word(self):
        self.screen.services["Radio"].refuses["filter"] = "Not now."
        before = self.screen.picture()
        self.screen.turn("inner", 1)
        self.screen.says("Not now.")
        self.screen.passes(1100)
        self.assertTrue(self.same(before, self.screen.picture(), KNOB_BOX))

    def test_never_beyond_what_there_is(self):
        self.screen.turn("inner", 100)
        self.asked(("listen", "filter", {"low_hz": 0, "high_hz": 6000}))
        self.screen.turn("inner", 1)
        self.asked()

    def test_shift(self):
        self.screen.press("f5")
        self.turn_slowly("inner", 1)
        self.asked(("listen", "filter", {"low_hz": 150, "high_hz": 2650}))
        self.screen.turn("inner", -50)  # as wide as before at the end
        self.asked(("listen", "filter", {"low_hz": 0, "high_hz": 2500}))

    def test_morse_stays_centred(self):
        self.radio(mode="cw", low_hz=-250, high_hz=250)
        self.screen.press("f5")
        self.screen.says("The filter has to stay centred on the signal.")
        self.asked()
        self.screen.press("f4")
        self.screen.turn("inner", 1)
        self.asked(("listen", "filter", {"low_hz": -275, "high_hz": 275}))

    def test_nonsense_from_radio(self):
        self.radio(low_hz=None, high_hz="wide", preset=-7, mode="klingon")
        self.screen.press("f1", "f2", "f3", "f5")
        self.screen.turn("inner", -3)
        self.screen.picture()


class DoubleKnob(Main):
    def test_its_list(self):
        self.turn_slowly("inner", 1)
        self.asked(("change", "set", {"radio.zoom": 8}))
        self.turn_slowly("inner", -9)
        self.asked(("change", "set", {"radio.zoom": 1}))
        self.screen.turn("outer", 1)
        self.turn_slowly("inner", -1)
        self.asked(("listen", "filter", {"low_hz": 150, "high_hz": 2550}))
        self.screen.turn("outer", 1)
        self.turn_slowly("inner", -1)
        self.asked(("listen", "rit", {"hz": -10}))
        self.radio(rit_hz=-10)
        self.turn_slowly("inner", 1)
        self.asked(("listen", "rit", {"hz": 0}))
        self.screen.turn("outer", 1)
        self.radio("power", plugged_in=True)
        self.turn_slowly("inner", 1)
        self.asked(("change", "set", {"transmit.watts": 5.1}))
        self.screen.turn("outer", 1)
        self.turn_slowly("inner", 1)
        self.asked(("listen", "tune", {"hz": 7_074_000, "mode": "usb-d"}))
        self.screen.turn("outer", 1)
        self.turn_slowly("inner", -1)
        self.asked(("change", "set", {"display.brightness": 65}))
        self.screen.turn("outer", 5)  # not round
        self.turn_slowly("inner", -1)
        self.asked(("change", "set", {"display.brightness": 60}))
        self.screen.turn("outer", -9)
        self.turn_slowly("inner", 1)
        self.asked(("change", "set", {"radio.zoom": 2}))

    def test_power_on_battery(self):
        self.radio("power", plugged_in=True)
        self.setting(transmit__watts=8)
        self.screen.turn("outer", 3)
        eight = self.screen.picture()
        self.radio("power", plugged_in=False)
        five = self.screen.picture()
        self.assertFalse(self.same(eight, five, KNOB_BOX))
        self.turn_slowly("inner", 1)  # no further, and the choice stays for when it's plugged in again
        self.asked()
        self.radio("power", plugged_in=True)
        self.assertTrue(self.same(eight, self.screen.picture(), KNOB_BOX))
        self.radio("power", plugged_in=False)
        self.turn_slowly("inner", -1)
        self.asked(("change", "set", {"transmit.watts": 4.9}))

    def test_power_only_up_to_the_limit(self):
        self.radio("power", plugged_in=True)
        self.setting(transmit__max_watts=5.5)
        self.screen.turn("outer", 3)
        self.screen.turn("inner", 40)
        self.asked(("change", "set", {"transmit.watts": 5.5}))
        self.screen.turn("inner", 1)
        self.asked()

    def test_memories(self):
        self.screen.turn("outer", 4)
        for clicks, hz in [(1, 7_074_000), (1, 198_000), (-3, 5_505_000), (-2, 145_500_125)]:
            self.screen.turn("inner", clicks)
            [(_, action, args)] = self.screen.asks()
            self.assertEqual((action, args["hz"]), ("tune", hz))
            self.radio(hz=hz)
        self.screen.tell("Settings", "memories", [])
        self.screen.turn("inner", 1)
        self.asked()

    def test_two_memories_on_one_frequency(self):
        rows = [{"id": i, "hz": 7_074_000, "mode": "usb-d", "name": f"Same {i}"} for i in range(3)]
        self.screen.tell("Settings", "memories", [*rows, {"id": 9, "hz": 3_700_000, "mode": "lsb", "name": "Last"}])
        self.radio(hz=7_074_000)
        self.screen.turn("outer", 4)
        for _ in range(3):
            self.screen.turn("inner", 1)
            self.radio(hz=self.screen.asks()[0][2]["hz"])
        self.assertEqual(self.screen.services["Radio"].looks["state"]["hz"], 3_700_000)

    def test_hostile_memories(self):
        self.screen.tell("Settings", "memories", [None, {"hz": "x", "name": 5}, {"name": "W" * 5000, "hz": 14_100_000}])
        self.screen.turn("outer", 4)
        self.screen.picture()
        self.screen.turn("inner", 1)
        self.screen.turn("inner", 1)
        self.asked()


class Volume(Main):
    def test_muted(self):
        self.changes(VOLUME_BOX, lambda: self.radio(muted=True))
        self.screen.turn("volume", 1)
        self.assertEqual(sorted(self.screen.asks()), [("change", "set", {"radio.volume": 31}),
                                                      ("listen", "mute", {"on": False})])
        self.screen.press("volume")
        self.screen.turn("volume", 1)  # the squelch has nothing to do with it
        self.asked(("change", "set", {"radio.squelch": 1}))


class Messages(Main):
    def setUp(self):
        super().setUp()
        self.screen.tell("Sound", "messages", MESSAGES)
        self.screen.press("msg")

    def asks_for_a_message(self):
        return [one for one in self.screen.asks() if one[1].startswith("message")]

    def front(self):
        web = ox62.Bus(self.screen.bus)
        try:
            return web.look("Display", "state")["screen"]
        finally:
            web.close()

    def test_held_it_shows_all_five(self):
        self.screen.press("gen")
        self.screen.hold("msg")
        self.screen.hold("msg")  # it's open already
        self.assertEqual(self.front(), "messages")
        self.screen.turn("outer", 1)
        self.screen.press("f3")
        self.assertEqual(self.front(), "message")
        self.screen.press("f5")  # the second one, spoken, as the radio is on USB
        self.assertEqual(self.asks_for_a_message(), [("change", "message_record", {"n": 2})])
        self.screen.press("f1")
        self.assertEqual(self.front(), "messages")
        self.screen.press("f4", "f3", "f4")  # its text for Morse, though the radio isn't in Morse
        self.screen.says("It has the usual text.")
        self.screen.press("f1", "f1")
        self.assertEqual(self.front(), "main")

    def test_held_it_never_sends(self):
        for mode in ("usb", "cw", "usb-d"):
            self.radio(mode=mode)
            self.screen.hold("msg")
            self.screen.press("knob", "f1", "f1")
            self.assertEqual(self.asks_for_a_message(), [])

    def test_what_a_press_does_is_said_once(self):
        self.screen.says("A press sends it. Hold to change it.")
        self.asked(("change", "keep", {"name": "display.message_row", "value": True}))
        self.screen.press("gen", "msg")
        self.asked()

    def test_only_a_recording_is_sent(self):
        self.screen.press("f1")
        self.assertEqual(self.asks_for_a_message(), [("send", "message_send", {"n": 1})])
        for key in ("f2", "f5"):
            self.screen.press(key)
            self.screen.says("This message is empty. Hold to record it.")
        self.assertEqual(self.asks_for_a_message(), [])

    def test_a_press_while_it_goes_out_only_stops(self):
        for state in ("sending", "waiting"):
            self.screen.tell("Sound", "state", message={"n": 1, "state": state, "left_s": 5})
            self.screen.asks()
            self.screen.press("f1")
            self.assertEqual(self.asks_for_a_message(), [("send", "message_stop", {})])
        self.changes(BUTTONS[0], lambda: self.screen.tell("Sound", "state", message={"n": 1, "state": "sending", "left_s": 4}))

    def test_stop_works_while_locked(self):
        self.radio(locked=True)
        for state in ("sending", "waiting"):
            self.screen.tell("Sound", "state", message={"n": 1, "state": state, "left_s": 5})
            self.screen.asks()
            self.screen.press("f2")
            self.screen.says("Locked. Hold FST to unlock.")
            self.assertEqual(self.asks_for_a_message(), [])
            self.screen.press("f1")
            self.assertEqual(self.asks_for_a_message(), [("send", "message_stop", {})])
        self.screen.tell("Sound", "state", message=None)
        self.screen.press("f1")
        self.assertEqual(self.asks_for_a_message(), [])

    def test_stop_never_sends_it_again(self):
        def goes(state):
            self.screen.tell("Sound", "state", message=state and {"n": 1, "state": state, "left_s": 1})
        for state in ("sending", "waiting"):
            with self.subTest(state):
                goes(state)
                self.screen.asks()
                self.screen.down("f1")
                goes(None)  # it ends under the finger
                self.screen.up("f1")
                self.screen.press("f1")  # and once more, to be sure
                self.assertEqual(self.asks_for_a_message(), [("send", "message_stop", {})])
                goes(state)
                goes(None)  # it ended by itself, with the finger on its way
                self.screen.press("f1")
                self.assertEqual(self.asks_for_a_message(), [])
                self.screen.passes(600)
                self.screen.press("f1")
                self.assertEqual(self.asks_for_a_message(), [("send", "message_send", {"n": 1})])

    def test_what_app_brings_in_the_place_of_stop_works_at_once(self):
        """RX only, for one, and nobody waits half a second for that."""
        for after in ({"n": 5, "state": "sending", "left_s": 1}, None):
            with self.subTest(after):
                self.screen.tell("Sound", "state", message={"n": 5, "state": "sending", "left_s": 1})
                self.screen.tell("Sound", "state", message=after)
                self.screen.asks()
                self.screen.press("app", "f5")
                self.assertIn("transmit.rx_only", str(self.screen.asks()))
                self.screen.press("gen", "msg")

    def test_a_touch_that_stops_the_web_page_sends_nothing(self):
        phone = {"id": 7, "why": "talk", "by": "web", "name": "Phone", "since": 0}
        self.radio(sending=phone)
        self.screen.down("f1")
        self.radio(sending=None)
        self.screen.up("f1")
        self.assertEqual(self.asks_for_a_message(), [])

    def test_modes_without_messages(self):
        for changes, words in [({"mode": "usb-d"}, "Messages work in voice modes and Morse."),
                               ({"mode": "wfm", "hz": 93_500_000}, "FM radio and airband are only for listening."),
                               ({"mode": "am", "hz": 121_500_000}, "FM radio and airband are only for listening.")]:
            self.radio(**changes)
            self.screen.press("f1", "f2")
            self.screen.hold("f1")
            self.screen.says(words)
            self.assertEqual(self.asks_for_a_message(), [])

    def test_a_page_that_may_not_send(self):
        web = ox62.Bus(self.screen.bus)
        self.addCleanup(web.close)
        web.call("Display", "change", "press", {"key": "f1"})
        self.screen.rest()
        self.assertEqual(self.asks_for_a_message(), [])

    def test_sound_dies(self):
        self.screen.stop("Sound")
        self.screen.rest()
        self.screen.press("f1")
        self.screen.says("Sound is restarting.")

    def test_nonsense(self):
        self.screen.tell("Sound", "messages", [None, {"n": "x", "seconds": -3, "name": 7}, {"name": "W" * 900, "seconds": 1e300}] + [{}] * 90)
        self.screen.tell("Sound", "state", message={"n": 0, "state": "sending", "left_s": 1e300})
        for key in ("f1", "f2", "f4"):
            self.screen.press(key)
        self.screen.picture()


class Playback(Main):
    BACK = {"has_s": 45, "holes": [[30, 22]]}

    def setUp(self):
        super().setUp()
        self.screen.services["Sound"].looks["state"]["back"] = self.BACK
        self.screen.tell("Sound", "state", back=self.BACK)
        self.screen.lines(56)

    def plays(self, behind_s):
        self.screen.tell("Sound", "state", playing={"past": behind_s > 0, "behind_s": behind_s} if behind_s else None)

    def test_opening_changes_nothing(self):
        before = self.screen.picture()
        self.screen.press("knob")
        opened = self.screen.picture()
        self.asked()
        self.assertTrue(self.same(before, opened, (0, 0, 800, 350)))
        self.assertFalse(self.same(before, opened, (278, 388, 796, 422)))
        self.screen.press("knob")
        self.asked()
        self.assertTrue(self.same(before, self.screen.picture()))

    def test_back_and_forward(self):
        self.screen.press("knob")
        self.screen.turn("inner", -1)
        self.asked()  # not before the knob rests, or the sound would chatter
        self.screen.passes(160)
        self.asked(("listen", "play", {"back_s": 1}))
        self.plays(1)
        self.screen.turn("inner", -1)
        self.screen.turn("inner", -2)  # quickly
        self.screen.passes(160)
        self.asked(("listen", "play", {"back_s": 12}))
        self.plays(12)
        self.screen.press("f4")
        self.asked(("listen", "play", {"back_s": 22}))
        self.plays(22)
        self.screen.press("f5")
        self.asked(("listen", "play_stop", {}))

    def test_never_further_than_it_goes(self):
        self.screen.press("knob")
        self.screen.turn("inner", -60)
        self.screen.passes(160)
        self.asked(("listen", "play", {"back_s": 45}))
        self.plays(45)
        self.screen.turn("inner", 100)
        self.screen.passes(160)
        self.asked(("listen", "play_stop", {}))
        self.plays(0)
        self.screen.press("f5")
        self.screen.says("You're live already.")
        self.asked()

    def test_the_picture_and_the_meter_go_back_too(self):
        self.radio("meter", dbm=-60, peak_dbm=-60)
        self.screen.press("knob")
        live = self.screen.picture()
        self.screen.passes(3000)
        self.radio("meter", dbm=-110, peak_dbm=-110)
        quiet = self.screen.picture()
        self.plays(1.5)
        past = self.screen.picture()
        self.assertFalse(self.same(quiet, past, WATERFALL))
        self.assertFalse(self.same(quiet, past, (0, 116, 800, 205)))
        meter = (368, 4, 624, 60)
        self.assertFalse(self.same(quiet, past, meter))
        self.assertTrue(self.same(live, past, meter))
        self.plays(0)
        self.assertTrue(self.same(quiet, self.screen.picture(), (0, 0, 800, 380)))

    def test_leaving_goes_back_to_live(self):
        for leave in (lambda: self.screen.press("knob"), lambda: self.screen.press("gen"), lambda: self.screen.press("dfn"),
                      lambda: self.screen.press("app")):
            self.screen.press("gen", "gen", "knob")
            self.plays(5)
            self.screen.asks()
            leave()
            self.asked(("listen", "play_stop", {}))
            self.plays(0)

    def test_tuning_ends_it(self):
        self.screen.press("knob")
        self.plays(5)
        self.screen.asks()
        self.radio(vfo="B")  # the same frequency, but another VFO: Sound can't know
        self.asked(("listen", "play_stop", {}))

    def test_recording(self):
        self.screen.press("knob", "f2")
        self.asked(("listen", "record", {}))
        self.changes(SMALL_LINE, lambda: self.screen.tell("Sound", "state", recording={"file": "x.wav", "since": 1798676039}))
        self.changes(BUTTONS[1], lambda: self.screen.passes(1000))
        self.screen.press("knob")
        self.asked(("listen", "record_stop", {}))
        self.screen.says("Recording saved in Logbook.")
        self.screen.press("knob")  # the menu closed with it, and this press stops, it doesn't open
        self.asked(("listen", "record_stop", {}))

    def test_recording_right_after_a_turn_begins_there(self):
        sound = {**self.screen.services["Sound"].looks["state"], "back": {"has_s": 60, "holes": []}}
        self.screen.press("knob")
        self.screen.at_once("Sound", "state", sound, "turn inner -9", "press f2")
        self.assertEqual([action for _, action, _ in self.screen.asks()], ["play", "record"])

    def test_a_press_right_after_record_stops_it(self):
        sound = self.screen.services["Sound"].looks["state"]
        for keys in ("f2", "f2"), ("f2", "knob"):  # before Sound has said that it records
            self.screen.press("knob")
            self.screen.at_once("Sound", "state", sound, *("press " + key for key in keys))
            self.asked(("listen", "record", {}), ("listen", "record_stop", {}))
            self.screen.says("Recording saved in Logbook.")
            self.screen.press("gen")

    def test_the_last_minute(self):
        self.screen.press("knob", "f1")
        self.asked(("listen", "record", {"last_s": 60}))
        self.screen.says("Last minute saved in Logbook.")

    def test_the_same_minute_is_saved_once(self):
        self.screen.press("knob", "f1", "f1")
        self.screen.passes(2000)
        self.screen.press("f1")
        self.asked(("listen", "record", {"last_s": 60}))
        self.screen.passes(1500)  # it isn't said any more that it's saved
        self.screen.press("f1")
        self.asked(("listen", "record", {"last_s": 60}))
        self.screen.services["Sound"].refuses["record"] = "Nothing to save yet."
        self.screen.passes(3500)
        self.screen.press("f1", "f1")
        self.asked(*[("listen", "record", {"last_s": 60})] * 2)

    def test_what_record_says_begins_with_the_time_before_the_press(self):
        self.screen.press("knob")
        now = 1798676081
        from_the_start = {"file": "x.wav", "since": now - 5}
        self.changes(BUTTONS[1], lambda: self.screen.tell("Sound", "state", recording={"file": "x.wav", "since": now}),
                     lambda: self.screen.tell("Sound", "state", recording=from_the_start))

    def test_a_refusal_is_shown_as_it_is(self):
        self.screen.services["Sound"].refuses["record"] = "The card is full."
        self.screen.press("knob", "f1")
        self.screen.says("The card is full.")
        self.screen.asks()
        self.screen.press("f2", "f2")  # the second one tries again, as nothing is being recorded
        self.asked(("listen", "record", {}), ("listen", "record", {}))
        self.screen.says("The card is full.")

    def test_sound_dies(self):
        live = self.screen.picture()
        self.screen.press("knob")
        self.plays(1.5)
        self.screen.stop("Sound")
        self.screen.rest()
        self.screen.press("knob")
        self.assertTrue(self.same(live, self.screen.picture(), WATERFALL))

    def test_nonsense(self):
        self.screen.press("knob")
        for state in ({"back": {"has_s": -5, "holes": [[1], "x", [1e300, -1e300], [5, 9], None]}, "playing": {"past": True, "behind_s": -1e300}},
                      {"back": None, "playing": [], "recording": {"since": "now"}},
                      {"back": {"has_s": 1e300, "holes": [[2, 1]] * 3000}, "playing": {"past": 1, "behind_s": None}, "recording": {}}):
            self.screen.tell("Sound", "state", **state)
            self.screen.turn("inner", -1)
            self.screen.passes(200)
            self.screen.picture()


class MorseBox(Main):
    def setUp(self):
        super().setUp()
        self.screen.start("Morse")
        self.radio(mode="cw", hz=14_030_000)
        self.screen.asks()

    def test_only_while_somebody_sends(self):
        quiet = self.screen.picture()
        self.screen.tell("Morse", "reading", READING)
        there = self.screen.picture()
        self.assertFalse(self.same(quiet, there, MORSE_BOX))
        self.assertFalse(self.same(quiet, there, SPEED))
        self.screen.tell("Morse", "reading", live=False, off_hz=None)
        self.screen.passes(1400)
        gone = self.screen.picture()
        self.assertTrue(self.same(quiet, gone, MORSE_BOX))
        self.assertTrue(self.same(quiet, gone, SPEED))

    def test_gone_as_soon_as_the_dial_turns(self):
        quiet = self.screen.picture()
        self.screen.tell("Morse", "reading", READING)
        self.radio(hz=14_030_010)  # Morse hasn't said anything yet
        self.assertTrue(self.same(quiet, self.screen.picture(), (300, 318, 796, 420)))
        self.screen.tell("Morse", "reading", live=False)
        self.screen.tell("Morse", "reading", READING)
        self.assertFalse(self.same(quiet, self.screen.picture(), (300, 318, 796, 420)))

    def test_not_wanted(self):
        self.screen.tell("Morse", "reading", READING)
        self.setting(display__mark_morse=False)
        self.asked(("listen", "read", {"on": False}))
        off = self.screen.picture()
        self.screen.tell("Morse", "reading", live=False, wpm=0, off_hz=None)
        self.assertTrue(self.same(off, self.screen.picture(), MORSE_BOX))

    def test_asked_for_only_while_it_shows(self):
        self.radio(mode="usb")
        self.asked(("listen", "read", {"on": False}))
        self.radio(mode="cw-r")
        self.asked(("listen", "read", {"on": True}))
        self.screen.press("app")
        self.asked(("listen", "read", {"on": False}))
        self.screen.press("gen")
        self.asked(("listen", "read", {"on": True}))
        self.screen.stop("Morse")
        self.screen.rest()
        self.screen.start("Morse")
        self.screen.passes(1000)
        self.asked(("listen", "read", {"on": True}))

    def test_the_tuning_bars_go_out_slowly(self):
        self.screen.tell("Morse", "reading", off_hz=20)
        lit = self.screen.picture()
        self.screen.tell("Morse", "reading", off_hz=None)
        self.screen.passes(900)
        self.assertTrue(self.same(lit, self.screen.picture(), TUNING_BARS))
        self.screen.passes(500)
        dark = self.screen.picture()
        self.assertFalse(self.same(lit, dark, TUNING_BARS))
        self.screen.tell("Morse", "reading", off_hz=1e9)  # further than the bars go
        self.assertFalse(self.same(dark, self.screen.picture(), (152, 76, 164, 110)))

    def test_the_lit_bar_is_on_the_side_of_the_station(self):
        """The tone rises as the dial goes up, in CW-R too, so one that's too high is to the left."""
        left, right = (152, 76, 164, 110), (250, 76, 262, 110)
        for mode in "cw", "cw-r":
            self.radio(mode=mode)
            self.screen.tell("Morse", "reading", off_hz=None)
            self.screen.passes(1400)
            dark = self.screen.picture()
            for off_hz, side, other in (200, left, right), (-200, right, left):
                self.screen.tell("Morse", "reading", off_hz=off_hz)
                lit = self.screen.picture()
                self.assertFalse(self.same(dark, lit, side))
                self.assertTrue(self.same(dark, lit, other))

    def test_what_you_key_yourself(self):
        def in_warn():
            """Dots in the Matrix's colour for it, ffc832."""
            colours = self.screen.picture().crop(MORSE_BOX).getcolors(100_000)
            return sum(n for n, (r, g, b) in colours if r > 240 and 190 < g < 210 and 40 < b < 60)
        self.screen.tell("Morse", "reading", READING)
        self.assertEqual(in_warn(), 0)
        self.screen.tell("Morse", "reading", lines=[QSO[0], ANSWER])
        self.assertGreater(in_warn(), 100)
        yours = self.screen.picture()
        self.screen.tell("Morse", "reading", lines=[QSO[0], {**ANSWER, "yours": False}])
        self.assertFalse(self.same(yours, self.screen.picture(), MORSE_BOX))
        self.screen.tell("Morse", "reading", lines=[QSO[0], {**ANSWER, "text": "", "sure": 0}])
        nothing_yet = self.screen.picture()
        self.screen.tell("Morse", "reading", lines=[QSO[0]])
        self.assertTrue(self.same(nothing_yet, self.screen.picture(), MORSE_BOX))

    def test_a_line_has_49_letters(self):
        second = (190, 356, 790, 382)
        self.screen.tell("Morse", "reading", {**READING, "lines": [{"text": "A", "sure": 1, "calls": []}]})
        empty = self.screen.picture()
        for letters, fits in (49, True), (50, False):
            self.screen.tell("Morse", "reading", lines=[{"text": "W" * letters, "sure": letters, "calls": []}])
            self.assertEqual(self.same(empty, self.screen.picture(), second), fits)

    def test_a_message_is_above_the_words(self):
        self.screen.tell("Morse", "reading", READING)
        before = self.screen.picture()
        self.screen.press("f5")
        self.screen.says("Saved to Memories.")
        said = self.screen.picture()
        self.assertTrue(self.same(before, said, (180, 314, 796, 426)))
        self.assertFalse(self.same(before, said, (300, 256, 500, 314)))

    def test_it_moves_up_and_stays_there(self):
        self.screen.tell("Morse", "reading", READING)
        three = self.screen.picture()
        self.screen.tell("Morse", "reading", lines=[*QSO, {"text": "R R", "sure": 3, "calls": []}])
        self.screen.passes(200)
        four = self.screen.picture()
        self.assertFalse(self.same(three, four, MORSE_BOX))
        self.assertTrue(self.same(four, self.screen.picture()))

    def test_nonsense(self):
        for lines in ([None, 5, {"text": 7}], "x", [{"text": "W" * 5000, "sure": 1 << 60, "calls": [[1 << 60, 5], [3, 1 << 60], [2], None]}],
                      [{"text": "\u00e9\u0000 \u0441" * 90, "sure": -4, "calls": {"a": 1}}], [{"text": " " * 900}]):
            self.screen.tell("Morse", "reading", live=True, lines=lines, wpm=-1e300, off_hz="low")
            self.screen.picture()


class WhomAMessageGoesTo(Main):
    """In Morse the callsign comes from what they send."""
    ANSWER, REPORT = BUTTONS[1], BUTTONS[2]

    def setUp(self):
        super().setUp()
        self.setting(me__call="N0CALL", me__ending="")
        self.screen.start("Morse")
        self.screen.tell("Sound", "messages", MESSAGES)
        self.radio(mode="cw", hz=14_030_000)
        self.time = 1_798_676_000
        self.screen.press("msg")
        self.screen.passes(1100)
        self.screen.asks()

    def reads(self, call, certain=True, how="de"):
        self.time += 20
        self.screen.tell("Morse", "reading", {**READING, "from": {"call": call, "certain": certain, "how": how, "time": self.time}})
        self.screen.passes(1100)

    def sends(self, n, his=None):
        said = [one for one in self.screen.asks() if one[1] == "message_send"]
        self.assertEqual(said, [("send", "message_send", {"n": n, **({"his": his} if his else {})})])

    def nothing_sent(self):
        self.assertEqual([one for one in self.screen.asks() if one[1] == "message_send"], [])

    def test_one_press_answers(self):
        unknown = self.screen.picture()
        self.reads("DL0CALL", how="cq")
        self.assertFalse(self.same(unknown, self.screen.picture(), self.ANSWER))
        self.screen.press("f2")
        self.sends(2, "DL0CALL")
        self.reads("OK0CALL")  # somebody else in between
        self.screen.press("f3")
        self.sends(3, "DL0CALL")

    def test_read_only_once_it_has_to_be_looked_at(self):
        self.reads("DL0CALL", certain=False)
        self.screen.press("f2")
        self.nothing_sent()
        self.screen.press("f5")  # Send, on the keyboard, which has it already
        self.sends(2, "DL0CALL")
        self.screen.passes(1100)
        self.screen.press("f3")
        self.sends(3, "DL0CALL")

    def test_nobody_was_read(self):
        self.screen.press("f2", "f5")
        self.nothing_sent()
        self.screen.press("f1")
        self.screen.press("f1")  # CQ needs nobody
        self.sends(1)

    def test_not_to_somebody_who_came_that_moment(self):
        self.reads("DL0CALL")
        self.screen.tell("Morse", "reading", {**READING, "from": {"call": "OK0CALL", "certain": True, "how": "cq", "time": 1}})
        self.screen.press("f2")
        self.screen.says("The callsign has just changed. Press again.")
        self.nothing_sent()
        self.screen.press("f1")  # one that names nobody goes
        self.sends(1)
        self.reads("PA0CALL")
        self.screen.press("f2")
        self.sends(2, "PA0CALL")

    def test_opening_the_row_is_no_change(self):
        self.screen.press("gen")
        self.reads("DL0CALL")
        self.screen.press("msg", "f2")
        self.sends(2, "DL0CALL")

    def test_put_right_on_the_page_behind_it(self):
        self.reads("DL0C")
        self.screen.hold("f2")
        self.screen.turn("outer", 9)
        self.screen.press("f3")
        self.screen.type("all")
        self.screen.press("f5", "f1")
        self.screen.passes(1100)
        self.reads("DL0C", how="cq")
        self.screen.press("f2")
        self.sends(2, "DL0CALL")

    def test_voice_has_nobody_in_it(self):
        self.reads("DL0CALL")
        self.radio(mode="usb", hz=14_200_000)
        self.screen.press("f3")
        self.sends(3)

    def quiet(self):
        self.screen.tell("Morse", "reading", {**READING, "live": False, "lines": [], "from": None})

    def test_forgotten_after_another_band(self):
        for in_front in (None, "key", "dfl"):
            with self.subTest(in_front):
                self.reads("DL0CALL")
                self.screen.press("f2")
                self.sends(2, "DL0CALL")
                self.quiet()
                if in_front:
                    self.screen.hold(in_front)
                self.radio(mode="cw" if in_front else "usb", hz=7_030_000 if in_front else 14_200_000)
                self.screen.passes(1100)
                self.radio(mode="cw", hz=14_030_000)
                if in_front:
                    self.screen.press("f1")
                    self.screen.press("msg")
                self.screen.passes(1100)
                self.screen.press("f2")
                self.nothing_sent()
                self.screen.press("f1")  # the keyboard, or CQ
                self.screen.passes(1100)
                self.screen.asks()

    def test_a_cq_from_the_hand_microphone(self):
        self.setting(mic__f1="cq")
        self.reads("DL0CALL", how="cq")
        self.screen.press("f2")
        self.sends(2, "DL0CALL")
        for down in (True, False):
            self.screen.tell("Radio", "mic_key", {"key": "f1", "down": down})
        self.screen.passes(1100)
        self.sends(1)
        self.reads("OK0CALL")
        self.screen.press("f3")
        self.sends(3, "OK0CALL")

    def test_a_repeating_cq_waits_for_the_look(self):
        self.screen.press("f1")
        self.screen.tell("Sound", "state", message={"n": 1, "state": "waiting", "left_s": 7})
        self.reads("DL0CALL", certain=False)
        self.screen.asks()
        self.screen.press("f2")
        self.assertIn("message_stop", [one[1] for one in self.screen.asks()])

    def test_read_a_second_time_as_you_press(self):
        self.reads("DL0CALL", certain=False)
        self.time += 1
        self.screen.tell("Morse", "reading", {**READING, "from": {"call": "DL0CALL", "certain": True, "how": "de", "time": self.time}})
        self.screen.passes(100)
        self.screen.press("f2")
        self.sends(2, "DL0CALL")

    def test_changed_while_another_row_was_there(self):
        self.reads("DL0CALL")
        self.screen.press("gen")
        self.time += 1
        self.screen.tell("Morse", "reading", {**READING, "from": {"call": "OK0CALL", "certain": True, "how": "de", "time": self.time}})
        self.screen.press("msg", "f2")
        self.screen.says("The callsign has just changed. Press again.")
        self.nothing_sent()
        self.screen.passes(1100)
        self.screen.press("f2")
        self.sends(2, "OK0CALL")

    def test_left_morse_with_the_keyboard_open(self):
        self.reads("DL0CALL", certain=False)
        self.screen.press("f2")
        self.radio(mode="usb", hz=14_200_000)
        self.screen.press("f5")
        self.screen.says("Not sent. The radio has left Morse.")
        self.nothing_sent()

    def test_the_longest_callsign(self):
        self.reads("MM0/OK0CALL/MM", certain=False)
        self.screen.press("f2", "f5")
        self.sends(2, "MM0/OK0CALL/MM")


class Marks(Main):
    TOP = (0, 250, 800, 290)

    def setUp(self):
        super().setUp()
        self.questions = []
        stations = self.screen.services["Stations"]
        look = stations.look

        def names(what, args):
            if what != "names":
                return look(what, args)
            self.questions.append(args)
            return [n for n in NAMES if args["from"] <= n["hz"] <= args["to"] and n["kind"] in args["kinds"]]

        stations.look = names

    def test_who_is_there(self):
        bare = self.screen.picture()
        self.screen.passes(61_000)
        named = self.screen.picture()
        self.assertFalse(self.same(bare, named, self.TOP))
        for one in self.questions:
            self.assertLessEqual(one["from"], 14_052_000)
            self.assertGreaterEqual(one["to"], 14_148_000)
            self.assertLessEqual(one["max"], 100)
        self.setting(display__mark_calling=False)
        fewer = self.screen.picture()
        self.assertFalse(self.same(named, fewer, self.TOP))
        self.assertNotIn("digital", self.questions[-1]["kinds"])
        self.setting(**{"display__mark_" + kind: False for kind in ("names", "memories", "activity", "birdies")})
        self.assertTrue(self.same(bare, self.screen.picture(), self.TOP))

    def test_tuning_a_little_asks_nothing(self):
        self.screen.passes(61_000)
        self.questions.clear()
        for hz in range(14_100_000, 14_110_000, 1000):
            self.radio(hz=hz)
        self.assertLessEqual(len(self.questions), 1)

    def test_nonsense(self):
        self.screen.services["Stations"].look = lambda what, args: (
            [None, {"hz": "x"}, {"hz": 14_100_500, "name": "W" * 4000, "kind": "memory"}, {"hz": -1e300, "name": 5, "kind": "memory"}]
            + [{"hz": 14_100_000 + i, "name": f"N{i}", "kind": "activity"} for i in range(500)])
        self.screen.passes(61_000)
        self.screen.picture()
        self.radio(hz=1e300, span_hz=0)
        self.screen.picture()


class Picture(Main):
    """Settings, Display: each of them changes the picture, and nothing breaks at its ends."""

    def setUp(self):
        super().setUp()
        self.screen.lines(330)

    def test_each_setting_does_something(self):
        spectrum, waterfall = (0, 116, 800, 205), WATERFALL
        for box, name, value in [
                (spectrum, "display.sp_smoothing", 0), (spectrum, "display.sp_level_db", 20), (spectrum, "display.sp_line_px", 3),
                (spectrum, "display.sp_fill", "off"), (spectrum, "display.sp_fill", "solid"), (spectrum, "display.sp_peak", False),
                (spectrum, "display.sp_grid", "off"), (waterfall, "display.sp_grid", "both"), (None, "display.sp_size", 60),
                (None, "display.sp_size", 20), (waterfall, "display.wf_contrast", 10), (waterfall, "display.wf_contrast", -10),
                (waterfall, "display.wf_level_db", -20), (waterfall, "display.wf_speed", "fast"),
                (waterfall, "display.wf_speed", "slow"), (waterfall, "display.wf_smooth", False),
                (spectrum, "display.freq_line", False), (spectrum, "display.freq_line_width", 5),
                (spectrum, "display.freq_line_shade", 0), (waterfall, "display.freq_line_shade_where", "outside"),
                ((0, 231, 800, 249), "display.mark_band_strip", False), (spectrum, "display.spectrum_line_colour", "#ff00ff"),
                (spectrum, "display.spectrum_fill_colour", "#ff00ff"), (spectrum, "display.filter_shade_colour", "#00ffff"),
                (waterfall, "display.waterfall_colours", "fire")]:
            self.one(name, value, box)

    def one(self, name, value, box):
        settings = self.screen.services["Settings"].looks["settings"]
        before, start = self.screen.picture(), settings.get(name)
        self.setting(**{name: value})
        if name == "display.wf_speed":  # it begins again, as its rows are made of other lines
            self.screen.lines(330)
        with self.subTest(name, value=value):
            self.assertFalse(self.same(before, self.screen.picture(), box))
        self.setting(**{name: start})
        if name == "display.wf_speed":
            self.screen.lines(330)

    def test_each_setting_of_3d_does_something(self):
        self.setting(display__waterfall="3d")
        for name, value in [("display.wf3d_depth", 8), ("display.wf3d_depth", 64), ("display.wf3d_tilt", 0),
                            ("display.wf3d_tilt", 10), ("display.wf3d_height", 60), ("display.wf3d_floor", 0),
                            ("display.wf3d_floor", 40), ("display.wf3d_peaks", False), ("display.wf3d_colours", "blue"),
                            ("display.wf3d_colours", "waterfall")]:
            self.one(name, value, (0, 170, 800, 427))

    def test_no_number_is_half_under_the_knobs_line(self):
        def number():
            """Whether there's anything of 14.080, or where it would be."""
            return max(self.screen.picture().crop((236, 404, 258, 420)).convert("L").tobytes()) > 60
        self.setting(display__waterfall="3d")
        self.assertTrue(number())
        self.screen.press("dfl", "f5")  # "Filter shift 0 Hz" ends in the middle of it
        self.assertFalse(number())

    def test_what_was_there_moves_along_with_the_dial(self):
        for moves, kept in ((True, False), (False, True)):
            with self.subTest(moves=moves):
                self.setting(display__wf_moves=moves)
                self.radio(hz=14_100_000)
                self.screen.lines(330)
                before = self.screen.picture()
                self.radio(hz=14_105_000)
                after = self.screen.picture()
                signals = (420, 255, 800, 400)
                self.assertEqual(self.same(before, after, signals), kept)

    def test_the_band_can_stand_still(self):
        self.setting(display__wf_view="fixed")
        scale = (0, 207, 800, 231)
        before = self.screen.picture()
        self.radio(hz=14_120_000)
        self.assertTrue(self.same(before, self.screen.picture(), scale))
        self.radio(hz=14_140_000)  # too near the side
        self.assertFalse(self.same(before, self.screen.picture(), scale))

    def test_a_closer_look_at_morse(self):
        self.setting(display__wf_morse_zoom=4)
        scale = (0, 205, 800, 231)
        self.radio(hz=14_060_000)
        before = self.screen.picture()
        self.radio(mode="cw")
        self.assertFalse(self.same(before, self.screen.picture(), scale))

    def test_nonsense(self):
        for value in (None, -1e300, 1e300, "x", [], {"a": 1}):
            names = [n for n in self.screen.services["Settings"].looks["settings"] if n.startswith("display.") and n != "display.theme"]
            self.setting(**{name: value for name in names})
            for _ in range(2):
                self.screen.lines(40)
                self.screen.picture()
                self.screen.press("f4")

    def test_the_chip_does_not_answer(self):
        self.radio("chip", answering=False)
        picture = self.screen.picture()
        empty = (640, 262, 790, 420)
        self.assertEqual(len(set(picture.crop(empty).getdata())), 1)
        self.screen.lines(40)
        self.assertTrue(self.same(picture, self.screen.picture(), empty))
        self.radio("chip", answering=True)
        self.screen.lines(40)
        self.assertFalse(self.same(picture, self.screen.picture(), WATERFALL))


class FromTheStart(unittest.TestCase):
    """What only shows after a while, or on another sound: the same signals with another setting."""

    def picture(self, settings, program=PROGRAM, sheet=None):
        with s.Screen(program, settings=settings) as screen:
            if sheet:
                screen.type(sheet)
            else:
                screen.lines(330)
            return screen.picture()

    def differs(self, box, *kinds, **where):
        pictures = [self.picture(settings, **where).crop(box) for settings in kinds]
        self.assertIsNone(s.difference(self.picture(kinds[0], **where).crop(box), pictures[0]))
        for i, one in enumerate(pictures):
            for other in pictures[:i]:
                self.assertIsNotNone(s.difference(one, other))

    def test_how_long_peaks_stay(self):
        self.differs((0, 116, 800, 205), *({"display.sp_peak_s": seconds} for seconds in (1, 3, 10)))

    def test_the_sound_view(self):
        on = {"display.sound_view": True}
        box = (590, 250, 796, 384)
        self.differs(box, {}, on, {**on, "display.sound_view_shows": "spectrum"},
                     {**on, "display.sound_view_shows": "waterfall"}, {**on, "display.sound_view_level_db": 20},
                     {**on, "display.sound_view_smoothing": 0}, program=PARTS, sheet="7")

    def test_the_noise_in_the_sound_view_is_dark(self):
        """It's measured where the filter lets something through, and not against the silence beside that."""
        noise = self.picture({"display.sound_view": True}, PARTS, "7").crop((602, 300, 632, 364))
        self.assertLess(s.ImageStat.Stat(noise.convert("L")).mean[0], 60)


class OneBit(Main):
    options = {"settings": {"display.theme": "1bit"}}

    def test_nothing_hides_the_signals(self):
        self.screen.lines(60)
        for box in ((400, 118, 401, 190), (400, 250, 401, 425)):  # the dial's line is whole
            self.assertEqual(self.screen.picture().crop(box).getextrema(), ((0, 0),) * 3)


class Holding(Main):
    """DFN, DFL and KEY have more than fits on five buttons in Settings, and MSG on a page of its own."""
    PAGES = {"key": "settings", "dfn": "settings", "dfl": "settings", "msg": "messages"}

    def test_a_second_hold_does_nothing(self):
        for key, page in self.PAGES.items():
            with self.subTest(key):
                self.screen.press("gen")
                before = self.screen.picture()
                self.screen.hold(key)
                opened = self.screen.picture()
                self.assertEqual(self.shown()["screen"], page)
                self.screen.hold(key)
                self.assertTrue(self.same(opened, self.screen.picture()))
                self.screen.press("f1")
                self.assertEqual(self.shown()["screen"], "main")
                self.assertTrue(self.same(before, self.screen.picture()))

    def test_one_from_another(self):
        self.screen.hold("dfn")
        noise = self.screen.picture()
        self.screen.hold("dfl")
        self.assertFalse(self.same(noise, self.screen.picture()))
        self.screen.press("f1")
        self.assertTrue(self.same(noise, self.screen.picture()))

    def test_it_ends_playback_and_never_sends(self):
        for key in self.PAGES:
            with self.subTest(key):
                self.screen.press("gen", "knob")
                self.screen.tell("Sound", "state", playing={"past": True, "behind_s": 5})
                self.screen.asks()
                self.screen.hold(key)
                self.assertEqual([one[:2] for one in self.screen.asks()], [("listen", "play_stop")])
                self.screen.tell("Sound", "state", playing=None)

    def test_not_while_locked(self):
        self.radio(locked=True)
        for key in ("app", *self.PAGES):
            self.screen.hold(key)
            self.screen.says("Locked. Hold FST to unlock.")
            self.assertEqual(self.shown()["screen"], "main")


class WithChat(Main):
    """Opening Chat, and handing over what is typed. Until there is one, parts.cpp has something in its place."""
    program = PARTS

    def setUp(self):
        super().setUp()
        self.screen.press("gen")
        self.screen.start("Morse")
        self.radio(mode="cw", hz=14_030_000)
        self.screen.asks()

    def chat(self, typed):
        self.assertEqual([self.shown()[what] for what in ("app", "typing")], ["morse", "Chat " + typed])
        self.assertEqual([one for one in self.screen.asks() if one[0] == "send"], [])

    def nothing(self):
        self.assertIsNone(self.app())
        self.screen.says()
        self.asked()

    def test_from_keys_row_and_back(self):
        self.screen.press("key")
        row = self.screen.picture()
        self.screen.press("f3")
        self.chat("")
        self.screen.press("escape")
        self.assertTrue(self.same(row, self.screen.picture()))

    def test_the_first_letter_is_not_lost(self):
        self.screen.type("gm es")
        self.chat("gm es")
        self.screen.press("escape")
        for first in "7/?=.":
            self.screen.type(first)
            self.chat(first)
            self.screen.press("escape")
        self.screen.asks()
        self.screen.type("[ ,-")
        self.nothing()

    def test_only_in_the_morse_part_in_morse(self):
        for mode, hz in ("cw", 14_200_000), ("usb", 14_030_000), ("usb-d", 14_074_000), ("am", 6_070_000):
            with self.subTest(mode):
                self.radio(mode=mode, hz=hz)
                self.screen.asks()
                self.screen.type("a5")
                self.nothing()
        self.radio(mode="cw-r", hz=7_010_000)
        self.screen.type("a")
        self.chat("a")

    def test_not_from_the_hand_microphone(self):
        for down in True, False:
            self.screen.tell("Radio", "mic_key", {"key": "7", "down": down})
        self.nothing()
        self.screen.type("7")
        self.chat("7")

    def test_not_from_a_learnt_key(self):
        self.setting(morse__usb_key="1a86:e026 18 26")
        for code, letter in (18, "e"), (26, "["):
            self.screen.do(f"usb 1a86:e026 {code} {letter}")
        self.screen.rest()
        self.nothing()
        self.screen.do("usb 1a86:e026 19 r")
        self.screen.rest()
        self.chat("r")

    def test_locked(self):
        self.radio(locked=True)
        self.screen.type("a")
        self.screen.says("Locked. Hold FST to unlock.")
        self.assertIsNone(self.app())

    def test_an_app_that_keeps_stopping_stays_closed(self):
        for _ in range(3):
            self.screen.stop("Morse")
            self.screen.start("Morse")
            self.screen.rest()
        self.screen.stop("Morse")
        self.screen.passes(6000)
        self.screen.type("a")
        self.screen.says("Morse keeps stopping. See System, About, Fault reports.")
        self.assertIsNone(self.app())


class StuckKey(Main):
    WORDS = "The Morse key is held down. Check its plug."

    def setUp(self):
        super().setUp()
        self.radio(mode="cw", hz=14_030_000)

    def keys(self, down, why="morse", by="radio"):
        self.screen.tell("Radio", "meter", {"watts": 4.9 if down else 0, "swr": 1.1})
        self.radio(sending={"id": None, "why": why, "by": by, "name": None, "since": 0})

    def series(self, *times_ms, seconds=12):
        """Power on and off in turn, as Radio tells it: every 100 ms."""
        passed = 0
        while passed < seconds * 1000:
            for i, ms in enumerate(times_ms):
                self.keys(i % 2 == 0)
                self.screen.passes(ms)
                passed += ms

    def test_after_ten_seconds_and_as_long_as_it_lasts(self):
        self.keys(True)
        self.screen.passes(9500)
        self.screen.says()
        self.screen.passes(600)
        self.screen.says(self.WORDS)
        self.screen.passes(60_000)
        self.screen.says(self.WORDS)
        self.radio(sending=None)
        self.screen.passes(300)
        self.screen.says()

    def test_dash_after_dash(self):
        self.series(200, 100)  # what a keyer does with a plug that has two poles
        self.screen.says(self.WORDS)

    def test_dash_after_dash_slowly(self):
        self.setting(morse__wpm=5)
        self.series(700, 300)
        self.screen.says(self.WORDS)

    def test_not_while_somebody_keys(self):
        self.series(200, 100, 100, 200)  # A, over and over
        self.screen.says()

    def test_nothing_else_that_sends(self):
        for why, by in ("talk", "radio"), ("morse", "ox62-sound"), ("tune", "ox62-digital"):
            self.keys(True, why, by)
            self.screen.passes(15_000)
            self.screen.says()


class SmallLine(Main):
    def test_what_it_says(self):
        self.changes(SMALL_LINE, lambda: self.setting(transmit__rx_only=True),
                     lambda: self.screen.tell("Sound", "state", recording={"file": "x.wav", "since": 0}))
        only = self.screen.picture()
        self.radio(split=True, xit_hz=50)  # nothing can be sent, so these say nothing
        self.assertTrue(self.same(only, self.screen.picture(), SMALL_LINE))
        self.radio(rit_hz=50)
        self.assertFalse(self.same(only, self.screen.picture(), SMALL_LINE))

    def test_who_has_the_radio(self):
        left = (10, 72, 250, 112)
        self.changes(left, lambda: self.radio(control={"who": "web", "name": "Phone"}),
                     lambda: self.radio(control={"who": "web", "name": "W" * 3000}))


class NameAtTheLeft(Main):
    LEFT = (10, 72, 300, 112)

    def test_a_memory_without_a_name_of_its_own(self):
        """Its name is its frequency and mode, and those stand in the bar already."""
        self.radio(hz=14_200_050)
        band = self.screen.picture()
        memory = {"kind": "memory", "detail": "", "mode": "usb", "hz": 14_200_000}
        self.screen.tell("Stations", "here", {**memory, "name": "14.200 USB"})
        self.assertTrue(self.same(band, self.screen.picture(), self.LEFT))
        self.screen.press("f5")
        self.asked(("listen", "memory_add", {"hz": 14_200_050, "mode": "usb"}))
        for name in "14.200 net", "14.250 USB":
            self.screen.tell("Stations", "here", {**memory, "name": name})
            self.assertFalse(self.same(band, self.screen.picture(), self.LEFT))

    def test_a_band_by_its_name_for_people(self):
        """Radio calls it long_wave."""
        self.screen.tell("Stations", "here", {"kind": "band", "detail": "", "name": "Long wave", "hz": 198_000})
        self.radio(hz=198_000, mode="am", band="long_wave")
        picture = self.screen.picture()
        self.screen.tell("Stations", "here", {"kind": "memory", "detail": "", "mode": "am", "hz": 198_000,
                                              "name": "0.198 AM"})
        self.assertTrue(self.same(picture, self.screen.picture(), self.LEFT))
        self.radio(hz=600_000, band="medium_wave")
        self.assertFalse(self.same(picture, self.screen.picture(), self.LEFT))


if __name__ == "__main__":
    unittest.main(verbosity=2)
