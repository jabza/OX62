#!/usr/bin/env python3
"""Radio, Settings, Digital, Stations and Online together: what borrows the radio, and what is worth hearing. No site is
asked for anything, as its port is a closed one. Run with:

    export OX62_ONLINE_TEST_PORT=9 OX62_DECODERS=FOLDER OX62_STATION_LISTS=BUILD-FOLDER/src/stations/test-lists
    tests/run-here.sh --only "radio settings stations digital online" BUILD-FOLDER -- tests/whole/online_test.py [TEST...]

FOLDER is where tools/decoders/wsjt-codec.sh put it. Without it nothing can read FT8, and that test is left out.
The lists have a few invented stations in them, and real ones in the same form do as well.
"""

import os
import signal
import time
import unittest

from ox62 import Bus, Failed, Refused, until
from radio_test import OnTheRadio

CODEC = os.path.join(os.environ.get("OX62_DECODERS", "/usr/bin"), "wsjt-codec")
# In the order of the timetable of www.ncdxf.org/beacon: on 14.100 each begins ten seconds after the one before.
BEACONS = [
    "4U1UN", "VE8AT", "W6WX", "KH6RS", "ZL6B", "VK6RBP", "JA2IGY", "RR9O", "VR2B", "4S7B", "ZS6DN", "5Z4B", "4X6TU",
    "OH2B", "CS3B", "LU4AA", "OA4B", "YV5B",
]  # fmt: skip


