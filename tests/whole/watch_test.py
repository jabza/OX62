#!/usr/bin/env python3
"""A watch with Sound: what Scanner hears is on the card, and can be played and kept. Run with:

    tests/run-here.sh BUILD-FOLDER -- tests/whole/watch_test.py
"""

import os
import signal
import time
import unittest

from ox62 import until
from scanner_test import Scanner


class Recording(Scanner):
    def setUp(self):
        super().setUp()
        self.assertTrue(until(lambda: self.bus.there("Sound"), 10))
        self.pretend.quiet()

    def path(self, *more):
        return os.path.join(os.environ["OX62_ROOT"], "data/ox62", *more)

    def rows(self, id):
        return self.look("watch", id=id)["rows"]

    def heard(self, rows, seconds=4):
        """Starts a watch, has somebody talk, and waits until that is over. Answers the watch and its mark."""
        id = self.scan("watch_start", rows=rows, until=0)["id"]
        self.addCleanup(self.ended, id)
        time.sleep(7)
        self.pretend.play(file=self.tone(700, seconds), hz=9700000, kind="am", dbm=-60)
        self.assertTrue(until(lambda: any(r["times"] for r in self.rows(id)), 6), self.look("watch", id=id))
        self.assertTrue(until(lambda: self.look("watch", id=id)["recording"], 2))
        self.assertTrue(until(lambda: not self.look("watch", id=id)["on_air"], seconds + 10))
        return id, next(r for r in self.rows(id) if r["times"])["marks"][0]

    def ended(self, id):
        if any(w["id"] == id and w["state"] == "running" for w in self.look("watches")):
            self.scan("watch_stop", id=id)

    def test_one_frequency(self):
        """With one alone, it begins five seconds before. The speaker is quiet, and still there's sound in it."""
        id, mark = self.heard([{"hz": 9700000, "mode": "am"}])
        self.assertEqual(self.chip()["volume"], 0)
        path = self.path("watch", id, mark["file"])
        loud, hz = self.pitch24(path)
        self.assertGreater(loud, 300, "nothing to hear in it")
        self.assertAlmostEqual(hz, 700, delta=5)
        seconds = (os.path.getsize(path) - 44) / 48000
        print(f"{seconds:.1f} s recorded, {mark['seconds']} s on air")
        self.assertGreater(seconds, mark["seconds"] + 8)  # five before, and five of quiet
        self.assertEqual(self.bus.look("Sound", "recordings"), [])

        self.screen.listen("Sound", "play", watch=id, file=mark["file"], from_s=5)
        self.assertEqual(self.bus.look("Sound", "state")["playing"]["watch"], id)
        self.screen.listen("Sound", "play_stop")
        self.scan("watch_stop", id=id)
        self.scan("watch_save", id=id, n=mark["n"])
        self.assertTrue(until(lambda: self.rows(id)[0]["marks"][0]["saved"], 5))
        self.assertTrue(until(lambda: self.bus.look("Sound", "recordings"), 5))
        self.assertEqual(self.bus.look("Sound", "recordings")[0]["hz"], 9700000)
        self.screen.change("Scanner", "watch_delete", id=id)
        self.assertFalse(os.path.exists(self.path("watch", id)))
        self.assertEqual(len(self.bus.look("Sound", "recordings")), 1, "what was saved is for good")
        self.assert_back()

    def pitch24(self, path):
        loud, hz = self.pitch(path)
        return loud, hz / 2  # it counts with 48 kHz, and a recording has 24

    def test_the_power_goes_while_it_records(self):
        """All three at once, in the middle of a recording. All but its last moment is on the card."""
        rows = [{"hz": 7100000, "mode": "lsb"}, {"hz": 9700000, "mode": "am"}]
        id = self.scan("watch_start", rows=rows, until=0)["id"]
        time.sleep(6)
        self.hum(9700000)
        self.assertTrue(until(lambda: self.look("watch", id=id)["recording"], 6), self.look("watch", id=id))
        began = time.monotonic()
        time.sleep(6)
        for service in ("Sound", "Scanner", "Radio"):
            os.kill(self.bus.process(service), signal.SIGKILL)
        lasted = time.monotonic() - began
        self.assertTrue(until(self.answering, 20))
        self.assertTrue(until(lambda: self.bus.there("Scanner") and self.bus.there("Sound"), 10))
        mark = self.rows(id)[1]["marks"][0]
        print(f"{lasted:.1f} s recorded, and {mark['seconds']} s are on the card")
        self.assertGreater(mark["seconds"], lasted - 2.5)
        self.screen.listen("Sound", "play", watch=id, file=mark["file"])
        self.screen.listen("Sound", "play_stop")
        self.assertEqual(self.look("watches")[0]["why"], "Stopped: the radio was switched off")
        self.assert_back(5)


if __name__ == "__main__":
    unittest.main(verbosity=2)
