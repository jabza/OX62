#!/usr/bin/env python3
"""Radio, Settings and Antenna together, with antennas to hang on the pretend radio. Run with:

    tests/run-here.sh BUILD-FOLDER -- tests/whole/antenna_test.py [OneBand | AllBands | Drifting | Ending]

A sweep takes as long as in real life: about a minute and a half for a band with the power climbing as on a real one.
"""

import os
import signal
import time
import unittest
import wave

import numpy as np

from ox62 import Bus, Failed, Refused, until
from radio_test import OnTheRadio

SWR_LIMIT = 25.5  # the chip has one byte for it


class Antenna(OnTheRadio):
    def setUp(self):
        super().setUp()
        self.pretend.faults(climb_s=1.3, times_the_power=1)
        self.addCleanup(self.pretend.faults, climb_s=1.3, times_the_power=1)
        self.set({"me.grid": "IO91WM", "radio.atu": True})
        self.assertTrue(until(lambda: self.bus.there("Antenna"), 10))
        self.screen = Bus(service="Display")
        self.addCleanup(self.screen.close)
        self.assertTrue(until(lambda: not self.check()["sending"], 3), "still going on from the test before")
        self.change("show", what="one_band")
        self.change("repeat", on=False)
        self.change("width", hz=0)
        self.assertTrue(until(lambda: self.chip()["atu"] == 1, 2))
        self.assertTrue(until(lambda: self.check()["cannot_start"] == "", 3), self.check()["cannot_start"])

    def check(self):
        return self.bus.look("Antenna", "state")

    def change(self, action, **args):
        return self.screen.change("Antenna", action, args)

    def press_start(self, bus=None, **args):
        (bus or self.screen).send("Antenna", "start", **args)

    def going(self, bus=None, **args):
        """In the middle of it, with a few readings already."""
        self.press_start(bus, **args)
        self.assertTrue(until(lambda: len(self.now()) >= 2 and self.on_air(), 15), self.check())

    def now(self):
        """The readings of all bands so far."""
        return [r for band in self.check()["now"].values() for r in band["readings"]]

    def whole(self, limit_s):
        self.press_start()
        self.assertTrue(until(lambda: not self.check()["sending"], limit_s, 0.2), self.check())
        self.assertEqual(self.check()["stopped_by"], "", self.check()["stopped_why"])

    def last(self, band):
        return self.bus.look("Antenna", "sweeps")[band]["last"]

    def pause(self):
        """Between two bands, with nothing on the air and the radio still borrowed."""
        self.change("show", what="all_bands")
        self.press_start()
        self.wait_on_air(10)
        self.assertTrue(until(lambda: not self.on_air() and self.state()["sending"] is None, 40, 0.005))
        self.assertEqual(self.state()["borrowed"]["by"], "antenna")

    def assert_back(self, limit_s=1.5, hz=14200000, tenth_watts=50):
        """Everything as the person had it: the chip too."""
        usb = 2

        def back():
            chip, state = self.chip(), self.state()
            return (
                (chip["hz_a"], chip["mode_a"], chip["atu"]) == (hz, usb, 1)
                and (chip["tenth_watts"], chip["volume"]) == (tenth_watts, 30)
                and (state["hz"], state["mode"], state["borrowed"], state["sending"]) == (hz, "usb", None, None)
            )

        self.assertTrue(until(back, limit_s), (self.chip(), self.state()))

    def assert_over(self, why, by="other"):
        """Off the air for good, everything back, and no press has to be undone by somebody."""
        self.assertTrue(until(lambda: not self.check()["sending"], 3))
        state = self.check()
        self.assertEqual((state["stopped_by"], state["stopped_why"]), (by, why))
        self.assert_back()
        count = len(self.air())
        time.sleep(1)
        self.assertEqual(len(self.air()), count, "it began again by itself")

    def only_test_signals(self):
        """All that was on the air is a carrier of one watt, in FM and without a sound."""
        for sent in self.air():
            self.assertEqual((sent["who"], sent["mode"]), ("linux", "fm"))
            self.assertLessEqual(sent["watts"], 1.0)
        first, last = self.air()[0], self.air()[-1]
        with wave.open(os.path.join(os.environ["OX62_LOGS"], "on-air.wav")) as f:
            f.setpos(first["wav_from"])
            sound = np.frombuffer(f.readframes((last["wav_to"] or f.getnframes()) - first["wav_from"]), "<i2")
        self.assertLess(np.abs(sound.astype(int)).max(), 50, "there was a sound on it")


