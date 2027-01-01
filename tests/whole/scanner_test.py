#!/usr/bin/env python3
"""Radio, Settings, Stations and Scanner together: the pace, and that everything goes back as it was. Run with:

    tests/run-here.sh BUILD-FOLDER -- tests/whole/scanner_test.py [Scanning | Searching | Afterwards | Watching]

The pretend radio takes as long as the real one to answer, as far as we know it, and its noise and its birdies are
where quiet_noise and evening in tests/pretend/band.py put them. Any transmission at all fails the test.
"""

import os
import signal
import time
import unittest

from ox62 import Bus, Failed, Refused, until
from radio_test import OnTheRadio

HERE = (14200000, "usb")


class Scanner(OnTheRadio):
    def setUp(self):
        self.screen = Bus(service="Display")
        self.addCleanup(lambda: self.screen.close())
        self.assertTrue(until(lambda: all(self.screen.there(s) for s in ("Scanner", "Stations", "Radio")), 15))
        self.nothing_runs()
        super().setUp()
        self.set({"me.grid": "IO91WM"})
        self.assertIsNone(self.state()["borrowed"])
        self.chip_before = self.chip()

    def nothing_runs(self):
        """A test that failed halfway mustn't make the next one fail as well."""
        for watch in self.screen.look("Scanner", "watches"):
            if watch["state"] == "running":
                self.scan("watch_stop", id=watch["id"])
        self.screen.change("Scanner", "birdie_search", on=False)
        self.scan("noise_stop")
        self.scan("list", name="memories")
        self.scan("stop_level", level="auto")
        self.scan("wait", s=5)
        self.scan("close")
        # After a crash of an app Radio doesn't let anybody send until a button is pressed.
        self.screen.listen("Radio", "touched")

    def tearDown(self):
        self.assertEqual(self.air(), [], "nothing here may ever send")
        super().tearDown()

    def scan(self, what, **args):
        return self.screen.listen("Scanner", what, **args)

    def look(self, what="state", **args):
        return self.bus.look("Scanner", what, **args)

    def remember(self, *memories):
        for memory in self.bus.look("Settings", "memories"):
            self.screen.change("Settings", "memory_delete", id=memory["id"])
        for hz, mode in memories:
            self.bus.listen("Settings", "memory_add", hz=hz, mode=mode)
        self.assertTrue(until(lambda: self.look()["total"] == len(memories), 3), self.look())

    def hum(self, hz, kind="am", dbm=-60):
        """Somebody who never stops, until somebody calls quiet."""
        self.pretend.play(file=self.tone(700, 2), hz=hz, kind=kind, dbm=dbm, repeat=True)

    def borrowed(self):
        return self.state()["borrowed"] is not None

    def assert_back(self, limit_s=3, where=HERE):
        """Everything as the person had it, in the chip too."""

        def back():
            chip, state = self.chip(), self.state()
            return (state["hz"], state["mode"], state["borrowed"]) == (*where, None) and all(
                chip[k] == self.chip_before[k] for k in ("volume", "pre", "att") if k in chip
            )

        self.assertTrue(until(back, limit_s), f"{self.state()} {self.chip()}")


