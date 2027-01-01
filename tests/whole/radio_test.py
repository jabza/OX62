#!/usr/bin/env python3
"""Radio and Settings together, on the pretend radio. Run with:

    tests/run-here.sh BUILD-FOLDER -- tests/whole/radio_test.py [TEST...]

Everything here is a promise from DESIGN.md or docs/services.md. The pretend radio watches as well: any breach, like
transmitting with RX only on, fails the test it happens in.
"""

import json
import os
import re
import signal
import struct
import subprocess
import sys
import time
import unittest
import wave

import numpy as np

from ox62 import Bus, Failed, Pretend, Refused, until

START = {
    "transmit.rx_only": False,
    "transmit.allowed": "ham",
    "transmit.watts": 5,
    "transmit.max_watts": 8,
    "transmit.split": False,
    "transmit.xit_hz": 0,
    "transmit.vox": False,
    "transmit.talk": "hold",
    "radio.volume": 30,
    "radio.squelch": 0,
    "radio.rf_gain": 100,
    "radio.pre": False,
    "radio.att": False,
    "radio.atu": False,
    "radio.agc": "auto",
    "radio.zoom": 4,
    "radio.step_voice_hz": 1000,  # it starts with 100
    "morse.key": "paddle",
    "morse.trainer": False,
}
HAM = [
    "160m", "80m", "40m", "30m", "20m", "17m", "15m", "12m", "10m", "6m", "fm", "airband",
]  # fmt: skip


class OnTheRadio(unittest.TestCase):
    def setUp(self):
        self.pretend = Pretend()
        self.addCleanup(self.pretend.close)
        self.pretend.forbid()
        self.pretend.let_go()
        self.pretend.antenna()
        self.pretend.faults(silent=False, i2c_error_rate=0, i2c_dead=False, atu="works")
        self.pretend.battery(volts=8.0, supply_volts=0)
        self.bus = Bus()
        self.addCleanup(self.bus.close)
        self.assertTrue(until(self.answering, 15), "Radio doesn't answer, or doesn't hear from the chip")
        self.set(START)
        self.listen("touched")  # a lesson that ended by itself leaves the radio unable to send until somebody does
        self.tune(7100000, "lsb", "B")
        self.tune(14200000, "usb", "A")
        self.listen("vfo", use="A")
        self.assertTrue(until(lambda: self.chip()["hz_a"] == 14200000 and not self.chip()["use_b"]))
        # Sending is refused for a moment after RX only or TX allowed changed, while the chip's list of bands follows.
        self.assertTrue(until(lambda: self.state()["can_send"] is None, 6), f"can_send: {self.state()['can_send']}")
        # Radio hears from the chip that a transmission is over one packet after the air went quiet.
        self.assertTrue(until(lambda: self.state()["sending"] is None, 0.5), self.state()["sending"])
        self.first = len(self.pretend.air())
        self.pretend.breaches(forget=True)

    def tearDown(self):
        breaches = [b["what"] for b in self.pretend.breaches(forget=True)]
        self.assertEqual(breaches, [], "the pretend radio saw what must never happen")

    # ---- shorthand

    def answering(self):
        try:
            with Bus() as bus:
                chip = bus.look("Radio", "chip")  # it has no firmware to show before the chip has begun
                return chip["answering"] and chip["firmware"] and bus.there("Settings")
        except (Failed, OSError):
            return False

    def state(self):
        return self.bus.look("Radio", "state")

    def chip(self):
        return self.pretend.state()["settings"]

    def listen(self, what, **args):
        return self.bus.listen("Radio", what, **args)

    def set(self, values):
        return self.bus.change("Settings", "set", values)

    def tune(self, hz, mode=None, vfo=None):
        self.listen("tune", hz=hz, **{k: v for k, v in (("mode", mode), ("vfo", vfo)) if v})

    def refused(self, call, *args, **more):
        """It must say no, with a sentence that can be shown to a person."""
        with self.assertRaises(Refused) as caught:
            call(*args, **more)
        sentence = str(caught.exception)
        self.assertRegex(sentence, r"^[A-Z].*\w.* .*", "not a sentence for a person")
        self.assertNotRegex(sentence, r"\{|_|error|0x", "not a sentence for a person")
        return sentence

    def air(self):
        """What was transmitted during this test."""
        return self.pretend.air(since=self.first)

    def on_air(self):
        return any(x["going"] for x in self.air())

    def wait_on_air(self, limit_s=2):
        self.assertTrue(until(self.on_air, limit_s), "nothing went on the air")
        return self.air()[-1]

    def wait_quiet(self, limit_s):
        """It must be off the air within this time."""
        self.assertTrue(until(lambda: not self.on_air(), limit_s), f"still on the air after {limit_s} s")

    def start(self, bus=None, why="talk", sound="mic", **more):
        bus = bus or self.bus
        lease = bus.send("Radio", "start", why=why, sound=sound, **more)["id"]
        if "hold_ms" not in more:
            bus.goes_on("send", "hold", id=lease)
        return lease

    def morse(self, text, wpm):
        lease = self.bus.send("Radio", "morse", text=text, wpm=wpm)["id"]
        self.bus.goes_on("send", "hold", id=lease)

    def tone(self, hz, seconds):
        """A WAV file with a loud tone."""
        path = os.path.join(os.environ["OX62_LOGS"], f"tone-{hz}.wav")
        with wave.open(path, "wb") as f:
            f.setnchannels(1)
            f.setsampwidth(2)
            f.setframerate(48000)
            f.writeframes((26000 * np.sin(2 * np.pi * hz * np.arange(48000 * seconds) / 48000)).astype("<i2").tobytes())
        return path

    def pitch(self, path, begin=0, end=None):
        """How loud a WAV file is, and its strongest tone in Hz."""
        with wave.open(path) as f:
            x = np.frombuffer(f.readframes(f.getnframes()), "<i2")[begin:end].astype(float)
        self.assertGreater(len(x), 24000, f"nothing in {path}")
        return max(abs(x)), np.argmax(np.abs(np.fft.rfft(x * np.hanning(len(x))))) * 48000 / len(x)

    def kill(self, service):
        """The program crashes. What started it starts it again."""
        before = self.bus.process(service)
        os.kill(before, signal.SIGKILL)

        def back():
            try:
                return self.bus.process(service) != before
            except Failed:
                return False

        self.assertTrue(until(back, 15), f"{service} didn't come back")