class OneBand(Antenna):
    def test_every_reading_is_right_although_the_power_climbs(self):
        """A wire that is too short: best above the band."""
        self.pretend.antenna(points=[[14000000, 4.5], [14350000, 1.6], [14500000, 1]])
        self.whole(150)
        self.assert_back()
        self.only_test_signals()
        sweep = self.last("20m")
        self.assertEqual((sweep["advice"], sweep["best_word"], sweep["whole"]), ("too_short", "fair", True))
        self.assertGreaterEqual(len(sweep["readings"]), 49)
        for r in sweep["readings"]:
            real = np.interp(r["hz"], [14000000, 14350000], [4.5, 1.6])
            self.assertAlmostEqual(r["reading"], real, delta=0.11, msg=r)
        sent = self.air()
        self.assertEqual([x["hz"] for x in sent], [r["hz"] for r in sweep["readings"]])
        for a, b in zip(sent, sent[1:]):
            self.assertAlmostEqual(a["start"] + a["seconds"], b["start"], delta=0.05, msg="it went off in between")


class AllBands(Antenna):
    def test_an_antenna_for_some_of_them(self):
        """Good on 20 m, too long on 40 m, nothing connected on 80 m, a short on 15 m, and usable on the others."""
        points = [[1000000, 1.8], [3300000, 1.8], [3400000, 20], [3900000, 20], [4000000, 1.8]]
        points += [[6900000, 1.5], [7000000, 1.6], [7200000, 2.9], [7400000, 1.8]]
        points += [[13900000, 1.8], [14000000, 1.1], [14350000, 1.1], [14400000, 1.8]]
        points += [[20900000, 1.8], [21000000, 25], [21450000, 25], [21600000, 1.8], [60000000, 1.8]]
        self.pretend.antenna(points=points)
        self.pretend.faults(climb_s=0.3)
        self.change("show", what="all_bands")
        self.whole(280)
        self.assert_back()
        self.only_test_signals()
        sweeps = self.bus.look("Antenna", "sweeps")
        advice = {band: sweep["last"]["advice"] for band, sweep in sweeps.items()}
        others = {band: "usable" for band in ("160m", "60m", "30m", "17m", "12m", "10m", "6m")}
        self.assertEqual(advice, {**others, "80m": "no_match", "40m": "too_long", "20m": "good_all", "15m": "no_match"})
        sent = self.air()
        self.assertEqual([x["hz"] for x in sent], sorted(x["hz"] for x in sent))
        gaps = [b["start"] - a["start"] - a["seconds"] for a, b in zip(sent, sent[1:])]
        self.assertEqual(sum(gap > 0.05 for gap in gaps), 10, "it goes off once between two bands, and never else")
        self.assertGreater(min(gap for gap in gaps if gap > 0.05), 0.4, "the relays need their time")


class Drifting(Antenna):
    def test_while_somebody_trims_it(self):
        """Repeat: the best place moves up, and the sweep before is there to compare it with."""
        self.pretend.faults(climb_s=0.3)
        self.change("width", hz=100000)
        self.change("repeat", on=True)
        self.pretend.antenna(points=[[14080000, 7], [14180000, 1], [14280000, 7]], drift_hz_s=250)
        self.press_start()

        def two():
            band = self.bus.look("Antenna", "sweeps").get("20m", {})
            return band.get("before") and band["before"]["swept"] >= begun and band

        begun = time.time() - 1
        band = until(two, 170, 0.5)
        self.assertTrue(band, self.check())
        took_s = band["last"]["swept"] - band["before"]["swept"]
        moved = band["last"]["best_hz"] - band["before"]["best_hz"]
        self.assertAlmostEqual(moved, 250 * took_s, delta=5000)
        self.assertGreater(moved, 5000)
        self.assertEqual(band["last"]["best_word"], "good")
        self.assertTrue(until(self.on_air, 3), "it goes on until somebody stops it")
        self.screen.send("Antenna", "stop")
        self.wait_quiet(0.3)
        self.assert_over("", by="you")
        self.only_test_signals()


