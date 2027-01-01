#!/usr/bin/env python3
"""Radio, Settings, Sound and Morse together, with stations that send Morse on the pretend band. Run with:

    tests/run-here.sh --only "radio settings sound morse" --radio --quiet-band BUILD-FOLDER -- tests/whole/morse_test.py [TEST...]
"""

import os
import time
import unittest

from ox62 import Bus, Refused, until
from radio_test import OnTheRadio

DIAL = 14030000


class OnTheKey(OnTheRadio):
    def setUp(self):
        super().setUp()
        self.set({"me.call": "Q0ABC", "me.name": "Ada", "morse.wpm": 25, "morse.tone_hz": 600, "morse.tone_volume": 40})
        self.pretend.quiet()
        self.tune(DIAL, "cw")
        self.assertTrue(until(lambda: self.bus.there("Morse"), 10))
        self.screen = Bus(service="Display")
        self.addCleanup(self.screen.close)
        self.assertTrue(until(lambda: self.state()["borrowed"] is None, 3), "still open from the test before")

    def morse(self, what):
        return self.bus.look("Morse", what)

    def news(self, text):
        self.assertTrue(until(lambda: (self.morse("news") or {}).get("text") == text, 5), self.morse("news"))

    def lines(self):
        return [(">" if x["yours"] else "") + x["text"] for x in self.morse("text")["lines"]]

    def open_chat(self):
        self.screen.listen("Morse", "chat_open")
        self.assertTrue(until(lambda: self.morse("chat")["can_send"] is None, 5), self.morse("chat")["can_send"])
        time.sleep(1.1)

    def hear(self, text, above_hz, wpm=28):
        """Q1ABC sends this, so far above the dial, and was read."""
        before = len(self.lines())
        seconds = self.pretend.station(text=text, hz=self.state()["hz"] + above_hz, wpm=wpm, dbm=-65, begin_s=2)
        self.assertTrue(until(lambda: len(self.lines()) > before, seconds + 5), "nobody was read")
        self.assertTrue(until(lambda: self.morse("chat")["off_hz"], 3), "nobody's tone was found")
        self.assertAlmostEqual(self.morse("chat")["off_hz"] or -above_hz, -above_hz, delta=5)
        self.assertTrue(until(lambda: self.lines()[-1].endswith(text[-12:]), seconds + 5), self.lines())
        self.assertTrue(until(lambda: self.morse("contact")["call"] == "Q1ABC", 3), self.lines())
        time.sleep(1.1)  # for a second after the callsign has changed, Send only says so

    def message_is_out(self):
        self.assertTrue(until(lambda: self.morse("chat")["sending"] is None, 30))
        self.wait_quiet(1)


class Chat(OnTheKey):
    def test_onto_their_frequency(self):
        """On both sides and in both modes: the dial goes where the station is, and only then the radio sends."""
        for mode, above in (("cw", 200), ("cw-r", -200)):
            with self.subTest(mode=mode, above=above):
                self.tune(DIAL, mode)
                self.open_chat()
                before = len(self.air())
                self.hear("CQ CQ DE Q1ABC Q1ABC K", above)
                self.screen.send("Morse", "message", n=2)
                self.wait_on_air(3)
                self.message_is_out()
                sent = self.air()[before:]
                for one in sent:
                    self.assertAlmostEqual(one["hz"], DIAL + above, delta=10)
                self.assertEqual(self.state()["mode"], mode)
                self.assertEqual(self.lines()[-1], ">Q1ABC DE Q0ABC Q0ABC K")
                self.screen.listen("Morse", "chat_close")
                self.assertTrue(until(lambda: self.state()["borrowed"] is None, 3))
                self.assertEqual(self.state()["hz"], DIAL)

    def test_past_the_edge_of_the_band(self):
        """They are 150 Hz outside what you may send on. The dial may go there, the transmitter doesn't come on."""
        self.tune(14000050, "cw")
        self.open_chat()
        self.hear("DE Q1ABC Q1ABC K", -150)
        self.pretend.forbid(why="it's outside the band")
        self.screen.send("Morse", "message", n=2)
        self.assertTrue(until(lambda: self.morse("chat")["sending"] is None, 5))
        self.assertTrue(self.morse("news")["text"])
        time.sleep(1)
        self.assertEqual(self.air(), [])

    def test_a_hand_on_the_key(self):
        self.open_chat()
        self.screen.send("Morse", "say", text="PARIS PARIS PARIS PARIS PARIS")
        self.screen.send("Morse", "say", text="TEST")
        self.wait_on_air(3)
        self.assertTrue(until(lambda: self.morse("chat")["sending"]["done"] > 5, 8))
        self.pretend.press(what="key", seconds=0.6)
        self.assertTrue(until(lambda: self.morse("chat")["sending"] is None, 2))
        self.wait_quiet(2)
        on_air = len(self.air())
        time.sleep(1.5)
        self.assertEqual(len(self.air()), on_air, "the second one went out")

    def test_by_hand(self):
        """What you key is read from the tone the chip makes for it."""
        self.open_chat()
        time.sleep(1.5)
        seconds = self.pretend.key(text="CQ DE Q0ABC K", wpm=24)
        self.assertTrue(until(lambda: self.lines() and self.lines()[-1] == ">CQ DE Q0ABC K", seconds + 3), self.lines())
        self.assertAlmostEqual(self.morse("reading")["wpm"], 24, delta=2)

    def test_killed_while_sending(self):
        self.open_chat()
        self.screen.send("Morse", "say", text="PARIS PARIS PARIS PARIS PARIS")
        self.wait_on_air(3)
        self.kill("Morse")
        self.wait_quiet(1.3)
        time.sleep(1)
        self.assertFalse(self.on_air())
        self.assertTrue(until(lambda: self.state()["borrowed"] is None, 2))

    def test_the_screen_is_gone(self):
        self.open_chat()
        self.screen.send("Morse", "say", text="PARIS PARIS PARIS PARIS PARIS")
        self.wait_on_air(3)
        self.screen.close()
        self.wait_quiet(1)
        self.assertTrue(until(lambda: not self.morse("chat")["open"], 2))
        self.assertTrue(until(lambda: self.state()["borrowed"] is None, 2))