class Online(OnTheRadio):
    @classmethod
    def setUpClass(cls):
        """Stations begins again with lists: this kind of radio has none."""
        lists = os.environ["OX62_STATION_LISTS"]
        for name in ("stations.db", "towns.db"):
            os.symlink(os.path.join(lists, name), os.path.join(os.environ["OX62_ROOT"], "usr/share/ox62", name))
        bus = Bus()
        before = bus.process("Stations")
        os.kill(before, signal.SIGKILL)

        def another():
            try:
                return bus.process("Stations") != before
            except Failed:  # nobody has the name at the moment
                return False

        again = until(another, 10)
        bus.close()
        if not again:
            raise AssertionError("Stations didn't come back")

    def setUp(self):
        super().setUp()
        self.set({"me.grid": "IO91WM"})
        for name in ("Bands", "Explore", "Activity", "Reporter", "Stations"):
            self.assertTrue(until(lambda: self.bus.there(name), 10), name)
        self.screen = Bus(service="Display")
        self.addCleanup(self.screen.close)
        self.addCleanup(self.pretend.quiet)
        self.listen("filter", low_hz=300, high_hz=2500)
        self.set({"radio.nr": True, "radio.nb": True})
        self.addCleanup(lambda: self.set({"radio.nr": False, "radio.nb": False}))
        self.before = self.state()
        self.assertTrue(until(lambda: self.chip()["nr"] and self.chip()["nb"], 2))
        self.assertTrue(until(lambda: self.bands()["cannot_check"] == "", 5), self.bands()["cannot_check"])

    def bands(self):
        return self.bus.look("Bands", "state")

    def beacons(self):
        return self.bus.look("Bands", "beacons")

    def put_back(self, limit_s=3, sent=0):
        """All that was borrowed is as it was, in the chip as well."""
        self.assertTrue(until(lambda: self.state()["borrowed"] is None, limit_s), "still borrowed")
        now = self.state()
        for what in ("hz", "mode", "low_hz", "high_hz", "preset", "muted", "split"):
            self.assertEqual(now[what], self.before[what], what)
        self.assertTrue(until(lambda: self.chip()["hz_a"] == 14200000 and self.chip()["nr"] and self.chip()["nb"], 2))
        self.assertEqual(self.air()[sent:], [], "it transmitted")

    def hear_beacons(self):
        self.screen.listen("Bands", "band", name="17m")
        self.screen.listen("Bands", "listen", on=True)
        self.assertTrue(until(lambda: self.state()["hz"] == 18110000 and self.state()["mode"] == "cw", 3))
        self.assertTrue(until(lambda: self.chip()["hz_a"] == 18110000, 2))
        self.assertEqual(self.state()["borrowed"]["by"], "online")

    def nobody_sends(self):
        """Not even a person, as nobody would expect it on this frequency."""
        self.assertIsNotNone(self.state()["can_send"])
        self.refused(self.bus.send, "Radio", "start", why="talk", sound="mic")

    # ----

    def test_a_beacon_is_heard(self):
        self.hear_beacons()
        self.nobody_sends()
        # The next one on 18.110 is 20 dB over the noise.
        time.sleep(1.5)
        begins = (time.time() // 10 + 1) * 10
        call = BEACONS[(int(begins) // 10 - 1) % 18]
        self.pretend.station(text=call, hz=18110000, wpm=22, dbm=-75, begin_s=begins - time.time())

        def heard():
            return [b["call"] for b in self.beacons()["beacons"] for x in b["bands"] if x["band"] == "17m" and x["heard"]]

        self.assertEqual(until(heard, 24), [call])
        self.screen.listen("Bands", "listen", on=False)
        self.put_back()

    def test_any_end_puts_it_back(self):
        # A touch of the tuning knob only ends it.
        self.hear_beacons()
        self.screen.listen("Radio", "touched")
        self.put_back()
        self.assertEqual(until(lambda: self.bands()["stopped"], 2), "Somebody took the radio back.")
        # So does the talk button, and that press brings them back and nothing else. The chip itself sends then, which
        # nothing can stop, but without power: what is left is its leak of 0.1 W.
        self.hear_beacons()
        self.pretend.press(what="hand_mic", seconds=0.5)
        self.assertTrue(until(lambda: self.state()["borrowed"] is None, 3))
        self.wait_quiet(2)
        sent = self.air()
        self.assertEqual({x["who"] for x in sent}, {"hand_mic"})
        self.assertEqual([x for x in sent if x["watts"] > 0.1], [])
        self.put_back(sent=len(sent))
        # The screen is gone.
        self.hear_beacons()
        self.screen.close()
        self.put_back(sent=len(sent))
        self.screen = Bus(service="Display")
        self.addCleanup(self.screen.close)
        # And Online itself falls over.
        self.hear_beacons()
        os.kill(self.bus.process("Bands"), signal.SIGKILL)
        self.put_back(sent=len(sent))
        self.assertTrue(until(lambda: self.bus.there("Bands"), 10))

    @unittest.skipUnless(os.path.exists(CODEC), f"there is no {CODEC}")
    def test_check_bands(self):
        self.screen.listen("Bands", "check", on=True)
        self.assertTrue(until(lambda: self.state()["hz"] == 1840000 and self.state()["mode"] == "usb-d", 5))
        self.nobody_sends()
        self.assertEqual(self.bus.look("Digital", "state")["by"], "online")
        self.assertTrue(until(lambda: not self.chip()["nr"] and not self.chip()["nb"], 2), "NR spoils a decoder")
        checking = until(lambda: self.bands()["checking"], 2)
        self.assertEqual((checking["band"], checking["number"]), ("160m", 1))
        # Two turns of 15 seconds and what is left of the one it began in, then the next band.
        self.assertTrue(until(lambda: self.state()["hz"] == 3573000, 50))
        self.assertEqual(self.bands()["checking"]["number"], 2)
        self.screen.listen("Bands", "check", on=False)
        self.put_back()
        self.assertTrue(until(lambda: self.bus.look("Digital", "state")["mode"] is None, 2))

    def test_mcp_moves_nothing(self):
        with Bus(service="Mcp") as mcp:
            for what, args in {"check": {"on": True}, "listen": {"on": True}, "band": {"name": "17m"}}.items():
                with self.assertRaises(Refused):
                    mcp.listen("Bands", what, **args)
        self.assertIsNone(self.state()["borrowed"])

    def test_what_is_worth_hearing(self):
        def explore(**args):
            return until(lambda: (a := self.bus.look("Explore", "explore", **args))["state"] == "ok" and a, 20)

        got = explore()
        self.assertTrue(got, self.bus.look("Explore", "explore"))
        self.assertEqual(len(got["ideas"]), 12)
        self.assertTrue(got["place_known"] and got["more"])
        self.assertGreaterEqual(len({i["kind"] for i in got["ideas"]}), 4)
        for idea in got["ideas"]:
            self.assertRegex(idea["name"], r"\w")
            self.assertRegex(idea["hears"], r"^[A-Z0-9]")
            self.assertTrue(500000 <= idea["hz"] <= 30000000 or 50000000 <= idea["hz"] <= 54000000 or idea["hz"] > 76000000)
        mysteries = explore(show="mysteries")["ideas"]
        self.assertEqual({i["kind"] for i in mysteries} - {"mystery"}, set())
        # Each can be tuned to just as it is.
        idea = got["ideas"][0]
        self.screen.listen("Radio", "tune", hz=idea["hz"], mode=idea["mode"])
        self.assertEqual((self.state()["hz"], self.state()["mode"]), (idea["hz"], idea["mode"]))


if __name__ == "__main__":
    unittest.main(verbosity=2)