class Receiving(OnTheRadio):
    def test_the_chip_is_the_one_we_know(self):
        chip = self.bus.look("Radio", "chip")
        self.assertIn("1.0.8", chip["firmware"])
        self.assertTrue(chip["expected"])
        self.assertEqual(self.chip()["charging"], 1)

    def test_tuning(self):
        self.bus.follow("Radio")
        self.tune(14212500)
        self.assertEqual(self.state()["hz"], 14212500)
        self.assertTrue(until(lambda: self.chip()["hz_a"] == 14212500))
        self.assertTrue(until(lambda: any(s[1] == "state" for s in self.bus.signals)), "nobody was told")
        self.listen("nudge", clicks=1)
        self.assertEqual(self.state()["hz"], 14213000, "a click goes to the next whole step")
        self.listen("nudge", clicks=-3)
        self.assertEqual(self.state()["hz"], 14210000)
        self.assertTrue(until(lambda: self.chip()["hz_a"] == 14210000))

    def test_the_dial_is_quick(self):
        """Half of the turns are in the chip within 0.1 s. The whole set that follows once a second would be too late."""
        took = []
        for n in range(15):
            begin = time.monotonic()
            self.listen("tune", hz=14201000 + 1000 * n)
            self.assertTrue(until(lambda: self.chip()["hz_a"] == 14201000 + 1000 * n, every_s=0.005))
            took.append(time.monotonic() - begin)
        self.assertLess(sorted(took)[7], 0.1, took)

    def test_nonsense_changes_nothing(self):
        for args in ({"hz": -1}, {"hz": 0}, {"hz": 10**13}, {"hz": "x"}, {"hz": None}, {}, {"hz": 7e6, "mode": "x"},
                     {"hz": 7000000, "vfo": "C"}, {"hz": [1]}):  # fmt: skip
            with self.subTest(args), self.assertRaises((Refused, Failed)):
                self.listen("tune", **args)
        for what, args in (("mode", {"mode": "xyz"}), ("band", {"name": "xyz"}), ("filter", {"preset": 9}),
                           ("filter", {"low_hz": 3000, "high_hz": 100}), ("nothing", {})):  # fmt: skip
            with self.subTest(what), self.assertRaises((Refused, Failed)):
                self.listen(what, **args)
        state = self.state()
        self.assertEqual((state["hz"], state["mode"]), (14200000, "usb"))

    def test_the_usual_mode(self):
        for hz, modes in (
            (7020000, ["cw"]), (7150000, ["lsb"]), (14250000, ["usb"]), (14020000, ["cw"]), (14074000, ["usb"]),
            (9650000, ["am"]), (98500000, ["wfm"]), (125000000, ["am"]), (3700000, ["lsb"]), (50150000, ["usb"]),
        ):  # fmt: skip
            self.tune(hz)
            self.assertIn(self.state()["mode"], modes, hz)
        self.assertTrue(until(lambda: self.chip()["mode_a"] == 2), "the chip's mode didn't follow")

    def test_your_own_mode_stays_until_another_part(self):
        self.listen("mode", mode="am")
        self.tune(14250000)
        self.assertEqual(self.state()["mode"], "am")
        self.listen("nudge", clicks=20)
        self.assertEqual(self.state()["mode"], "am")
        self.tune(14020000)
        self.assertEqual(self.state()["mode"], "cw")
        self.tune(14250000)
        self.assertEqual(self.state()["mode"], "usb")

    def test_rit(self):
        self.listen("rit", hz=-120)
        self.assertTrue(until(lambda: self.chip()["rit_hz"] == -120))
        self.assertEqual(self.state()["hz"], 14200000)
        self.tune(14205000)
        self.assertEqual(self.state()["rit_hz"], 0)
        self.assertTrue(until(lambda: self.chip()["rit_hz"] == 0))

    def test_band_buttons(self):
        self.listen("band", name="20m")
        self.tune(14205000)
        self.listen("mode", mode="am")
        self.listen("band", by=1)
        self.assertEqual(self.state()["band"], "17m")
        self.assertTrue(18068000 <= self.state()["hz"] <= 18168000)
        self.listen("band", by=-1)
        state = self.state()
        self.assertEqual((state["hz"], state["mode"]), (14205000, "am"), "where you last were, in the mode you used")
        at = HAM.index("20m")
        for want in HAM[at + 1 :] + HAM[: at + 1]:
            self.listen("band", by=1)
            self.assertEqual(self.state()["band"], want)

    def test_a_band_remembers_where_vfo_b_was_too(self):
        self.listen("vfo", use="B")
        self.tune(7152000)
        self.listen("vfo", use="A")
        self.listen("band", name="40m")
        self.assertEqual(self.state()["hz"], 7152000, "where you last were on that band")

    def test_two_vfos(self):
        self.listen("vfo", use="B")
        state = self.state()
        self.assertEqual((state["vfo"], state["hz"], state["mode"]), ("B", 7100000, "lsb"))
        self.assertTrue(until(lambda: self.chip()["use_b"] == 1 and self.chip()["hz_b"] == 7100000))
        self.tune(7150000)
        self.listen("vfo", use="other")
        self.assertEqual(self.state()["hz"], 14200000)
        self.listen("vfo", copy=True)
        self.listen("vfo", use="other")
        self.assertEqual((self.state()["hz"], self.state()["mode"]), (14200000, "usb"))

    def test_one_setting_for_the_whole_radio(self):
        self.set({"radio.pre": True, "radio.agc": "fast"})

        def in_the_chip():
            chip = self.chip()
            vfo = "b" if chip["use_b"] else "a"
            return chip["pre_" + vfo] == 1 and chip["agc_" + vfo] == 2

        self.assertTrue(until(in_the_chip))
        self.listen("vfo", use="B")
        self.assertTrue(until(lambda: self.chip()["use_b"] and in_the_chip()), "swapping the VFO changed PRE or AGC")
        self.tune(3700000)
        self.assertTrue(until(in_the_chip), "changing band changed PRE or AGC")

    def test_each_mode_has_its_own_filter(self):
        self.listen("filter", low_hz=300, high_hz=2200)
        self.assertTrue(until(lambda: (self.chip()["low_hz"], self.chip()["high_hz"]) == (300, 2200)))
        self.assertEqual(self.state()["preset"], 0)
        self.listen("mode", mode="cw")
        self.assertTrue(until(lambda: self.chip()["high_hz"] - self.chip()["low_hz"] == 500), "Morse starts at 500 Hz")
        self.listen("mode", mode="usb")
        state = self.state()
        self.assertEqual((state["low_hz"], state["high_hz"]), (300, 2200))
        self.listen("filter", preset=1)
        self.assertTrue(until(lambda: self.chip()["high_hz"] - self.chip()["low_hz"] == 2500))

    def test_volume_and_mute(self):
        self.set({"radio.volume": 41})
        self.assertTrue(until(lambda: self.chip()["volume"] == 41))
        self.listen("mute", on=True)
        self.assertTrue(until(lambda: self.chip()["volume"] == 0))
        self.assertTrue(self.state()["muted"])
        self.listen("mute", on=False)
        self.assertTrue(until(lambda: self.chip()["volume"] == 41))

    def carrier(self, hz, dbm):
        """A steady carrier on an empty band."""
        path = os.path.join(os.environ["OX62_LOGS"], "carrier.wav")
        with wave.open(path, "wb") as f:  # silence in AM
            f.setnchannels(1)
            f.setsampwidth(2)
            f.setframerate(12000)
            f.writeframes(bytes(24000))
        self.pretend.play(file=path, hz=hz, kind="am", dbm=dbm, repeat=True)

    def newest_line(self):
        """The newest line of the spectrum: middle, width and points. The layout is in src/common/ring.cpp."""
        with open(os.environ["OX62_ROOT"] + "/run/ox62/spectrum", "rb") as f:
            data = f.read()
        _, points, lines, size, newest = struct.unpack_from("<IIIIQ", data)
        at = 32 + newest % lines * size
        _, _, middle, span, _, _ = struct.unpack_from("<QqddII", data, at)
        return middle, span, struct.unpack_from(f"<{points}f", data, at + 40)

    def test_signal_strength_is_right_whatever_is_in_front(self):
        self.tune(33210000, "usb")  # nobody is ever here
        self.carrier(33211000, -73)
        in_front = [
            {},
            {"radio.pre": True},
            {"radio.pre": False, "radio.att": True},
            {"radio.att": False, "radio.rf_gain": 60},
        ]
        self.pretend.battery(supply_volts=13.8)
        time.sleep(5.5)  # it doesn't believe a plug at once
        for settings in in_front:
            self.at_73_dbm(settings, 2)
        # On battery the attenuator is 12 dB stronger. Radio only knows that after a while.
        self.pretend.battery(supply_volts=0)
        for settings in reversed(in_front):
            self.at_73_dbm({"radio.att": False, "radio.rf_gain": 100} | settings, 25)

    def at_73_dbm(self, settings, limit_s):
        """The carrier of 33.211 MHz has the right strength on the meter and in the spectrum, and the right place."""
        self.set(settings)
        time.sleep(0.6)

        def errors():
            middle, span, points = self.newest_line()
            width = span / (len(points) - 1)
            place = middle - span / 2 + points.index(max(points)) * width
            meter = self.bus.look("Radio", "meter")["dbm"]
            return round(meter + 73, 1), round(max(points) + 73, 1), round((place - 33211000) / width / 2, 1)

        right = until(lambda: max(abs(e) for e in errors()) <= 3, limit_s)
        self.assertTrue(right, f"meter, spectrum (dB) and place are wrong by {errors()} with {settings}")

    def test_where_sound_goes(self):
        self.tune(33210000, "usb")
        self.pretend.play(file=self.tone(1500, 2), hz=33209500, kind="usb", dbm=-60, repeat=True)
        heard = os.environ["OX62_LOGS"] + "/heard.wav"
        record = ["pw-record", "--target", "ox62.radio", "--rate", "48000", "--channels", "1", "--format", "s16", heard]
        recorder = subprocess.Popen(record)
        time.sleep(2.5)
        recorder.terminate()
        recorder.wait()
        self.assertAlmostEqual(self.pitch(heard, 24000)[1], 1000, delta=5)
        # Sound that doesn't say where it wants to go is for the person, never for the transmitter.
        card = os.environ["OX62_LOGS"] + "/card.wav"  # all that Linux plays on its wire to the chip
        with wave.open(card) as f:
            before = f.getnframes()
        subprocess.run(["pw-play", self.tone(700, 1)], check=True)
        time.sleep(0.3)
        with wave.open(card) as f:
            f.setpos(before)
            self.assertEqual(f.readframes(f.getnframes()).strip(b"\0"), b"")

    def test_battery(self):
        self.pretend.battery(volts=7.4, supply_volts=0)
        self.assertTrue(until(lambda: abs((self.bus.look("Radio", "power")["volts"] or 0) - 7.4) < 0.06, 5))
        self.assertFalse(self.bus.look("Radio", "power")["plugged_in"])
        self.pretend.battery(supply_volts=13.8)
        self.assertTrue(until(lambda: self.bus.look("Radio", "power")["plugged_in"], 5))

    def test_a_bad_line_to_the_chip(self):
        self.pretend.faults(i2c_error_rate=0.25)
        for k in range(60):
            self.tune(14200000 + 10 * k)
        self.pretend.faults(i2c_error_rate=0)
        self.assertTrue(
            until(lambda: self.chip()["hz_a"] == 14200590, 3), "the chip isn't where the radio thinks it is"
        )

    def test_a_chip_that_talks_but_doesnt_listen(self):
        """Its packets still come, but what is set never arrives: the radio isn't where the screen says it is."""
        self.pretend.faults(i2c_dead=True)
        self.tune(14210000)
        self.assertTrue(until(lambda: not self.bus.look("Radio", "chip")["answering"], 10), "nobody is told")
        self.assertIsNotNone(self.state()["can_send"])
        self.pretend.faults(i2c_dead=False)
        self.assertTrue(until(self.answering, 25))
        self.assertTrue(until(lambda: self.chip()["hz_a"] == 14210000, 3))