class Lessons(OnTheKey):
    """The pretend radio calls any transmission a breach here."""

    def open_lesson(self, name):
        self.screen.change("Morse", "practice_open")
        self.screen.change("Morse", "lesson", name=name)
        self.assertTrue(until(lambda: self.state()["tone_only"], 5))
        self.pretend.forbid(why="a lesson is open")

    def nothing_goes_out(self, text="E E"):
        """Somebody keys on, and the radio stays off the air."""
        time.sleep(self.pretend.key(text=text, wpm=20) + 0.5)
        self.assertEqual(self.air(), [])

    def started(self):
        try:
            self.screen.change("Morse", "start")
        except Refused:
            return False
        return True

    def start(self):
        # Radio's word that it's safe reaches Morse a moment later than it reaches us.
        self.assertTrue(until(self.started, 3))
        self.assertTrue(until(lambda: self.morse("practice")["doing"] == "playing", 2))
        time.sleep(1.2)

    def test_the_key_is_read(self):
        """Outside the ham bands the chip gives the key no tone, so the lesson moves."""
        self.tune(9500000, "am")
        self.open_lesson("free")
        self.assertTrue(self.state()["band"], self.state()["hz"])
        self.assertEqual(self.state()["mode"], "cw")
        time.sleep(0.5)
        seconds = self.pretend.key(text="PARIS 73", wpm=24)
        self.assertTrue(until(lambda: self.morse("practice")["text"].strip() == "PARIS 73", seconds + 3),
                        self.morse("practice")["text"])  # fmt: skip
        self.assertEqual(self.air(), [])
        self.screen.change("Morse", "practice_close")
        self.assertTrue(until(lambda: self.state()["borrowed"] is None, 3))
        self.assertEqual((self.state()["hz"], self.state()["mode"]), (9500000, "am"))

    def test_a_lesson(self):
        """With a straight key, as slow as what was played."""
        self.set({"morse.key": "straight"})
        self.open_lesson("letters")
        self.screen.change("Morse", "at_a_time", n=2)
        self.start()
        self.assertTrue(until(lambda: self.morse("practice")["doing"] == "your_turn", 10), self.morse("practice"))
        group = self.morse("practice")["played"]
        seconds = self.pretend.key(text=group, wpm=self.morse("practice")["wpm"])
        self.assertTrue(until(lambda: self.morse("practice")["doing"] == "right", seconds + 3), self.morse("practice"))
        self.assertEqual(self.air(), [])
        self.screen.change("Morse", "stop")

    def test_morse_falls_over(self):
        self.open_lesson("letters")
        self.start()
        self.kill("Morse")
        self.nothing_goes_out()
        self.assertTrue(until(lambda: self.bus.there("Morse"), 10))
        self.nothing_goes_out()
        self.assertFalse(self.morse("practice")["open"])
        # A person's touch ends the lock.
        self.pretend.forbid()
        self.screen.listen("Radio", "touched")
        self.assertTrue(until(lambda: not self.state()["tone_only"], 3), "it stays unable to send")

    def test_the_screen_falls_over(self):
        """Morse closes the lesson then. Nobody at the key did, and what they key was only a tone."""
        self.open_lesson("free")
        self.screen.close()
        self.nothing_goes_out()
        self.assertTrue(until(lambda: self.state()["borrowed"] is None, 3))
        self.nothing_goes_out()
        self.pretend.forbid()
        self.listen("touched")
        self.assertTrue(until(lambda: self.state()["can_send"] is None, 3), "it stays unable to send")

    def test_all_fall_over(self):
        """Morse, and then Radio: nobody who is left was there when it was a lesson."""
        self.open_lesson("letters")
        self.start()
        self.kill("Morse")
        self.kill("Radio")
        self.nothing_goes_out()
        self.assertTrue(until(self.answering, 15))
        self.nothing_goes_out()
        self.assertTrue(until(lambda: self.bus.there("Morse"), 10))
        self.nothing_goes_out()

    def test_radio_falls_over(self):
        self.open_lesson("letters")
        self.start()
        self.kill("Radio")
        self.nothing_goes_out()
        self.assertTrue(until(self.answering, 15))
        self.assertTrue(until(lambda: self.morse("practice")["doing"] == "stopped", 3))
        self.nothing_goes_out()
        # It was borrowed again, and the lesson can go on.
        self.assertTrue(until(lambda: self.state()["tone_only"], 8))
        self.start()
        self.nothing_goes_out()

    def test_sound_falls_over(self):
        self.open_lesson("letters")
        self.start()
        self.kill("Sound")
        self.nothing_goes_out()
        self.assertTrue(until(lambda: self.bus.there("Sound"), 10))
        self.screen.change("Morse", "stop")
        time.sleep(0.3)
        self.start()
        self.nothing_goes_out()


if __name__ == "__main__":
    unittest.main()
