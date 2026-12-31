#!/usr/bin/env python3
"""Radio, Settings and Sound together. The chip has one wire for all that Linux plays, and it leads to the speaker or to
the air, so this is about what comes out where. Run with:

    tests/run-here.sh BUILD-FOLDER -- tests/whole/sound_test.py [TEST...]
"""

import os
import subprocess
import time
import unittest
import wave

import numpy as np

from ox62 import until
from radio_test import OnTheRadio


class Sound(OnTheRadio):
    def log(self, name):
        return os.path.join(os.environ["OX62_LOGS"], name)

    def play(self, where, hz, seconds):
        player = subprocess.Popen(["pw-play", "--target", where, self.tone(hz, seconds)])
        self.addCleanup(player.wait)
        return player

    def test_a_person_hears_what_is_played(self):
        self.play("ox62.speaker", 1000, 2).wait()
        self.assertTrue(until(lambda: self.chip()["voice_recorder"] == 0, 3), "the receiver didn't come back")
        self.assertAlmostEqual(self.pitch(self.log("speaker.wav"))[1], 1000, delta=5)
        self.assertEqual(self.air(), [])

    def test_what_plays_to_a_person_never_goes_out(self):
        self.play("ox62.speaker", 700, 5)
        self.assertTrue(until(lambda: self.chip()["voice_recorder"] == 1, 3), "nobody hears it")
        time.sleep(0.5)
        lease = self.start(why="message", sound="linux")
        self.assertEqual(self.wait_on_air()["who"], "linux")
        time.sleep(0.5)
        self.play("ox62.send", 1500, 1.5)
        time.sleep(1.5)
        self.bus.send("Radio", "stop", id=lease)
        self.wait_quiet(0.3)
        sent = self.air()[0]
        self.assertGreater(self.strength(1500, sent), 0.5)
        self.assertLess(self.strength(700, sent), 0.01, "the speaker's sound is on the air")

    def strength(self, hz, sent):
        """How much of a transmission is this tone: 1 for all of it."""
        with wave.open(self.log("on-air.wav")) as f:
            f.setpos(sent["wav_from"])
            x = np.frombuffer(f.readframes(sent["wav_to"] - sent["wav_from"]), "<i2").astype(float)
        power = np.abs(np.fft.rfft(x * np.hanning(len(x)))) ** 2
        at = round(hz * len(x) / 48000)
        return power[at - 5 : at + 6].sum() / power.sum()


if __name__ == "__main__":
    unittest.main()
