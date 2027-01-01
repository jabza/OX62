#!/usr/bin/env python3
"""What the screen shows of a WR12 and of a network cable, and the two questions: wr12_test.py DISPLAY PARTS [TEST]..."""

import unittest

import settings_world as world
from screen_test import Test

NONE = {"shown": False, "on": False, "question": None, "words": "Not in use", "news": None, "others": []}
IS_IT_ONE = {"shown": True, "question": "is_it_one", "words": "Is it one?"}
IS_IT_OUT = {"shown": True, "on": True, "question": "is_it_out", "words": "Pulled out while it listened"}
ONE = ("Is this a WR12? | Some GPS receivers look the same to the radio. | "
       "Nothing can be sent until you say which it is.")
OUT = ("Is the WR12 out of the antenna line? | It was unplugged while it listened, and sending into it could break it. | "
       "Take it out, or plug it in again.")


class Wr12(Test):
    options = {"settings": {"display.last_app": "settings", "display.settings_page": "Radio"}}

    def setUp(self):
        super().setUp()
        self.wr12()

    def wr12(self, **now):
        self.screen.tell("Radio", "wr12", {**NONE, **now})

    def says(self, words=""):
        self.screen.says(words)

    def answers(self, on):
        self.asked(("change", "wr12", {"on": on}))

    def test_is_it_one(self):
        for key, on in (("f4", False), ("f5", True)):
            with self.subTest(key):
                self.wr12(**IS_IT_ONE)
                self.says(ONE)
                self.screen.press(key)
                self.answers(on)
                self.says()
                self.wr12()

    def test_is_it_out(self):
        self.wr12(**IS_IT_OUT)
        self.says(OUT)
        self.screen.press("f4", "f3", "f2")  # no such button
        self.asked()
        self.says(OUT)
        self.screen.press("f5")
        self.answers(False)
        self.says()

    def test_closing_it_answers_nothing(self):
        for question, words in ((IS_IT_ONE, ONE), (IS_IT_OUT, OUT)):
            for key in ("f1", "gen", "app", "escape"):
                with self.subTest(f"{words} {key}"):
                    self.wr12(**question)
                    self.says(words)
                    self.screen.press(key)
                    self.says()
                    self.asked()
                    self.wr12(**question, others=["ttyACM3"])  # the same question doesn't come again by itself
                    self.says()
                    self.wr12()

    def test_it_goes_when_the_question_does(self):
        self.wr12(**IS_IT_OUT)
        self.says(OUT)
        self.wr12(shown=True, on=True, words="Ready")  # plugged in again
        self.says()
        self.wr12(**IS_IT_ONE)
        self.says(ONE)
        self.wr12(**IS_IT_OUT)
        self.says(OUT)

    def test_it_is_answered_at_the_radio(self):
        for question, words, keys in ((IS_IT_ONE, ONE, ("f4", "f5")), (IS_IT_OUT, OUT, ("f5",))):
            for key in keys:
                with self.subTest(f"{words} {key}"):
                    self.wr12(**question)
                    self.page("change", "press", key=key)
                    self.asked()
                    self.says("Answer this at the radio.")
                    self.screen.passes(10_000)
                    self.says(words)  # nobody has answered it
                    self.wr12()

    def test_its_row_comes_and_goes(self):
        self.screen.press("app", "knob")
        box = (400, 60, 800, 420)
        without = self.screen.picture("without")
        self.wr12(shown=True, on=True, words="Ready")
        ready = self.screen.picture("ready")
        self.assertFalse(self.same(without, ready, box))
        self.wr12(shown=True, on=True, words="Listening")
        self.assertFalse(self.same(ready, self.screen.picture("listening"), box))
        self.wr12()
        self.assertTrue(self.same(without, self.screen.picture("gone"), box))

    def to_its_row(self, **now):
        self.wr12(shown=True, **now)
        self.screen.press("f1", "gen", "app", "knob")
        at = [row["name"] for row in world.ROWS if row.get("page") == "Radio" and "hidden_until" not in row]
        self.screen.turn("outer", at.index("radio.wr12"))
        self.screen.asks()

    def test_the_switch(self):
        self.to_its_row(on=True, words="Ready")
        self.screen.press("knob")
        self.answers(False)
        self.wr12(shown=True, on=False)
        self.screen.press("knob")
        self.answers(True)
        self.page("change", "press", key="knob")
        self.asked()
        self.says("Change this at the radio.")

    def test_its_row_asks_again(self):
        self.to_its_row(**{key: value for key, value in IS_IT_ONE.items() if key != "shown"})
        self.says()
        self.screen.press("knob")
        self.asked()
        self.says(ONE)
        self.screen.press("f5")
        self.answers(True)

    def test_news_is_said_once(self):
        news = {"number": 4, "text": "The WR12 is ready. The dial goes up to 1 GHz now.", "good": True}
        self.wr12(news=news)
        self.says(news["text"])
        self.screen.passes(20_000)
        self.says()
        self.wr12(news=news, words="Ready")
        self.says()
        self.wr12(news={"number": 5, "text": "The WR12 can't hear 155.000 MHz.", "good": False})
        self.says("The WR12 can't hear 155.000 MHz.")

    def test_what_was_said_before_display_began_is_no_news(self):
        self.wr12(news={"number": 2, "text": "Old.", "good": True})
        self.says("Old.")
        self.screen.display.terminate()
        self.screen.display.wait(20)
        self.screen.start_display()
        self.says()
        self.wr12(news={"number": 3, "text": "New.", "good": True})
        self.says("New.")

    def test_the_tag(self):
        self.screen.press("gen")
        bar = (0, 60, 800, 130)
        without = self.screen.picture("without")
        self.screen.tell("Radio", "state", wr12=True)
        with_it = self.screen.picture("with")
        self.assertFalse(self.same(without, with_it, bar))
        self.screen.tell("Radio", "state", wr12=False)
        self.assertTrue(self.same(without, self.screen.picture("again"), bar))

    def test_go_to_up_there(self):
        self.screen.press("gen")
        for top, typed, hz in ((1_000_000_000, "433", 433_000_000), (1_000_000_000, "1000", 1_000_000_000),
                               (1_000_000_000, "1001", 1_001_000), (137_000_000, "433", 433_000)):
            with self.subTest(f"{typed}, up to {top}"):
                self.screen.tell("Radio", "bands", {"tunes": [{"from_hz": 100_000, "to_hz": top}]})
                for down in (True, False):
                    self.screen.tell("Radio", "mic_key", {"key": "f_inp", "down": down})
                self.screen.type(typed)
                self.screen.press("f5")
                self.asked(("listen", "tune", {"hz": hz}))

    def test_nonsense(self):
        for now in (None, 7, [], "x", {"question": 7}, {"question": "what"}, {"news": "x"}, {"news": {"number": "x"}},
                    {"shown": 7, "on": "x", "words": None, "question": ["is_it_one"]}):
            with self.subTest(str(now)):
                self.screen.tell("Radio", "wr12", now)
                self.screen.press("f1")
                self.assertIsNone(self.screen.display.poll())
        self.screen.asks()
        self.wr12()
        self.wr12(**IS_IT_ONE)
        self.says(ONE)


class Cable(Test):
    place = (5, 30, 65, 64)  # of the first small icon

    def network(self, **now):
        self.screen.tell("System", "network", **{"state": "off", "internet": "", "cable_state": "none", **now})
        return self.screen.picture("network")

    def test_a_plug_while_the_internet_comes_by_cable(self):
        dark = self.network()
        wifi = self.network(state="joined", internet="wifi")
        plug = self.network(state="joined", internet="cable", cable_state="connected")
        for a, b in ((dark, wifi), (wifi, plug), (dark, plug)):
            self.assertFalse(self.same(a, b, self.place))
        self.assertTrue(self.same(plug, self.network(internet="cable", cable_state="connected"), self.place))
        # A computer without internet doesn't take Wi-Fi's place.
        self.assertTrue(self.same(wifi, self.network(state="joined", internet="wifi", cable_state="no_internet"),
                                  self.place))


if __name__ == "__main__":
    unittest.main()
