#!/usr/bin/env python3
"""Trouble that can't be seen coming: slow and full cards, services that are late, and hours of nonsense.
tough_test.py DISPLAY PARTS [TEST]..."""

import os
import threading
import unittest

from pretend import ox62, wait_for
from screen_test import Test


class Screenshots(Test):
    """The clock of the tests stands still, so what is said in a row here is all in the same second."""

    def setUp(self):
        super().setUp()
        self.folder = self.screen.root / "data/ox62/screenshots"

    def saved(self):
        return sorted(file.name for file in self.folder.glob("*.png"))

    def slow_card(self, name="20261231-001441-14100000.png"):
        """Writing this file waits, until this lets it go on: a pipe that nobody reads."""
        self.folder.mkdir(parents=True)
        pipe = self.folder / (name + ".part")
        os.mkfifo(pipe)
        return pipe.read_bytes

    def test_two_in_the_same_second_are_two_files(self):
        self.screen.hold("gen")
        wait_for(self.saved, "No screenshot")
        self.screen.press("app")
        self.screen.hold("gen")
        wait_for(lambda: len(self.saved()) == 2, "The second screenshot took the place of the first")
        self.assertEqual(self.saved(), ["20261231-001441-14100000.png", "20261231-001442-14100000.png"])

    def test_nothing_waits_for_a_slow_card(self):
        go_on = threading.Thread(target=self.slow_card())
        self.addCleanup(lambda: go_on.ident or go_on.start())
        self.screen.control.settimeout(20)
        for _ in range(5):
            self.screen.hold("gen")
        self.screen.says("")
        self.screen.hold("gen")  # more than wait at once
        self.screen.says("Wait a moment. The last ones aren't saved yet.")
        self.screen.press("band_up")
        self.asked(("listen", "band", {"by": 1}))
        go_on.start()
        wait_for(lambda: len(self.saved()) == 5, "They weren't saved after all")

    def test_a_card_that_cannot_be_written(self):
        self.folder.parent.mkdir(parents=True, exist_ok=True)
        self.folder.write_text("in the way")
        self.screen.hold("gen")
        wait_for(lambda: self.said("Couldn't save it. The card may be full."), "Nothing says that it wasn't saved")

    def test_a_card_that_cannot_be_deleted_from(self):
        file = "20261231-001441-14100000.png"
        (self.folder / file / "something").mkdir(parents=True)
        with self.assertRaisesRegex(ox62.Refused, "Couldn't delete it"):
            self.page("change", "picture_delete", file=file)

    def said(self, words):
        try:
            return self.screen.says(words) is None
        except RuntimeError:
            return False


class Late(Test):
    """Services that only answer when you've long gone on with something else."""

    def test_the_app_for_this_frequency(self):
        stations = self.screen.services["Stations"]
        self.screen.tell("Radio", "state", hz=9_650_000, mode="am")
        stations.waits = {"names"}
        self.screen.do("hold app")
        wait_for(lambda: stations.waiting, "Nobody asked who is here")
        self.screen.do("press app")
        wait_for(lambda: self.shown()["screen"] == "apps", "APP doesn't open the apps")
        stations.answer_now()
        self.screen.rest()
        self.assertEqual(self.shown()["screen"], "apps")
        self.screen.press("app")
        self.screen.hold("app")
        self.assertEqual(self.shown()["app"], "broadcasts")


class Nonsense(Test):
    """Numbers that no service should ever say. The build with the memory checks is the strict one."""

    def test_a_filter_beyond_everything(self):
        least, most = -2_147_000_000, 2_147_000_000  # an int still takes them, but not their sums
        self.screen.press("dfl")
        for mode in ("usb", "cw", "am"):
            for low, high in ((least, most), (most, least), (most, most)):
                self.screen.tell("Radio", "state", mode=mode, low_hz=low, high_hz=high)
                self.screen.press("f4")
                self.screen.turn("inner", 1)
                self.screen.press("f5")
                self.screen.turn("inner", -1)
        self.screen.services["Settings"].tell("settings", {"filter.voice.3.low_hz": least, "filter.am.1.width_hz": least})
        self.screen.rest()
        self.screen.asks()
        self.screen.tell("Radio", "state", mode="usb", low_hz=100, high_hz=2600)
        self.screen.passes(1100)
        self.screen.press("f4")
        self.screen.turn("inner", 1)
        self.asked(("listen", "filter", {"low_hz": 50, "high_hz": 2650}))


if __name__ == "__main__":
    unittest.main()