class Ending(Antenna):
    """Each of these has to end it. The times are for the whole way, from there to the pretend chip."""

    def setUp(self):
        super().setUp()
        self.pretend.faults(climb_s=0.2)

    def process(self):
        return self.bus.process("Antenna")

    def test_stop(self):
        self.going()
        self.assertEqual(self.chip()["atu"], 0, "the radio's own tuner would hide what the antenna is like")
        self.screen.send("Antenna", "stop")
        self.wait_quiet(0.3)
        self.assert_over("", by="you")
        self.only_test_signals()

    def test_killed(self):
        self.going()
        os.kill(self.process(), signal.SIGKILL)
        self.wait_quiet(0.5)
        self.assert_back()
        self.assertTrue(until(lambda: self.bus.there("Antenna"), 15))
        count = len(self.air())
        time.sleep(1.5)
        self.assertEqual(len(self.air()), count, "it began again by itself")
        self.assertFalse(self.check()["sending"])

    def test_frozen(self):
        self.going()
        process = self.process()
        os.kill(process, signal.SIGSTOP)
        try:
            self.wait_quiet(1)
            time.sleep(1)
            self.assertFalse(self.on_air())
        finally:
            os.kill(process, signal.SIGCONT)
        self.assert_over("The connection dropped, so the radio stopped.")

    def test_rx_only(self):
        self.going()
        self.set({"transmit.rx_only": True})
        self.wait_quiet(0.3)
        self.assertTrue(until(lambda: not self.check()["sending"], 2))
        self.assertEqual(self.check()["cannot_start"], "rx_only")
        self.pretend.forbid(why="RX only is on")
        self.refused(self.press_start)
        self.assert_back(tenth_watts=0)
        time.sleep(1)
        self.pretend.forbid()

    def test_the_screen_is_gone(self):
        other = Bus()
        self.going(other)
        other.close()
        self.wait_quiet(0.5)
        self.assert_over("The screen that started it is gone, so the radio stopped.")

    def test_a_page(self):
        self.pretend.forbid(why="the page may not send")
        with Bus(service="Web") as web:
            page = {"user": "ox62-web", "name": "Phone"}
            self.set({"web.transmit": "off"})
            self.refused(self.press_start, web, **page)
            web.listen("Radio", "take_control", name="Phone", hold_ms=900)
            web.goes_on("listen", "hold_control", hold_ms=900)
            self.assertTrue(until(lambda: self.state()["control"]["name"] == "Phone", 1))
            self.assertEqual(self.refused(self.press_start, self.screen, user="ox62-web", name="Tablet"),
                             "Take control of the radio first.")  # fmt: skip
            self.press_start(web, **page)  # in control, but Transmit is off, which Radio knows
            self.assert_over("Sending from the web page is off. It's in Settings, under Web server.")
            self.assertEqual(self.air(), [])
            self.pretend.forbid()
            self.set({"web.transmit": "home"})
            self.going(web, **page)
            self.assertEqual(self.state()["sending"]["by"], "web")
            self.screen.listen("Radio", "touched")  # somebody is at the radio, whatever they touched
            self.wait_quiet(0.3)
            self.assertTrue(until(lambda: not self.check()["sending"], 2))
            self.assertEqual(self.check()["stopped_by"], "other")
            self.assert_back()

        with Bus(service="Web") as web:  # the page loses its connection, which the web server notices
            web.listen("Radio", "take_control", name="Phone", hold_ms=900)
            self.press_start(web, **page)
            while len(self.now()) < 2:
                web.listen("Radio", "hold_control", hold_ms=900)  # refused when it has lost it
                time.sleep(0.1)
            self.assertTrue(self.on_air())
            self.wait_quiet(1.3)
            self.assertTrue(until(lambda: not self.check()["sending"], 2))
            self.assert_back()
            web.listen("Radio", "take_control", name="Phone", hold_ms=900)
            web.goes_on("listen", "hold_control", hold_ms=900)
            self.going(web, **page)
        self.wait_quiet(0.5)  # the web server itself is gone
        self.assertTrue(until(lambda: not self.check()["sending"], 2))
        self.assert_back()

    def test_mcp(self):
        """It can look at all of it. Nothing it does there may lead to a signal."""
        self.pretend.forbid(why="MCP never sends")
        with Bus(service="Mcp") as mcp:
            mcp.look("Antenna", "state")
            mcp.look("Antenna", "sweeps")
            for call, what in ((mcp.send, "start"), (mcp.listen, "start"), (mcp.look, "start"), (mcp.change, "start")):
                with self.assertRaises((Refused, Failed)):
                    call("Antenna", what)
            with self.assertRaises(Refused):
                self.screen.send("Antenna", "start", user="ox62-mcp")
        time.sleep(1)
        self.assertEqual(self.air(), [])
        self.pretend.forbid()

    def test_where_nobody_may(self):
        self.pretend.forbid(why="it isn't allowed here")
        for hz in (9000000, 14360000, 27000000, 100000000):
            self.tune(hz)
            self.refused(self.press_start)
        self.tune(28207500, "usb")  # nothing but beacons around here
        self.change("width", hz=20000)
        self.refused(self.press_start)
        time.sleep(0.5)
        self.pretend.forbid()
        self.tune(14200000, "usb")

    def test_the_chip_falls_silent(self):
        self.going()
        self.pretend.faults(silent=True)
        self.wait_quiet(5)
        self.assertTrue(until(lambda: not self.check()["sending"], 3))
        self.assertEqual(self.check()["stopped_by"], "no_readings")
        self.assertEqual(self.check()["cannot_start"], "no_readings")
        self.pretend.faults(silent=False)
        self.assertTrue(until(lambda: self.check()["cannot_start"] == "", 10))
        self.assert_back()

    def test_the_hand_mic_between_two_bands(self):
        """Radio takes what comes in the first moment for the rest of our own signal, but for two seconds at most."""
        for after_s, limit_s in ((0, 2.5), (0.25, 0.3)):
            with self.subTest(after_s):
                self.pause()
                count = len(self.air())
                time.sleep(after_s)
                self.pretend.press(what="hand_mic", seconds=3)
                self.assertTrue(until(lambda: not self.check()["sending"], limit_s), self.check()["sending_hz"])
                self.assertEqual(self.check()["stopped_why"], "Someone is at the radio.")
                self.assertTrue(until(lambda: self.state()["sending"] is None and not self.on_air(), 5))
                self.assert_back()
                self.assertEqual({x["who"] for x in self.air()[count:]}, {"hand_mic"})

    def test_a_knob_between_two_bands(self):
        """It's theirs again, and where they turned it is where they stay."""
        for after_s in (0, 0.2):
            with self.subTest(after_s):
                self.pause()
                count = len(self.air())
                time.sleep(after_s)
                self.screen.listen("Radio", "tune", hz=14250000, mode="usb")
                self.assertTrue(until(lambda: not self.check()["sending"], 1), self.check()["sending_hz"])
                self.assertEqual(self.check()["stopped_why"], "Somebody tuned the radio, so the sweep stopped.")
                self.assert_back(hz=14250000)
                time.sleep(1)
                self.assertEqual(len(self.air()), count)

    def test_too_much_power_into_a_bad_match(self):
        self.pretend.antenna(unplugged=True)
        self.going()
        self.pretend.faults(times_the_power=5)
        self.wait_quiet(1.5)
        self.assert_over("The antenna doesn't match, so the radio stopped. Is it connected?")

    def test_radio_crashes(self):
        self.going()
        self.kill("Radio")
        self.assertTrue(until(lambda: not self.check()["sending"], 3))
        self.assertEqual(self.check()["stopped_by"], "other")
        self.assertTrue(until(self.answering, 15))
        self.assertTrue(until(lambda: self.check()["cannot_start"] == "", 10))
        count = len(self.air())
        time.sleep(1)
        self.assertEqual(len(self.air()), count, "it began again by itself")
        self.assert_back()


if __name__ == "__main__":
    unittest.main()