class Scanning(Scanner):
    def test_the_airband(self):
        """760 channels, and each takes as long as Radio needs to say how strong it is there: four of its packets."""
        self.pretend.quiet()
        self.tune(121500000, "am")
        self.scan("list", name="this_band")
        self.assertTrue(until(lambda: self.look()["total"] >= 755, 3), self.look())
        begin, first = time.monotonic(), None
        self.scan("start")
        self.assertTrue(until(lambda: self.look()["position"] > 0 and self.borrowed(), 3))
        self.assertTrue(until(lambda: self.chip()["volume"] == 0, 2), "noise all along the band")
        first = self.look()["position"]
        time.sleep(15)
        here = self.look()
        self.assertEqual(here["state"], "looking", here)
        each = (time.monotonic() - begin) / (here["position"] - first)
        print(f"{each * 1000:.0f} ms for each channel, so {each * here['total']:.0f} s for a whole round")
        self.assertLess(each, 0.2)
        self.assertGreater(each, 0.09, "faster than the chip has anything to say")
        self.scan("close")
        self.assert_back(where=(121500000, "am"))

    def test_it_stops_on_a_station(self):
        self.pretend.quiet()
        self.remember((7100000, "lsb"), (9700000, "am"), (3650000, "lsb"), (11900000, "am"))
        self.scan("start")
        self.assertTrue(until(lambda: self.look()["round"] >= 3, 20), self.look())
        here = [h["hz"] for h in self.look()["heard"] if h["hz"] < 12000000]
        self.assertEqual(here, [], "nobody is there")
        begin = time.monotonic()
        self.hum(9700000)
        self.assertTrue(until(lambda: self.look()["state"] == "on_air", 5), self.look())
        print(f"found after {time.monotonic() - begin:.1f} s")
        self.assertEqual(self.look()["hz"], 9700000)
        self.assertTrue(until(lambda: self.chip()["volume"] == 30, 2), "it can't be heard")
        self.refused(self.screen.send, "Radio", "start", why="talk", sound="mic")
        self.pretend.press(what="hand_mic", seconds=1)  # the button on the microphone, which sends at any other time
        self.assertEqual(self.look()["heard"][0]["hz"], 9700000)
        self.pretend.quiet()
        begin = time.monotonic()
        self.assertTrue(until(lambda: self.look()["state"] == "looking", 10), self.look())
        self.assertAlmostEqual(time.monotonic() - begin, 5, delta=1.5)
        self.scan("close")
        self.assert_back()

    def test_the_big_knob_takes_it(self):
        self.pretend.quiet()
        self.remember((7100000, "lsb"), (9700000, "am"))
        self.scan("start")
        self.assertTrue(until(lambda: self.look()["round"] >= 2, 5), self.look())
        self.hum(9700000)
        self.assertTrue(until(lambda: self.look()["state"] == "on_air", 10), self.look())
        self.scan("stop")
        self.assertTrue(until(lambda: not self.borrowed(), 2))
        self.listen("nudge", clicks=1)
        self.assertNotEqual(self.state()["hz"], HERE[0])
        self.assertEqual(round(self.state()["hz"], -4), 9700000)
        self.scan("close")
        time.sleep(0.5)
        self.assertEqual(round(self.state()["hz"], -4), 9700000)

    def test_cb(self):
        self.pretend.quiet()
        self.remember()
        self.tune(27185000, "fm")
        where = (self.state()["hz"], self.state()["mode"])
        self.scan("list", name="cb", plan="europe")
        self.assertTrue(until(lambda: self.look()["total"] == 40, 3), self.look())
        self.assertFalse(self.borrowed())
        self.hum(27065000, "fm", -70)  # channel 9
        begin = time.monotonic()
        self.scan("start")
        self.assertTrue(until(lambda: self.look()["state"] == "on_air", 10), self.look())
        print(f"CB: found after {time.monotonic() - begin:.1f} s")
        self.assertEqual(self.look()["hz"], 27065000)
        channels = self.look("cb")["channels"]
        self.assertTrue(all(c["dbm"] is not None for c in channels), channels)
        self.assertGreater(channels[8]["dbm"], max(c["dbm"] for c in channels if c["n"] not in (8, 9, 10)) + 10)
        self.scan("close")
        self.assert_back(where=where)