class Borrowing(OnTheRadio):
    def test_a_crash_gives_everything_back(self):
        self.listen("filter", low_hz=300, high_hz=2200)
        with Bus() as app:
            app.listen("Radio", "borrow", why="Looking around")
            app.listen("Radio", "tune", hz=9650000)
            app.listen("Radio", "filter", preset=2)
            self.assertEqual(self.state()["hz"], 9650000)
            self.assertEqual(self.state()["borrowed"]["why"], "Looking around")
            self.set({"radio.volume": 25})  # the person carries on meanwhile
            app.close()
            self.assertTrue(until(lambda: self.state()["borrowed"] is None, 1))
        state = self.state()
        self.assertEqual((state["hz"], state["mode"], state["low_hz"], state["high_hz"]), (14200000, "usb", 300, 2200))
        self.assertTrue(until(lambda: self.chip()["hz_a"] == 14200000 and self.chip()["mode_a"] == 2))
        self.assertTrue(until(lambda: self.chip()["volume"] == 25))

    def test_receiving_settings_only_while_borrowing(self):
        self.refused(self.listen, "receive", **{"radio.agc": "fast"})
        self.listen("borrow", why="Decoding")
        self.listen("receive", **{"radio.agc": "fast"})
        self.assertTrue(until(lambda: self.chip()["agc_a"] == 2))
        self.assertEqual(self.bus.look("Settings", "settings")["radio.agc"], "auto")
        self.listen("give_back")
        # Auto is Slow for voice, as radio.agc_auto_voice begins with. The chip's own Auto (3) can't be told which.
        self.assertTrue(until(lambda: self.chip()["agc_a"] == 1))
        self.refused(self.listen, "receive", **{"transmit.rx_only": False})

    def test_staying_where_you_picked(self):
        self.listen("borrow", why="Broadcasts")
        self.listen("tune", hz=9650000)
        self.listen("give_back", stay=True)
        self.assertEqual((self.state()["hz"], self.state()["mode"]), (9650000, "am"))
        self.assertIsNone(self.state()["borrowed"])

    def test_vfo_b_and_a_person_who_touches_something(self):
        with Bus() as app:
            app.listen("Radio", "borrow", why="Listening for you", vfo="B", touch="end")
            app.listen("Radio", "tune", hz=5505000)
            state = self.state()
            self.assertEqual((state["vfo"], state["vfos"]["A"]["hz"]), ("B", 14200000))
            self.listen("touched")
            self.assertTrue(until(lambda: self.state()["borrowed"] is None, 1))
            state = self.state()
            self.assertEqual((state["vfo"], state["hz"], state["vfos"]["B"]["hz"]), ("A", 14200000, 7100000))
            with self.assertRaises(Refused):
                app.listen("Radio", "receive", **{"radio.agc": "fast"})

    def test_one_at_a_time(self):
        self.listen("borrow", why="Scanning")
        with Bus() as other:
            self.refused(other.listen, "Radio", "borrow", why="Me too")
            with self.assertRaises(Refused):
                other.listen("Radio", "give_back")
        self.assertEqual(self.state()["borrowed"]["why"], "Scanning")
        self.listen("give_back")

    def test_no_sending_while_borrowed(self):
        self.listen("borrow", why="Practice", no_sending=True)
        self.assertIsNotNone(self.state()["can_send"])
        with Bus() as other:
            self.refused(self.start, other)
        self.listen("give_back")
        self.assertTrue(until(lambda: self.state()["can_send"] is None, 6))


