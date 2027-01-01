#!/usr/bin/env python3
"""A picture out through the transmitter of the pretend radio, and the same sound in again through its receiver. And a
weather chart, made here by hand, so that a mistake which our reader shares with our own pretend charts would show. Run
with:

    tests/run-here.sh --only "radio settings digital" BUILD-FOLDER -- src/digital/pictures/whole_test.py [TEST...]
"""

import os
import sys
import unittest
import wave

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.join(os.path.dirname(os.path.realpath(__file__)), "../../../tests/whole"))
from ox62 import Bus, until  # noqa: E402
from radio_test import OnTheRadio  # noqa: E402

RATE = 12000


def chart(lines=60):
    """A start tone, 20 black lines with a white pulse, a chart with a black stripe in the third quarter, a stop tone."""

    def square(hz, s):
        return (np.arange(int(s * RATE)) / RATE * hz * 2).astype(int) % 2

    at = np.arange(RATE // 2) / (RATE // 2)
    pulse = (at > 0.95).astype(int)
    line = ((at < 0.5) | (at > 0.75)).astype(int)
    white = np.concatenate([square(300, 5), *[pulse] * 20, *[line] * lines, square(450, 5), np.zeros(5 * RATE, int)])
    return np.sin(2 * np.pi * np.cumsum(1500 + 800 * (white - 0.5)) / RATE)


class Pictures(OnTheRadio):
    def setUp(self):
        super().setUp()
        self.set({"me.call": "Q0ABC", "me.grid": "IO91WM", "transmit.digital_max_watts": 5})
        self.assertTrue(until(lambda: self.bus.there("Digital"), 10))
        self.screen = Bus(service="Display")
        self.addCleanup(self.screen.close)
        self.addCleanup(self.pretend.quiet)
        self.pretend.quiet()

    def play(self, sound, hz):
        path = os.path.join(os.environ["OX62_LOGS"], "picture.wav")
        with wave.open(path, "wb") as f:
            f.setparams((1, 2, RATE, 0, "NONE", ""))
            # The pretend radio stands still while it reads the file, and nothing of it may be lost by that. It's a small
            # one, as after a long stop PipeWire plays what is in the pipe faster for minutes, and the lines get shorter.
            quiet = np.zeros(3 * RATE)
            f.writeframes((np.concatenate([quiet, sound, quiet]) * 32000).astype("<i2").tobytes())
        self.pretend.play(file=path, hz=hz, dbm=-50)

    def saved(self, *where):
        with Image.open(os.path.join(os.environ["OX62_ROOT"], *where)) as picture:
            return np.asarray(picture.convert("RGB")).astype(float)

    def test_a_picture_out_and_in(self):
        self.screen.listen("Digital", "open", mode="sstv", kind="")
        self.assertTrue(until(lambda: self.state()["borrowed"] and self.state()["hz"] == 14230000, 5))
        self.assertTrue(until(lambda: self.bus.look("Digital", "state")["can_send"] is None, 6))
        self.screen.change("Digital", "picture_try", words="cq", kind="Robot 36")
        self.assertTrue(until(lambda: self.bus.look("Digital", "picture_to_send"), 5))
        sent_picture = self.saved("run/ox62", self.bus.look("Digital", "picture_to_send")["file"])

        self.screen.send("Digital", "picture", words="cq", kind="Robot 36")
        self.wait_on_air(4)
        self.wait_quiet(45)
        sent = self.air()[-1]
        self.assertEqual(sent["hz"], 14230000)
        self.assertAlmostEqual(sent["seconds"], 37, delta=1)
        with wave.open(os.path.join(os.environ["OX62_LOGS"], "on-air.wav")) as f:
            f.setpos(sent["wav_from"])
            sound = np.frombuffer(f.readframes(sent["wav_to"] - sent["wav_from"]), "<i2") / 32768
        sound = sound[: sound.size // 4 * 4].reshape(-1, 4).mean(axis=1)  # nothing in it is above 2,400 Hz
        self.assertLess(np.abs(sound).max(), 0.85)

        self.assertEqual(self.bus.look("Digital", "pictures")["pictures"], [], "it read its own")
        self.play(sound / np.abs(sound).max(), 14230000)
        self.assertTrue(until(lambda: self.bus.look("Digital", "picture_now"), 15), "nothing came in")
        self.assertTrue(until(lambda: not self.bus.look("Digital", "picture_now"), 50))
        self.assertTrue(until(lambda: self.bus.look("Digital", "pictures")["pictures"][0]["complete"], 5))
        found = self.bus.look("Digital", "pictures")["pictures"]
        self.assertEqual([(p["kind"], p["hz"], p["yours"]) for p in found], [("Robot 36", 14230000, False)])
        came = self.saved("data/ox62/pictures", found[0]["file"])
        self.assertEqual(came.shape, sent_picture.shape)
        off = np.sqrt(np.mean((came - sent_picture) ** 2))
        print(f"the picture came back with {20 * np.log10(255 / off):.1f} dB")
        self.assertLess(off, 40)

    def test_a_chart(self):
        weather = Bus(service="Activity")
        self.addCleanup(weather.close)
        self.tune(7878600, "usb")
        weather.listen("Digital", "open", mode="wefax", kind="")
        self.play(chart(), 7878600)
        self.assertTrue(until(lambda: self.bus.look("Digital", "chart"), 30), "no chart")
        self.assertTrue(until(lambda: self.bus.look("Digital", "chart")["ended"], 60))
        now = self.bus.look("Digital", "chart")
        weather.listen("Digital", "close")
        print(now)
        self.assertTrue(now["complete"])
        self.assertAlmostEqual(now["lines"], 60, delta=3)
        self.assertGreater(now["mark"], 50)
        across = self.saved("data/ox62/pictures", now["file"])[10:-10, :, 0].mean(axis=0)
        black = np.flatnonzero(across < 128)
        black = black[(black > 100) & (black < 1700)]  # without its edges
        self.assertAlmostEqual(black[0] / across.size, 0.5, delta=0.01)
        self.assertAlmostEqual(black[-1] / across.size, 0.75, delta=0.01)


if __name__ == "__main__":
    unittest.main(verbosity=2)