class Searching(Scanner):
    def test_birdies(self):
        """With the antenna unplugged, as the app asks for. This goes first, as quiet() is for good, and for these too.
        All of it takes minutes. So this is the beginning, up to 60m, and then Stop."""
        before = self.bus.look("Stations", "birdies")
        self.pretend.antenna(unplugged=True)
        begin = time.monotonic()
        self.screen.change("Scanner", "birdie_search", on=True)
        self.assertTrue(until(lambda: self.look("birdie_search")["hz"] > 5060000, 90, 0.2), self.look("birdie_search"))
        took, search = time.monotonic() - begin, self.look("birdie_search")
        print(f"{took:.0f} s for the first {search['percent']} %, and it says {search['left_s']} s for the rest")
        self.assertEqual(search["found"], 1, "4.8 MHz; the one of 1.536 is hardly more than the noise this evening")
        self.assertEqual(self.chip()["volume"], 0)
        self.assertLess(search["left_s"], 600)
        self.screen.change("Scanner", "birdie_search", on=False)
        self.assertIsNone(self.look("birdie_search"))
        self.assertEqual(self.bus.look("Stations", "birdies"), before, "a stopped one changes nothing")
        self.assert_back()

    def test_noise(self):
        """A lamp comes on next door, and takes all of 80m up."""
        self.pretend.quiet()
        begin = time.monotonic()
        self.scan("noise_measure")
        self.assertTrue(until(lambda: self.look("noise")["state"] == "idle", 90, 0.2), self.look("noise"))
        print(f"{time.monotonic() - begin:.0f} s for the noise of every band")
        noise = self.look("noise")
        self.assertEqual(noise["stopped"], "")
        quiet = {b["band"]: b["dbm"] for b in noise["bands"]}
        self.assertEqual(len(quiet), 10, quiet)
        self.assertGreater(quiet["160m"], quiet["10m"], "the lower the band, the more noise")
        self.assert_back()

    def test_the_hunt(self):
        self.pretend.quiet()
        self.scan("hunt", band="40m")
        self.assertTrue(until(lambda: self.look("hunt")["state"] == "hunting", 10), self.look("hunt"))
        hz = self.look("hunt")["hz"]
        self.assertTrue(until(lambda: self.look("hunt")["dbm"] is not None, 3))
        low = self.look("hunt")["dbm"]
        self.scan("hunt_mark")
        time.sleep(1)
        self.hum(hz, dbm=-50)
        self.assertTrue(until(lambda: self.look("hunt")["dbm"] > low + 20, 5), self.look("hunt"))
        self.assertTrue(until(lambda: self.look("hunt")["trend"] == "louder", 8), self.look("hunt"))
        self.scan("noise_stop")
        self.assert_back()


class Afterwards(Scanner):
    """What goes wrong in the middle of it."""

    def setUp(self):
        super().setUp()
        self.pretend.quiet()
        self.remember((7100000, "lsb"), (9700000, "am"), (3650000, "lsb"))

    def scanning(self):
        self.scan("start")
        self.assertTrue(until(lambda: self.state()["hz"] != HERE[0] and self.chip()["volume"] == 0, 5))

    def test_the_scanner_crashes(self):
        self.scanning()
        self.kill("Scanner")
        self.assert_back()
        self.assertTrue(until(lambda: self.look()["state"] == "stopped", 5), "it goes on by itself")
        self.assertFalse(self.borrowed())

    def test_the_radio_crashes(self):
        self.scanning()
        self.kill("Radio")
        self.assertTrue(until(self.answering, 15))
        self.assert_back(5)
        self.assertEqual(self.look()["state"], "stopped")
        self.scanning()
        self.scan("close")
        self.assert_back()

    def test_the_screen_crashes(self):
        self.scanning()
        self.screen.close()
        self.assert_back()

    def test_the_chip_goes_silent(self):
        self.scanning()
        self.pretend.faults(silent=True)
        self.assertTrue(until(lambda: self.look()["state"] == "stopped", 10), self.look())
        self.assertNotEqual(self.look()["why"], "")
        self.pretend.faults(silent=False)
        self.assertTrue(until(self.answering, 15))
        self.assert_back(8)

    def test_a_crash_in_the_middle_of_a_hunt(self):
        """AM, the preamp off and the attenuator on are not what anybody wants to find."""
        self.scan("hunt", band="40m")
        self.assertTrue(until(lambda: self.look("hunt")["state"] == "hunting", 10), self.look("hunt"))
        self.kill("Scanner")
        self.assert_back()

    def test_mcp(self):
        """It starts one, a person talks: theirs at once."""
        with Bus(service="Mcp") as mcp:
            mcp.listen("Scanner", "start")
            self.assertTrue(until(lambda: self.state()["hz"] != HERE[0], 5))
            for what in ("start", "listen_to", "birdie_search"):
                with self.assertRaises((Refused, Failed)):
                    mcp.send("Scanner", what)
            self.scan("open")
            self.assert_back()
            self.refused(mcp.listen, "Scanner", "start")