class Sending(OnTheRadio):
    def test_talking(self):
        lease = self.start(name="A phone")
        self.assertEqual(self.wait_on_air()["who"], "talk")
        state = self.state()["sending"]
        self.assertEqual((state["why"], state["name"]), ("talk", "A phone"))
        time.sleep(1.5)
        self.assertAlmostEqual(self.pretend.state()["watts"], 5, delta=0.3)
        self.assertAlmostEqual(self.bus.look("Radio", "meter")["watts"], 5, delta=0.5)
        self.bus.send("Radio", "stop", id=lease)
        self.wait_quiet(0.3)
        self.assertTrue(until(lambda: self.state()["sending"] is None, 1))
        self.assertEqual([x["hz"] for x in self.air()], [14200000])

    def test_linuxs_sound_goes_out(self):
        lease = self.start(why="message", sound="linux")
        self.assertEqual(self.wait_on_air()["who"], "linux")
        playing = subprocess.Popen(["pw-play", "--target", "ox62.send", self.tone(1000, 2.5)])
        self.addCleanup(playing.wait)
        self.assertTrue(until(lambda: self.pretend.state()["watts"] > 4.5, 3), "no power from a loud sound")
        self.bus.send("Radio", "stop", id=lease)
        self.wait_quiet(0.3)
        sent = self.air()[0]
        self.assertEqual((sent["hz"], sent["mode"]), (14200000, "usb"), "voice keeps the mode you're in")
        loud, hz = self.pitch(os.environ["OX62_LOGS"] + "/on-air.wav", sent["wav_from"], sent["wav_to"])
        self.assertGreater(loud, 20000, "the sound isn't on the air")
        self.assertAlmostEqual(hz, 1000, delta=5)

    def test_only_one_sends(self):
        lease = self.start()
        with Bus() as other:
            self.refused(self.start, other)
            try:  # whether it says no or nothing at all, it does nothing
                other.send("Radio", "stop", id=lease)
            except (Refused, Failed):
                pass
            self.wait_on_air()
        time.sleep(0.3)
        self.assertTrue(self.on_air(), "somebody else ended it")
        self.bus.send("Radio", "stop", id=lease)
        self.wait_quiet(0.3)

    def test_a_hold_that_isnt_renewed(self):
        lease = self.start(hold_ms=600)
        self.wait_on_air()
        for _ in range(8):
            time.sleep(0.2)
            self.bus.send("Radio", "hold", id=lease)
        self.assertTrue(self.on_air())
        self.wait_quiet(0.9)
        with self.assertRaises((Refused, Failed)):  # a renewal that comes too late never starts it again
            self.bus.send("Radio", "hold", id=lease)
        time.sleep(0.3)
        self.assertFalse(self.on_air())

    def test_nobody_says_how_long(self):
        """A program that hangs is off the air within a second, whatever it asked for."""
        for more in ({}, {"hold_ms": 60000}):
            self.bus.send("Radio", "start", why="digital", sound="linux", **more)
            self.wait_on_air()
            self.wait_quiet(1.3)
            self.assertTrue(until(lambda: self.state()["can_send"] is None, 1))
        self.tune(14020000, "cw")
        self.bus.send("Radio", "morse", text="TTTTTTTTTTTTTTTT", wpm=5)
        self.wait_on_air()
        self.wait_quiet(2.3)  # the chip itself stays ready for the next dot for up to a second

    def test_the_longest_time(self):
        lease = self.start(at_most_s=1)
        self.wait_on_air()
        end = time.monotonic() + 1.6
        while time.monotonic() < end:
            try:
                self.bus.send("Radio", "hold", id=lease)
            except (Refused, Failed):
                pass
            time.sleep(0.1)
        self.assertFalse(self.on_air())
        self.assertAlmostEqual(self.air()[0]["seconds"], 1, delta=0.4)

    def test_the_sender_is_killed(self):
        code = (
            "import time, ox62; b = ox62.Bus(); id = b.send('Radio', 'start', why='digital', sound='linux')['id'];"
            "b.goes_on('send', 'hold', id=id); time.sleep(60)"
        )
        here = os.path.dirname(os.path.abspath(__file__))
        sender = subprocess.Popen([sys.executable, "-c", code], cwd=here)
        try:
            self.wait_on_air(4)
        finally:
            sender.kill()
            sender.wait()
        self.wait_quiet(1)
        self.assertTrue(until(lambda: self.state()["sending"] is None, 1))

    def test_rx_only_stops_it(self):
        self.start()
        self.wait_on_air()
        self.set({"transmit.rx_only": True})
        self.wait_quiet(0.5)
        self.assertTrue(until(lambda: self.state()["sending"] is None, 1))

    def test_the_chip_falls_silent(self):
        self.start()
        self.wait_on_air()
        self.pretend.faults(silent=True)
        self.wait_quiet(5)
        self.refused(self.start)

    def test_radio_is_killed_while_sending(self):
        self.start()
        self.wait_on_air()
        time.sleep(0.5)
        killed = time.monotonic()
        self.kill("Radio")
        self.assertTrue(until(self.answering, 15))
        self.assertFalse(self.on_air())
        self.assertLess(self.air()[-1]["seconds"], time.monotonic() - killed + 1)
        self.assertLess(self.air()[-1]["seconds"], 2.5, "it went on without anybody in charge")
        state = self.state()
        self.assertEqual((state["hz"], state["mode"], state["sending"]), (14200000, "usb", None))
        time.sleep(1)
        self.assertEqual(len(self.air()), 1, "it began sending again by itself")

    def test_radio_is_killed_in_a_morse_dash(self):
        self.tune(14020000, "cw")
        self.morse("TTTTTTTTTTTTTTTT", 5)
        self.wait_on_air()
        self.assertTrue(until(lambda: self.pretend.state()["lines"]["203"] == 0, 2))
        os.kill(self.bus.process("Radio"), signal.SIGKILL)
        self.assertTrue(until(lambda: self.pretend.state()["lines"]["203"] == 1, 1), "the Morse key stayed down")
        self.wait_quiet(1.5)
        self.assertTrue(until(self.answering, 15))
        self.assertFalse(self.on_air())

    def freeze(self, service, seconds):
        """The whole program stands still, as when Linux has nothing left for it."""
        process = self.bus.process(service)
        os.kill(process, signal.SIGSTOP)
        try:
            time.sleep(seconds)
        finally:
            os.kill(process, signal.SIGCONT)

    def test_radio_hangs_in_a_morse_dash(self):
        self.tune(14020000, "cw")
        self.morse("TTTTTTTTTTTTTTTT", 5)
        self.wait_on_air()
        self.assertTrue(until(lambda: self.pretend.state()["lines"]["203"] == 0, 2))
        self.freeze("Radio", 1.2)
        self.assertEqual(self.pretend.state()["lines"]["203"], 1, "the Morse key stayed down")
        self.wait_quiet(2)

    def test_no_antenna(self):
        """Lowering the power doesn't help when nothing is connected, so it ends."""
        self.pretend.antenna(swr=20)
        self.start()
        self.wait_on_air()
        self.wait_quiet(7)
        self.assertIn("antenna", self.bus.look("Radio", "stopped")["why"])

    def test_relays_wait(self):
        """The tuner, the preamplifier and the attenuator only switch with nothing on the air."""
        lease = self.start()
        self.wait_on_air()
        self.set({"radio.pre": True, "radio.att": True, "radio.atu": True, "radio.volume": 35})
        self.assertTrue(until(lambda: self.chip()["volume"] == 35))
        time.sleep(0.3)
        chip = self.chip()
        self.assertEqual((chip["pre_a"], chip["att_a"], chip["atu"]), (0, 0, 0))
        self.bus.send("Radio", "stop", id=lease)
        done = lambda: (lambda c: (c["pre_a"], c["att_a"], c["atu"]))(self.chip()) == (1, 1, 1)
        self.assertTrue(until(done, 2))

    def test_the_connection_drops(self):
        """0.9 s without a word from the web server, and the page has nothing left: no control, and nothing sent."""
        self.set({"web.transmit": "home"})
        with Bus(service="Web") as web:
            web.listen("Radio", "take_control", name="Phone", hold_ms=900)
            for _ in range(8):
                time.sleep(0.2)
                web.listen("Radio", "hold_control", hold_ms=900)
            self.assertEqual(self.state()["control"]["who"], "web")
            lease = web.send("Radio", "start", why="talk", sound="linux", name="Phone", hold_ms=900)["id"]
            web.goes_on("send", "hold", id=lease)
            self.wait_on_air()
            self.wait_quiet(1.3)
            self.assertEqual(self.state()["control"]["who"], "radio")
            with self.assertRaises(Refused):
                web.listen("Radio", "hold_control", hold_ms=900)

    def test_morse(self):
        self.tune(14020000, "cw")
        begin = self.pretend.state()["now"]
        self.morse("EE T", 12)
        self.wait_on_air()
        # Break-in is as it was set, so it can be off the air between two letters.
        self.assertTrue(until(lambda: self.bus.look("Radio", "morse") is None, 4))
        self.wait_quiet(1.5)
        self.assertEqual({x["who"] for x in self.air()}, {"morse"})
        edges = [t for down_up in self.pretend.keying(since=begin) for t in down_up]
        dots = [(b - a) / 0.1 for a, b in zip(edges, edges[1:])]
        for got, want in zip(dots, (1, 3, 1, 7, 3), strict=True):  # what "EE T" is, at 100 ms a dot
            self.assertAlmostEqual(got, want, delta=0.4, msg=str(dots))
        before = len(self.air())
        self.morse("TTTTTTTTTTTTTTTT", 5)
        self.assertTrue(until(lambda: len(self.air()) > before, 2))
        self.bus.send("Radio", "morse_stop")
        self.assertTrue(until(lambda: self.pretend.state()["lines"]["203"] == 1, 0.2), "the Morse key stayed down")
        self.wait_quiet(1.5)  # the chip itself stays ready for the next dot for up to a second
        self.assertEqual(self.pretend.state()["lines"]["203"], 1)

    def test_where_it_may_send(self):
        for hz, mode in ((9650000, "am"), (98000000, "wfm"), (125000000, "am"), (14360000, "usb"), (27555000, "usb")):
            self.tune(hz, mode)
            self.assertTrue(until(lambda: self.state()["can_send"], 1), hz)
            self.assertEqual(self.refused(self.start), self.state()["can_send"])
            self.assertTrue(until(lambda: self.chip()["hz_a"] == hz and self.chip()["tenth_watts"] == 0, 1), hz)
            self.pretend.press(what="hand_mic", seconds=0.3)
            time.sleep(0.4)
            self.assertEqual(self.air(), [], f"the hand microphone transmitted on {hz}")
        self.set({"transmit.allowed": "anywhere"})
        for hz, mode in ((98000000, "wfm"), (125000000, "am")):  # receive only, whatever is set
            self.tune(hz, mode)
            time.sleep(1.2)
            self.refused(self.start)
            self.pretend.press(what="hand_mic", seconds=0.3)
            time.sleep(0.4)
            self.assertEqual(self.air(), [], f"the hand microphone transmitted on {hz}")
        self.tune(9650000, "am")
        self.assertTrue(until(lambda: self.state()["can_send"] is None, 6))
        lease = self.start()
        self.assertEqual(self.wait_on_air()["hz"], 9650000)
        self.bus.send("Radio", "stop", id=lease)

    def test_ham_bands_the_chip_doesnt_know(self):
        self.tune(5270000, "usb")
        self.assertTrue(until(lambda: self.state()["can_send"] is None, 6), self.state()["can_send"])
        lease = self.start()
        self.assertEqual(self.wait_on_air(4)["hz"], 5270000)
        self.bus.send("Radio", "stop", id=lease)
        self.wait_quiet(0.3)
        self.tune(14200000)
        self.assertTrue(until(lambda: self.pretend.state()["open"] == 0, 6), "the chip stayed open everywhere")

    def test_power(self):
        self.set({"transmit.watts": 2})
        self.assertTrue(until(lambda: self.chip()["tenth_watts"] == 20))
        self.set({"transmit.watts": 5, "transmit.max_watts": 3})
        self.assertTrue(until(lambda: self.chip()["tenth_watts"] == 30), "the limit for everything")
        lease = self.start(watts=1)
        self.assertEqual(self.wait_on_air()["set_watts"], 1)
        self.bus.send("Radio", "stop", id=lease)
        self.assertTrue(until(lambda: self.chip()["tenth_watts"] == 30))

    def test_a_bad_antenna_lowers_the_power(self):
        self.pretend.antenna(swr=9)
        self.pretend.press(what="hand_mic")
        self.wait_on_air()
        self.assertTrue(until(lambda: self.pretend.state()["watts"] < 1.5 and self.chip()["tenth_watts"] <= 12, 6))
        self.assertTrue(self.on_air(), "it lowers the power, it doesn't stop you")
        self.pretend.let_go()
        self.pretend.antenna()
        self.wait_quiet(1)
        self.assertTrue(until(lambda: self.chip()["tenth_watts"] == 50, 3), "the next one starts with your own power")

    def test_split_and_xit(self):
        self.tune(14210000, "usb", "B")
        self.listen("vfo", use="A")
        self.set({"transmit.split": True})
        lease = self.start()
        self.assertEqual(self.wait_on_air()["hz"], 14210000)
        self.bus.send("Radio", "stop", id=lease)
        self.wait_quiet(0.3)
        self.assertTrue(until(lambda: self.chip()["hz_a"] == 14200000 and not self.chip()["use_b"]))
        self.assertEqual((self.state()["vfo"], self.state()["hz"]), ("A", 14200000))
        self.set({"transmit.split": False, "transmit.xit_hz": 150})
        self.assertTrue(until(lambda: self.chip()["xit_hz"] == 150))
        self.pretend.press(what="hand_mic", seconds=0.3)
        self.assertEqual(self.wait_on_air()["hz"], 14200150)
        self.wait_quiet(2)

    def test_the_antenna_tuner(self):
        self.pretend.antenna(swr=3.5)
        for how, result in (("works", "matched"), ("never_matches", "no_match"), ("never_starts", "did_not_start")):
            self.pretend.faults(atu=how)
            before = len(self.air())
            self.bus.send("Radio", "tune_atu")
            self.assertTrue(until(lambda: self.bus.look("Radio", "atu")["tuning"]))
            self.assertTrue(until(lambda: not self.bus.look("Radio", "atu")["tuning"], 8), how)
            self.assertEqual(self.bus.look("Radio", "atu")["result"], result)
            self.assertTrue(until(lambda: self.chip()["atu_tune"] == 0), "the tune bit stayed on")
            self.assertEqual(len(self.air()) > before, how != "never_starts")

    def test_listen_and_look_never_send(self):
        self.pretend.forbid(why="nobody asked to transmit")
        self.tune(14020000, "cw")
        everything = {
            "tune": {"hz": 14030000}, "nudge": {"clicks": 1}, "rit": {"hz": 10}, "step": {"by": 1},
            "mute": {"on": False}, "mode": {"mode": "cw"}, "band": {"name": "20m"}, "vfo": {"use": "A"}, "filter": {"preset": 1},
            "borrow": {"why": "x"}, "give_back": {}, "touched": {}, "start": {"why": "talk", "sound": "mic"},
            "morse": {"text": "E"}, "tune_atu": {}, "firmware_mode": {"on": True},
        }  # fmt: skip
        for what, args in everything.items():
            try:
                self.listen(what, **args)
            except (Refused, Failed):
                pass
            with self.assertRaises((Refused, Failed)):
                self.bus.call("Radio", "look", "start", args)
        for what in ("start", "morse", "tune_atu", "firmware_mode"):
            with self.assertRaises(Failed, msg=f"{what} is on the Listen door"):
                self.listen(what, **everything[what])
        time.sleep(1)
        self.assertEqual(self.air(), [])


