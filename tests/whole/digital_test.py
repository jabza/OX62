#!/usr/bin/env python3
"""Radio, Settings and Digital together, with a made-up mode that reads and sends a tone (src/digital/tests/tone.hpp).
Run with:

    OX62_DIGITAL_TEST_MODE=1 tests/run-here.sh BUILD-FOLDER -- tests/whole/digital_test.py [TEST...]
"""

import os
import signal
import statistics
import time
import unittest
import wave

import numpy as np

from ox62 import Bus, until
from radio_test import OnTheRadio

SENT_HZ = 1325


class Digital(OnTheRadio):
    def setUp(self):
        super().setUp()
        self.set({"me.call": "Q0ABC", "me.grid": "IO91WM", "transmit.digital_max_watts": 5})
        self.assertTrue(until(lambda: self.bus.there("Digital"), 10))
        self.screen = Bus(service="Display")
        self.addCleanup(self.screen.close)
        self.assertTrue(until(lambda: self.digital()["mode"] is None, 3), "still open from the test before")

    def digital(self):
        return self.bus.look("Digital", "state")

    def open(self, bus=None, kind=""):
        (bus or self.screen).listen("Digital", "open", mode="tone", kind=kind)
        self.assertTrue(until(lambda: self.state()["borrowed"] and self.state()["mode"].endswith("-d"), 3))
        self.assertTrue(until(lambda: self.digital()["can_send"] is None, 6), self.digital()["can_send"])

    def send(self, seconds, bus=None, **more):
        (bus or self.screen).send("Digital", "tone", seconds=str(seconds), **more)

    def sending(self, seconds=20, bus=None, **more):
        """Returns once it's on the air, with sound."""
        self.send(seconds, bus, **more)
        self.wait_on_air(4)
        time.sleep(0.5)

    def ended(self):
        """When the last transmission was over."""
        last = self.air()[-1]
        return last["start"] + last["seconds"]

    def told(self, what):
        return what in self.bus.look("Digital", "told")

    def sound(self, sent):
        with wave.open(os.path.join(os.environ["OX62_LOGS"], "on-air.wav")) as f:
            f.setpos(sent["wav_from"])
            return np.frombuffer(f.readframes(sent["wav_to"] - sent["wav_from"]), "<i2") / 32768

    # ----

    def test_opened_and_closed(self):
        """What a person had before comes back, whatever Digital changed."""
        self.tune(7150000, "lsb")
        self.set({"radio.nr": True, "radio.nb": True})
        self.listen("filter", low_hz=300, high_hz=2500)
        before = self.state()
        self.assertTrue(until(lambda: self.chip()["nr"] and self.chip()["nb"]))
        self.open()
        self.assertTrue(until(lambda: not self.chip()["nr"] and not self.chip()["nb"], 2), "NR spoils a decoder")
        now = self.state()
        self.assertEqual((now["hz"], now["mode"], now["low_hz"], now["high_hz"]), (7100000, "lsb-d", 100, 3200))
        self.assertEqual(now["borrowed"], {"by": "digital", "why": "digital"})
        self.screen.listen("Digital", "band", by=1)
        self.assertTrue(until(lambda: self.state()["hz"] == 14200000 and self.state()["mode"] == "usb-d"))
        self.screen.listen("Digital", "close")
        self.assertTrue(until(lambda: self.state()["borrowed"] is None))
        after = self.state()
        for what in ("hz", "mode", "low_hz", "high_hz", "preset"):
            self.assertEqual(after[what], before[what], what)
        self.assertTrue(until(lambda: self.chip()["nr"] and self.chip()["nb"], 2))
        self.set({"radio.nr": False, "radio.nb": False})

    def test_after_a_crash_everything_comes_back(self):
        before = self.state()
        self.open()
        self.screen.listen("Digital", "band", by=1)
        self.assertTrue(until(lambda: self.state()["hz"] == 21200000))
        self.kill("Digital")
        self.assertTrue(until(lambda: self.state()["borrowed"] is None))
        after = self.state()
        self.assertEqual([after[k] for k in ("hz", "mode", "low_hz")], [before[k] for k in ("hz", "mode", "low_hz")])

    def test_a_tone_is_read(self):
        """A tone on the band, exactly at the beginning of a turn, and what Digital says of it.

        The first of these tests: the pipe that takes the place of the sound card holds 0.15 s, and more when this
        computer has much to do or a program was frozen. It doesn't tell PipeWire, so nobody can know, and `begins` only
        shows that it's the right turn. How exact Digital is by itself: digital_service_test.
        """
        self.open(kind="turns")
        time.sleep(1)
        # A computer with too much to do loses some of the sound, so it's played again until all of it was there.
        for _ in range(4):
            begins, tone, found = self.play_and_read()
            if abs(tone["seconds"] - 2) < 0.05:
                break
        ended = tone["time"] + tone["seconds"]
        print(f"read {1000 * (tone['time'] - begins):.0f} ms late, {tone['seconds']:.3f} s, {tone['hz']:.1f} Hz, "
              f"{1000 * (found - ended):.0f} ms after it ended")  # fmt: skip
        self.assertGreater(tone["time"], begins - 0.02)
        self.assertLess(tone["time"], begins + 0.6)
        # Told 15 ms after its end, so the time that Digital gives has to be the time at which the sound came.
        self.assertGreater(found, ended)
        self.assertLess(found, ended + 0.3)
        self.assertAlmostEqual(tone["late_s"], tone["time"] - begins, delta=0.001)
        self.assertAlmostEqual(tone["seconds"], 2, delta=0.05)
        self.assertAlmostEqual(tone["hz"], 900, delta=5)

    def play_and_read(self):
        """When a tone of 2 s began, what Digital says of it, and when it said that."""
        before = len(self.bus.look("Digital", "tones"))
        played = self.pretend.play(file=self.tone(900, 2), hz=14200000, kind="usb", dbm=-50, slot_s=3.75)
        self.assertTrue(until(lambda: len(self.bus.look("Digital", "tones")) > before, 12), "nothing was read")
        found = time.time()
        time.sleep(max(0, played["begins"] + 3 - found))  # the rest of it, if it came in pieces
        return played["begins"], self.bus.look("Digital", "tones")[before], found

    def pretend_began(self):
        """The time of day at which the pretend radio's own clock was 0, from the quickest of its answers."""
        answers = []
        for _ in range(10):
            asked = time.time()
            now = self.pretend.state()["now"]
            answers.append((time.time() - asked, (asked + time.time()) / 2 - now))
        return min(answers)[1]

    def test_sending(self):
        self.open(kind="turns")
        self.screen.listen("Digital", "mark", hz=1000)
        wall = self.pretend_began()
        self.send(1.5)
        self.wait_on_air(6)
        self.assertTrue(until(lambda: self.digital()["doing"] == "sending", 1))
        self.assertTrue(until(lambda: self.told("sent"), 6))
        self.wait_quiet(1)
        sent = self.air()[0]
        self.assertEqual(sent["who"], "linux")
        sound = self.sound(sent)
        loud = np.flatnonzero(np.abs(sound) > 0.05)
        first, last = loud[0] / 48000, loud[-1] / 48000
        begins = wall + sent["start"] + first
        due = begins // 3.75 * 3.75 + 0.3
        print(f"sent {1000 * (begins - due):.0f} ms late, {1000 * first:.0f} ms after the transmitter came on, which "
              f"stayed on {1000 * (len(sound) / 48000 - last):.0f} ms, at {np.abs(sound).max():.2f}")  # fmt: skip
        self.assertAlmostEqual(begins, due, delta=0.1)
        self.assertAlmostEqual(last - first, 1.5, delta=0.02)
        self.assertGreaterEqual(first, 0.095)
        self.assertLess(len(sound) / 48000 - last, 0.3)
        self.assertLess(np.abs(sound).max(), 0.85)
        self.assertGreater(np.abs(sound).max(), 0.7)
        power = np.abs(np.fft.rfft(sound[loud[0] : loud[-1]] * np.hanning(loud[-1] - loud[0]))) ** 2
        at = round(SENT_HZ * (loud[-1] - loud[0]) / 48000)
        self.assertGreater(power[at - 5 : at + 6].sum() / power.sum(), 0.99)
        self.assertEqual(sent["hz"], 14200000 + 1000 - SENT_HZ)
        self.assertEqual(len(self.air()), 1)
        self.assertTrue(until(lambda: self.digital()["doing"] != "sending"))

    def test_stop(self):
        self.open()
        took = []
        for _ in range(3):
            self.sending()
            began = time.monotonic()
            self.screen.send("Digital", "stop")
            self.wait_quiet(0.5)
            took.append(time.monotonic() - began)
            time.sleep(0.3)
        print(f"off the air {', '.join(f'{1000 * t:.0f}' for t in took)} ms after Stop")
        self.assertLess(statistics.median(took), 0.2)
        self.assertEqual(self.digital()["mode"], "tone", "it still reads")

    def test_rx_only(self):
        self.open()
        self.set({"transmit.rx_only": True})
        self.assertTrue(until(lambda: self.digital()["can_send"], 3))
        self.pretend.forbid(why="RX only is on")
        self.assertIn("RX only", self.refused(self.send, 2))
        time.sleep(1)
        self.pretend.forbid()
        self.set({"transmit.rx_only": False})
        self.assertTrue(until(lambda: self.digital()["can_send"] is None, 8))
        self.sending(repeat=True)
        self.set({"transmit.rx_only": True})
        self.wait_quiet(0.5)
        self.assertTrue(until(lambda: self.told("stopped")))
        self.pretend.forbid(why="RX only is on")
        time.sleep(1)
        self.assertEqual(self.digital()["doing"], "listening")

    def test_killed_while_sending(self):
        self.open()
        self.sending()
        began = self.pretend.state()["now"]
        self.kill("Digital")
        self.wait_quiet(1)
        took = self.ended() - began
        print(f"off the air {1000 * took:.0f} ms after it was killed")
        self.assertLess(took, 0.3)
        time.sleep(1)
        self.assertFalse(self.on_air())
        self.assertIsNone(self.digital()["mode"])

    def test_switched_off_while_sending(self):
        """systemd stops it, and it ends in good order."""
        self.open()
        self.sending()
        before = self.bus.process("Digital")
        os.kill(before, signal.SIGTERM)
        self.wait_quiet(0.3)
        self.assertTrue(until(lambda: self.bus.there("Digital") and self.bus.process("Digital") != before, 10))

    def test_frozen_while_sending(self):
        """Nobody renews any more, though the program is still there."""
        self.open()
        took = []
        for wait_s in (0, 0.1, 0.2):
            self.sending()
            time.sleep(wait_s)
            process = self.bus.process("Digital")
            os.kill(process, signal.SIGSTOP)
            began = self.pretend.state()["now"]
            try:
                self.wait_quiet(2)
                took.append(self.ended() - began)
            finally:
                os.kill(process, signal.SIGCONT)
            self.assertTrue(until(lambda: self.digital()["doing"] == "listening", 3))
            time.sleep(1)
            self.assertFalse(self.on_air(), "it began again by itself")
        print(f"off the air {', '.join(f'{1000 * t:.0f}' for t in took)} ms after it froze")
        self.assertLessEqual(max(took), 1.05)

    def test_closing_while_sending(self):
        before = self.state()
        self.tune(14150000, "usb")
        self.open()
        self.sending()
        self.screen.listen("Digital", "close")
        self.wait_quiet(0.5)
        self.assertTrue(until(lambda: self.state()["borrowed"] is None, 2))
        self.assertEqual((self.state()["hz"], self.state()["mode"]), (14150000, before["mode"]))

    def test_the_screen_crashes_while_sending(self):
        self.open()
        self.sending(repeat=True)
        self.screen.close()
        self.wait_quiet(0.5)
        self.assertTrue(until(lambda: self.state()["borrowed"] is None, 2))

    def test_the_web_page(self):
        """It sends only while it is in control, and stops when it's gone, or when a person touches the radio."""
        self.open()
        self.screen.change("Settings", "set", {"web.transmit": "home"})
        web = Bus(service="Web")
        self.addCleanup(web.close)
        self.assertIn("control", self.refused(self.send, 5, web, user="ox62-web", name="Phone"))
        web.listen("Radio", "take_control", name="Phone")
        web.goes_on("listen", "hold_control")
        self.assertTrue(until(lambda: self.state()["control"]["name"] == "Phone"))
        time.sleep(0.1)
        self.sending(bus=web, user="ox62-web", name="Phone")
        self.assertEqual(self.state()["sending"]["name"], "Phone")
        self.screen.listen("Radio", "touched")
        self.wait_quiet(0.5)
        self.assertTrue(until(lambda: self.digital()["doing"] == "listening"))

        web.listen("Radio", "take_control", name="Phone")
        web.goes_on("listen", "hold_control")
        time.sleep(0.1)
        self.sending(bus=web, user="ox62-web", name="Phone")
        web.close()  # the Web server crashes, with every page
        self.wait_quiet(1)
        self.assertTrue(until(lambda: self.digital()["doing"] == "listening"))
        self.assertEqual(self.digital()["mode"], "tone", "the screen has it open, too")

    def test_mcp_never_sends(self):
        self.pretend.forbid(why="only MCP asked")
        mcp = Bus(service="Mcp")
        self.addCleanup(mcp.close)
        mcp.listen("Digital", "open", mode="tone")
        self.assertIsNone(self.state()["borrowed"])
        for user in ({}, {"user": "ox62-display"}, {"user": "ox62-web", "name": "Phone"}):
            self.refused(self.send, 1, mcp, **user)
        self.open()
        self.refused(self.send, 1, mcp)
        self.refused(mcp.send, "Digital", "stop")
        self.refused(mcp.listen, "Digital", "tune", hz=7100000)
        time.sleep(0.5)
        self.assertEqual(self.air(), [])
        self.pretend.forbid()


if __name__ == "__main__":
    unittest.main()