class Watching(Scanner):
    ROWS = [
        {"hz": 7100000, "mode": "lsb", "name": "Evening round"},
        {"hz": 9700000, "mode": "am", "name": ""},
        {"hz": 3650000, "mode": "lsb", "name": ""},
    ]

    def begin(self, ends=0):
        self.pretend.quiet()
        answer = self.scan("watch_start", rows=self.ROWS, until=ends)
        self.addCleanup(self.over, answer["id"])
        self.assertTrue(until(self.borrowed, 3))
        return answer["id"]

    def over(self, id):
        for ask, what in ((self.screen.listen, "watch_stop"), (self.screen.change, "watch_delete")):
            try:
                ask("Scanner", what, id=id)
            except (Refused, Failed, OSError):
                pass

    def test_an_evening(self):
        begun = time.time()
        id = self.begin()
        self.assertTrue(until(lambda: self.chip()["volume"] == 0, 2), "the speaker isn't quiet")
        time.sleep(7)  # twice round, so that it knows what quiet is
        self.assertEqual([r["times"] for r in self.look("watch", id=id)["rows"]], [0, 0, 0])
        on = time.time()
        self.pretend.play(file=self.tone(700, 6), hz=9700000, kind="am", dbm=-60)
        self.assertTrue(until(lambda: self.look("watch", id=id)["rows"][1]["times"], 5), self.look("watch", id=id))
        self.assertTrue(until(lambda: not self.look("watch", id=id)["on_air"], 15))
        mark = self.look("watch", id=id)["rows"][1]["marks"][0]
        self.assertLess(mark["from"] - on, 4.5)
        self.assertLess(abs(mark["from"] + mark["seconds"] - (on + 6)), 2.5, mark)
        self.assertEqual(self.chip()["volume"], 0, "nobody wants to be woken by it")
        self.assertEqual(self.state()["borrowed"]["why"], "Watch")
        self.refused(self.screen.send, "Radio", "start", why="talk", sound="mic")
        self.scan("watch_stop", id=id)
        self.assert_back()
        watch = next(w for w in self.look("watches") if w["id"] == id)
        self.assertEqual((watch["state"], watch["why"]), ("stopped", "Stopped by you"))
        self.assertGreaterEqual(watch["from"], int(begun))

    def test_the_power_goes(self):
        """Radio and Scanner are gone at once. What was heard is there, and nothing starts by itself."""
        id = self.begin()
        time.sleep(7)
        self.hum(7100000, "lsb")
        self.assertTrue(until(lambda: self.look("watch", id=id)["on_air"], 5), self.look("watch", id=id))
        for service in ("Scanner", "Radio"):
            os.kill(self.bus.process(service), signal.SIGKILL)
        self.assertTrue(until(self.answering, 20))
        self.assertTrue(until(lambda: self.bus.there("Scanner"), 10))
        watch = self.look("watch", id=id)
        self.assertEqual((watch["state"], watch["why"]), ("stopped", "Stopped: the radio was switched off"))
        self.assertEqual(watch["rows"][0]["times"], 1)
        self.assert_back(5)

    def test_only_the_radio_crashes(self):
        """The night goes on."""
        id = self.begin()
        time.sleep(4)
        self.kill("Radio")
        self.assertTrue(until(self.answering, 15))
        self.assertTrue(until(self.borrowed, 10), self.look("watch", id=id))
        self.assertEqual(self.look("watches")[0]["state"], "running")
        time.sleep(7)
        self.hum(9700000)
        self.assertTrue(until(lambda: self.look("watch", id=id)["rows"][1]["times"], 6), self.look("watch", id=id))
        self.scan("watch_stop", id=id)
        self.assert_back()

    def test_its_time_is_over(self):
        id = self.begin(ends=int(time.time()) + 4)
        self.assertTrue(until(lambda: self.look("watches")[0]["state"] == "finished", 8), self.look("watches"))
        self.assertEqual(self.look("watches")[0]["id"], id)
        self.assert_back()


if __name__ == "__main__":
    unittest.main(verbosity=2)