class RxOnly(OnTheRadio):
    def shut(self):
        """RX only, and the chip's own list of bands shut, which waits until 3 s after a transmission."""
        self.set({"transmit.rx_only": True})
        self.assertTrue(self.state()["can_send"])
        shut = until(lambda: not any(self.pretend.state()["bands_on"]) and not self.pretend.state()["open"], 8)
        self.assertTrue(shut, "the chip's own list of bands is still open")
        self.assertEqual(self.chip()["tenth_watts"], 0)
        self.pretend.forbid(why="RX only is on")

    def try_everything(self):
        for why, sound in (("talk", "mic"), ("talk", "linux"), ("message", "linux"), ("digital", "linux"),
                           ("antenna", "linux"), ("usb", "mic")):  # fmt: skip
            self.refused(self.start, why=why, sound=sound)
        self.refused(self.bus.send, "Radio", "morse", text="CQ")
        self.refused(self.bus.send, "Radio", "tune_atu")
        for what in ("hand_mic", "key", "speak"):
            self.pretend.press(what=what)
            time.sleep(0.25)
            self.pretend.let_go()

    def test_nothing_gets_out(self):
        self.set({"transmit.vox": True, "transmit.vox_sensitivity": 80, "morse.key": "straight"})
        self.shut()
        for allowed in ("ham", "anywhere"):
            self.set({"transmit.allowed": allowed})
            for hz, mode in ((14200000, "usb"), (3650000, "lsb"), (7020000, "cw"), (5270000, "usb"), (29600000, "fm"),
                             (9650000, "am"), (125000000, "am")):  # fmt: skip
                with self.subTest(hz=hz, allowed=allowed):
                    self.tune(hz, mode)
                    self.try_everything()
        self.set({"transmit.watts": 8, "transmit.split": True, "transmit.xit_hz": 200, "morse.trainer": True})
        self.tune(14200000, "usb")
        self.try_everything()
        self.assertEqual(self.air(), [], "RX only is on, and this was on the air")
        self.assertFalse(any(self.pretend.state()["bands_on"]))

        # The same hands on the same buttons do transmit once it's off, so this test can fail.
        self.pretend.forbid()
        self.set(
            {"transmit.rx_only": False, "transmit.split": False, "transmit.allowed": "ham", "morse.trainer": False}
        )
        self.assertTrue(until(lambda: self.state()["can_send"] is None, 6))
        self.pretend.press(what="hand_mic", seconds=0.3)
        self.wait_on_air()
        self.wait_quiet(1)  # or it lets go of the next test's button

    def test_a_button_held_while_it_comes_on(self):
        """Nothing can make the chip let go of a button. But its power goes at once, and next time it does nothing."""
        for what, mode in (("hand_mic", "usb"), ("key", "cw")):
            self.pretend.forbid()
            self.set({"transmit.rx_only": False, "morse.key": "straight"})
            self.tune(14060000, mode)
            self.assertTrue(until(lambda: self.state()["can_send"] is None, 6))
            self.pretend.press(what=what)
            self.assertTrue(until(lambda: self.pretend.state()["watts"] > 1, 2), f"{what} doesn't transmit")
            self.set({"transmit.rx_only": True})
            self.assertTrue(until(lambda: self.pretend.state()["watts"] <= 0.1, 1), f"{what} still has power")
            self.pretend.let_go()
            self.shut()
            before = len(self.air())
            self.pretend.press(what=what, seconds=0.3)
            time.sleep(0.5)
            self.assertEqual(len(self.air()), before)

    def test_a_button_held_while_the_chip_comes_on(self):
        """Until its list of bands is shut it's the factory's own. So a button held from before is on the air, but with
        no power, and the list has to wait until 3 s after it's let go."""
        self.shut()
        for _ in range(2):
            self.pretend.switch(on=False)
            self.assertTrue(until(lambda: not self.answering(), 8))
            self.pretend.forbid()
            self.pretend.press(what="hand_mic")
            self.pretend.switch(on=True)
            self.wait_on_air(10)
            time.sleep(1)
            self.pretend.let_go()
            self.assertLessEqual(max(x["watts"] for x in self.air()), 0.1)
            self.shut()
            before = len(self.air())
            self.pretend.press(what="hand_mic", seconds=0.3)
            time.sleep(0.5)
            self.assertEqual(len(self.air()), before)

    def test_it_stays_on_after_a_pause(self):
        """The chip may have the factory's list of bands again after a pause, and wouldn't say so."""
        self.shut()
        self.pretend.forbid()
        process = self.bus.process("Radio")
        os.kill(process, signal.SIGSTOP)
        time.sleep(1.8)
        self.assertTrue(any(self.pretend.state()["bands_on"]))
        self.pretend.forbid(why="RX only is on")
        os.kill(process, signal.SIGCONT)
        self.assertTrue(until(lambda: not any(self.pretend.state()["bands_on"]), 6))
        self.try_everything()
        self.assertEqual(self.air(), [])

    def test_it_stays_on_when_the_chip_hangs(self):
        self.shut()
        self.pretend.faults(i2c_dead=True, silent=True)
        resets = [e for e in self.pretend.events() if e["what"] == "reset"]
        again = until(lambda: [e for e in self.pretend.events() if e["what"] == "reset"] != resets, 15)
        self.assertTrue(again, "Radio never started the chip again")
        self.pretend.faults(i2c_dead=False, silent=False)  # but now it has the factory's own list of bands
        self.assertTrue(until(self.answering, 25))
        self.assertTrue(until(lambda: self.chip()["hz_a"] == 14200000, 5))
        self.assertTrue(until(lambda: not any(self.pretend.state()["bands_on"]), 5))
        self.try_everything()
        self.assertEqual(self.air(), [])

    def test_it_stays_on_over_a_restart(self):
        self.shut()
        before = len(self.pretend.events())
        self.kill("Radio")
        self.assertTrue(until(self.answering, 15))
        # On a busy computer it was away for so long that the chip has the factory's list again, as after a pause.
        if any("its own list of bands" in e["what"] for e in self.pretend.events()[before:]):
            self.assertTrue(until(lambda: not any(self.pretend.state()["bands_on"]), 6))
        self.try_everything()
        self.assertEqual(self.air(), [])
        # The chip forgets when the radio is switched off, so its list has to be shut again.
        self.pretend.switch(on=False)
        self.assertTrue(until(lambda: not self.answering(), 8))
        self.pretend.switch(on=True)
        self.assertTrue(until(self.answering, 20))
        self.assertTrue(until(lambda: self.chip()["hz_a"] == 14200000, 5))
        self.assertTrue(until(lambda: not any(self.pretend.state()["bands_on"]), 5))
        self.try_everything()
        self.assertEqual(self.air(), [])
        self.pretend.forbid()
        self.set({"transmit.rx_only": False})
        self.assertTrue(
            until(lambda: all(self.pretend.state()["bands_on"]), 6), "the factory's own list didn't come back"
        )


