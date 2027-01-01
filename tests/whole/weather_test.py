#!/usr/bin/env python3
"""Weather's half that needs the radio: ship warnings and charts, with the real Radio, Settings, Digital and Online on
the pretend radio. No site is asked for anything, as its port is a closed one. Run with:

    OX62_ONLINE_TEST_PORT=9 tests/run-here.sh --only "radio settings stations digital online" BUILD-FOLDER -- \\
        tests/whole/weather_test.py [TEST...]
"""

import os
import unittest
import wave

import numpy as np

from ox62 import Bus, Refused, until
from radio_test import OnTheRadio

CODES = bytes.fromhex("71275C65356C564B59743C534E4D475A3A556917391E722E6A63")
LETTERS = dict(zip("ABCDEFGHIJKLMNOPQRSTUVWXYZ", CODES))
FIGURES = dict(zip("-?:~3~~~8~().,9014'57=2/6+", CODES))  # ~: nothing we send
GALE = "ZCZC EB23\nGALE WARNING\nNORTH SEA SOUTHWEST 8 LATER 9\nNNNN\n"


def navtex(text):
    """What a NavTex station sends, as sound: 100 bits a second, each letter twice, five places apart."""
    codes, in_letters = [], True
    for c in text:
        table = LETTERS if c in LETTERS else FIGURES if c in FIGURES else None
        if table and (table is LETTERS) != in_letters:
            in_letters = not in_letters
            codes.append(0x2D if in_letters else 0x36)
        codes += [table[c]] if table else [0x1D] if c == " " else [0x0F, 0x1B]
    places = [0x33, 0x78] * (60 + len(codes) + 30)
    for i, code in enumerate(codes):
        places[120 + 2 * i] = places[120 + 2 * i + 5] = code
    bits = np.array([code >> bit & 1 for code in places for bit in range(6, -1, -1)])
    hz = np.repeat(np.where(bits, 1085, 915), 120)
    return 0.3 * np.sin(2 * np.pi * np.cumsum(hz) / 12000)


class Weather(OnTheRadio):
    def setUp(self):
        super().setUp()
        self.set({"me.grid": "IO91WM"})
        self.assertTrue(until(lambda: self.bus.there("Weather") and self.bus.there("Digital"), 10))
        self.screen = Bus(service="Display")
        self.addCleanup(self.screen.close)
        self.addCleanup(self.pretend.quiet)
        self.set({"radio.nr": True, "radio.nb": True})
        self.addCleanup(lambda: self.set({"radio.nr": False, "radio.nb": False}))
        self.listen("filter", low_hz=300, high_hz=2500)
        self.before = self.state()
        self.assertTrue(until(lambda: self.chip()["nr"] and self.chip()["nb"], 2))

    def weather(self, action, **args):
        return self.screen.call("Weather", "listen", action, args)

    def receiving(self):
        return self.bus.look("Weather", "receiving")

    def digital(self):
        return self.bus.look("Digital", "state")

    def put_back(self):
        """All that was borrowed is as it was, in the chip as well."""
        self.assertTrue(until(lambda: self.state()["borrowed"] is None, 3), "still borrowed")
        now = self.state()
        for what in ("hz", "mode", "low_hz", "high_hz", "preset", "muted", "split"):
            self.assertEqual(now[what], self.before[what], what)
        self.assertTrue(until(lambda: self.chip()["hz_a"] == 14200000 and self.chip()["nr"] and self.chip()["nb"], 2))
        self.assertTrue(until(lambda: self.digital()["mode"] is None, 2))
        self.assertEqual(self.receiving()["what"], "")
        self.assertEqual(self.air(), [], "it transmitted")

    def begin(self, what, mode, hz):
        self.weather("open", view=what)
        self.weather("listen", what=what)
        self.assertTrue(until(lambda: self.digital()["mode"] == mode, 5), (self.receiving(), self.digital()))
        self.assertEqual(self.digital()["by"], "online")
        self.assertEqual(self.receiving()["what"], what)
        self.assertEqual(self.state()["hz"], hz)
        self.assertEqual(self.state()["borrowed"]["by"], "online")
        self.assertTrue(until(lambda: self.chip()["hz_a"] == hz and not self.chip()["nr"] and not self.chip()["nb"], 2))
        self.refused(self.bus.send, "Radio", "start", why="talk", sound="mic")

    # ----

    def test_a_ship_warning(self):
        self.weather("channel", hz=518000)
        self.begin("ships", "navtex", 517000)
        path = os.path.join(os.environ["OX62_LOGS"], "navtex.wav")
        with wave.open(path, "wb") as f:
            f.setparams((1, 2, 12000, 0, "NONE", ""))
            f.writeframes((navtex(GALE) * 32767).astype("<i2").tobytes())
        self.pretend.play(file=path, hz=517000, kind="usb", dbm=-60)
        got = until(lambda: self.bus.look("Weather", "ships")["messages"], 45)
        self.assertTrue(got, "nothing was read")
        self.assertIn("NORTH SEA SOUTHWEST 8 LATER 9", got[0]["text"])
        self.assertEqual((got[0]["channel_hz"], got[0]["missing"], got[0]["opened"]), (518000, 0, False))
        self.weather("listen", what="")
        self.put_back()

    def test_charts(self):
        self.weather("area", name="Europe")
        self.weather("frequency", hz=4610000)
        self.begin("charts", "wefax", 4608500)
        # Another frequency while it listens. What was borrowed stays borrowed.
        self.weather("frequency", hz=8040000)
        self.assertTrue(until(lambda: self.chip()["hz_a"] == 8038500, 5), self.receiving())
        # A touch of the tuning knob only ends it, and says so.
        self.screen.listen("Radio", "touched")
        self.put_back()
        self.assertTrue(until(lambda: self.receiving()["why"], 2))
        # And so does a screen that is gone.
        self.begin("charts", "wefax", 8038500)
        self.screen.close()
        self.put_back()
        self.screen = Bus(service="Display")
        self.addCleanup(self.screen.close)

    def test_mcp_moves_nothing(self):
        with Bus(service="Mcp") as mcp:
            for what, args in {
                "listen": {"what": "ships"},
                "channel": {"hz": 490000},
                "frequency": {"hz": 0},
                "area": {"name": "Europe"},
            }.items():
                with self.assertRaises(Refused):
                    mcp.call("Weather", "listen", what, args)
        self.assertIsNone(self.state()["borrowed"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