class SwitchingOn(OnTheRadio):
    def test_everything_is_where_you_left_it(self):
        self.tune(14212000)
        self.listen("band", name="30m")
        self.tune(10120000, "cw", "A")
        self.tune(7150000, "lsb", "B")
        self.listen("vfo", use="B")
        self.listen("filter", preset=3)
        self.set({"radio.volume": 47, "radio.att": True})
        width = self.state()["high_hz"] - self.state()["low_hz"]
        time.sleep(4)  # "shortly after you stop tuning"
        self.pretend.forbid(why="it always starts up receiving")
        # The battery dies: nothing gets to say goodbye.
        self.pretend.switch(on=False)
        self.kill("Settings")
        self.kill("Radio")
        self.pretend.switch(on=True)
        self.assertTrue(until(self.answering, 25))
        state = self.state()
        self.assertEqual((state["vfo"], state["hz"], state["mode"]), ("B", 7150000, "lsb"))
        self.assertEqual(state["vfos"]["A"], {"hz": 10120000, "mode": "cw"})
        self.assertEqual((state["preset"], state["high_hz"] - state["low_hz"]), (3, width))
        self.assertTrue(until(lambda: self.chip()["use_b"] == 1, 5))
        chip = self.chip()
        self.assertEqual((chip["hz_a"], chip["hz_b"], chip["volume"]), (10120000, 7150000, 47))
        self.assertEqual((chip["att_b"], chip["send_talk"], chip["send_linux"]), (1, 0, 0))
        self.listen("vfo", use="A")
        self.listen("band", name="20m")
        self.assertEqual(self.state()["hz"], 14212000, "where you last were on that band")
        self.assertIsNone(self.state()["sending"])

    def test_a_new_radio_only_receives(self):
        with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "data", "settings.json")) as f:
            start = re.search(r'"transmit.rx_only".*?"start": (\w+)', f.read())
        self.assertEqual(start[1], "true")

    def test_the_order_at_the_start(self):
        """No wrong value is ever live, and no transmit band is touched before the settings are in."""
        time.sleep(4)  # until it has saved the place
        self.pretend.switch(on=False)
        self.kill("Radio")
        begin = self.pretend.state()["now"]
        self.pretend.switch(on=True)
        self.assertTrue(until(self.answering, 25))
        writes = self.pretend.writes(since=begin)
        self.assertEqual(
            (writes[0]["address"], len(writes[0]["data"]) // 2), (0, 216), "the first write isn't the whole block"
        )
        first = struct.unpack("<54I", bytes.fromhex(writes[0]["data"]))
        self.assertEqual(first[1], 14200000)
        self.assertEqual(first[12] & 0xCE010, 0, "a transmit bit in the first block")
        self.assertTrue(first[21] & 0x10, "charging stops at every start")
        time.sleep(2.5)
        blocks = [w["time"] for w in self.pretend.writes(since=begin) if w["address"] == 0 and len(w["data"]) == 432]
        self.assertLess(
            max(b - a for a, b in zip(blocks, blocks[1:])), 0.7, "a pause as long as the chip may forget after"
        )

    def test_settings_is_killed(self):
        self.set({"radio.volume": 52})
        time.sleep(1.5)
        self.kill("Settings")
        self.tune(14230000)
        self.assertTrue(until(lambda: self.bus.there("Settings"), 10))
        self.assertEqual(self.bus.look("Settings", "settings")["radio.volume"], 52)
        self.assertEqual(self.chip()["volume"], 52)
        self.set({"radio.volume": 20})
        self.assertTrue(until(lambda: self.chip()["volume"] == 20, 3), "Radio doesn't follow the new Settings")

    def test_another_firmware(self):
        def restart(version):
            self.pretend.switch(on=False)
            self.assertTrue(until(lambda: not self.bus.look("Radio", "chip")["answering"], 8))
            self.pretend.firmware(version=version)
            self.pretend.switch(on=True)
            self.assertTrue(until(self.answering, 25))

        restart("V1.2.4")
        chip = self.bus.look("Radio", "chip")
        self.assertIn("1.2.4", chip["firmware"])
        self.assertFalse(chip["expected"])
        restart("V1.0.8")
        self.assertTrue(self.bus.look("Radio", "chip")["expected"])


class TheSettings(OnTheRadio):
    def settings(self):
        return self.bus.look("Settings", "settings")

    def test_all_or_none(self):
        with self.assertRaises((Refused, Failed)):
            self.set({"radio.volume": 77, "radio.nothing_like_this": 1})
        with self.assertRaises((Refused, Failed)):
            self.set({"radio.volume": 77, "radio.squelch": 5000})
        for wrong in ("loud", None, [1], -1, 101):
            with self.assertRaises((Refused, Failed), msg=wrong):
                self.set({"radio.volume": wrong})
        self.assertEqual(self.settings()["radio.volume"], 30)

    def test_everybody_hears_only_what_changed(self):
        with Bus() as follower:
            follower.follow("Settings")
            self.set({"radio.volume": 33})
            heard = until(lambda: [s for s in follower.signals if s[1] == "settings"])
        self.assertEqual(heard[0][2], {"radio.volume": 33})

    def test_secrets_stay_secret(self):
        with Bus() as follower:
            follower.follow("Settings")
            self.bus.change("Settings", "set_secret", name="tunnel.key", value="not_for_everyone")
            self.assertEqual(self.bus.change("Settings", "secret", name="tunnel.key"), "not_for_everyone")
            self.assertNotIn("not_for_everyone", json.dumps(self.settings()))
            time.sleep(0.2)
            self.assertNotIn("not_for_everyone", json.dumps([s[:3] for s in follower.signals]))
        with self.assertRaises((Refused, Failed)):
            self.bus.look("Settings", "secret", name="tunnel.key")

    def test_where_you_are_when_settings_crashes(self):
        kept = lambda: self.bus.look("Settings", "place")["vfos"]["A"]["hz"]
        self.tune(14321000, "usb")
        self.assertTrue(until(lambda: kept() == 14321000))
        self.kill("Settings")  # within the second in which nothing is on the card yet
        self.assertTrue(until(lambda: kept() == 14321000, 3), f"Settings keeps {kept()}")

    def test_memories(self):
        self.bus.listen("Settings", "memory_add", hz=5505000, mode="usb", name="Volmet")
        time.sleep(1.5)
        self.kill("Settings")
        found = [m for m in self.bus.look("Settings", "memories") if m["name"] == "Volmet"]
        self.assertEqual([(m["hz"], m["mode"]) for m in found], [(5505000, "usb")])
        self.bus.change("Settings", "memory_delete", id=found[0]["id"])
        self.assertNotIn("Volmet", json.dumps(self.bus.look("Settings", "memories")))


if __name__ == "__main__":
    unittest.main()
