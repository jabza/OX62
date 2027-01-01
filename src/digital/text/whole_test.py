#!/usr/bin/env python3
"""Running text on the pretend radio: RTTY and PSK31 are made here by hand, so that a mistake which our own reader and
sender share would show. Run with:

    tests/run-here.sh --only "radio settings digital" BUILD-FOLDER -- src/digital/text/whole_test.py [TEST...]
"""

import itertools
import os
import sys
import time
import unittest
import wave

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.realpath(__file__)), "../../../tests/whole"))
from ox62 import Bus, until
from radio_test import OnTheRadio

RATE = 48000
HERE = 14066000  # the pretend radio has its own PSK31 above 14070
LETTERS = "\0E\nA SIU\rDRJNFCKTZLWHYPQOBG\0MXV\0"
FIGURES = "\x003\n- \a87\r$4',!:(5\")2#6019?&\0./;\0"
PSK = {" ": "1", "\n": "11101", "\r": "11111", "e": "11", "d": "101101", "k": "10111111", "p": "111111", "s": "10111",
       "C": "10101101", "Q": "111011101", "9": "110110111", "X": "101110101", "Y": "101111011", "Z": "1010101101",
       "0": "10110111", "A": "1111101", "B": "11101011"}  # fmt: skip


def rtty(text, hz=1500, seconds_before=1):
    """45.45 baud, mark 170 Hz above space, 1.5 stop bits."""
    codes, figures = [], False
    for c in text:
        if c not in LETTERS and not figures or figures and c not in FIGURES:
            figures = not figures
            codes.append(27 if figures else 31)
        codes.append((FIGURES if figures else LETTERS).index(c))
        figures = figures and c != " "
    halves = [1] * round(seconds_before * 2 * 45.45)
    for code in codes:
        halves += [0, 0] + [code >> bit & 1 for bit in range(5) for _ in range(2)] + [1, 1, 1]
    halves += [1] * 40
    at = (np.arange(int(len(halves) / 90.9 * RATE)) / RATE * 90.9).astype(int)
    tone = hz - 85 + 170 * np.array(halves)[at]
    return np.sin(2 * np.pi * np.cumsum(tone) / RATE)


def psk31(text, hz=1000):
    bits = "0" * 40 + "".join(PSK[c] + "00" for c in text) + "1" * 30
    sign, signs = 1, []
    for b in bits:
        sign = sign if b == "1" else -sign
        signs.append(sign)
    n = RATE * 4 // 125
    shape = np.concatenate([[(a + b) / 2 + (a - b) / 2 * np.cos(np.pi * np.arange(n) / n)] for a, b in
                            itertools.pairwise(signs)], axis=1)[0]  # fmt: skip
    return shape * np.sin(2 * np.pi * hz * np.arange(len(shape)) / RATE)


def read_rtty(sound, hz):
    """What a plain teletype writes: it looks for a start bit, and then at the middle of each bit."""
    t = np.arange(len(sound)) / RATE
    bit = round(RATE / 45.45)
    part = [np.abs(np.convolve(sound * np.exp(-2j * np.pi * f * t), np.ones(bit) / bit, "same")) for f in
            (hz + 85, hz - 85)]  # fmt: skip
    mark, there = part[0] > part[1], part[0] + part[1] > 0.1
    text, figures, at = "", False, bit
    while at + 7 * bit < len(sound):
        if mark[at] or not mark[at - 1] or not there[at]:
            at += 1
            continue
        code = sum(int(mark[at + round((1.5 + i) * RATE / 45.45)]) << i for i in range(5))
        if code in (27, 31):
            figures = code == 27
        else:
            text += (FIGURES if figures else LETTERS)[code]
            figures = figures and code != 4
        at += round(6.7 * RATE / 45.45)
    return text


class Text(OnTheRadio):
    def setUp(self):
        super().setUp()
        self.set({"me.call": "Q0ABC", "me.grid": "IO91WM", "transmit.digital_max_watts": 5})
        self.assertTrue(until(lambda: self.bus.there("Digital"), 10))
        self.screen = Bus(service="Display")
        self.addCleanup(self.screen.close)
        self.assertTrue(until(lambda: self.digital()["mode"] is None, 3), "still open from the test before")

    def digital(self):
        return self.bus.look("Digital", "state")

    def text(self):
        return self.bus.look("Digital", "text")

    def written(self, yours=False):
        return "|".join(line["text"] for line in self.text()["lines"] if line["yours"] == yours)

    def open(self, mode, kind=""):
        self.screen.listen("Digital", "open", mode=mode, kind=kind)
        self.assertTrue(until(lambda: self.state()["borrowed"] and self.state()["mode"] == "usb-d", 3))
        self.screen.listen("Digital", "tune", hz=HERE)
        self.assertTrue(until(lambda: self.state()["hz"] == HERE, 3))
        self.assertTrue(until(lambda: self.digital()["can_send"] is None, 6), self.digital()["can_send"])

    def play(self, sound, dbm=-70):
        path = os.path.join(os.environ["OX62_LOGS"], f"{self.id()}.wav")
        with wave.open(path, "wb") as f:
            f.setparams((1, 2, RATE, 0, "NONE", None))
            f.writeframes((sound * 0.5 * 32767).astype("<i2").tobytes())
        self.pretend.play(file=path, hz=HERE, kind="usb", dbm=dbm)

    def beside(self):
        """How far the mark is from the nearest signal."""
        return min((abs(hz - self.digital()["mark_hz"]) for hz in self.text()["signals_hz"]), default=1000)

    def sound(self, sent):
        with wave.open(os.path.join(os.environ["OX62_LOGS"], "on-air.wav")) as f:
            f.setpos(sent["wav_from"])
            return np.frombuffer(f.readframes(sent["wav_to"] - sent["wav_from"]), "<i2") / 32768

    # ----

    def test_two_stations_are_read(self):
        """RTTY 60 Hz beside the mark, and PSK31 20 Hz beside it: each is found, read and marked."""
        for mode, kind, mark, sound, hz, near, beside, wanted in (
            ("rtty", "ham", 1500, rtty("\r\nCQ CQ DE Q9XYZ Q9XYZ Q9XYZ PSE K\r\n", 1560), 1560, 12, 12, "CQ CQ DE Q9XYZ"),
            ("psk31", "", 1000, psk31("CQ CQ de Q9XYZ Q9XYZ Q9XYZ pse k\n", 1020), 1020, 8, 3, "CQ CQ de Q9XYZ"),
        ):
            with self.subTest(mode):
                self.open(mode, kind)
                self.screen.listen("Digital", "mark", hz=mark)
                time.sleep(1)
                self.play(sound)
                self.assertTrue(until(lambda w=wanted: w in self.written(), 25), self.written())
                self.assertTrue(until(lambda: self.text()["heard_calls"], 10), self.written())
                self.assertEqual(self.text()["heard_calls"][0]["call"], "Q9XYZ")
                # The pretend sound card is up to 5 Hz in 1000 too fast while it begins, so the mark is compared with
                # what is there, too.
                self.assertTrue(until(lambda h=hz, n=near: abs(self.digital()["mark_hz"] - h) <= n, 5),
                                self.digital()["mark_hz"])  # fmt: skip
                self.assertTrue(until(lambda n=beside: self.beside() <= n, 5), self.beside())
                self.assertTrue(until(lambda: self.text()["quality"] == "none", 25), "it's over")

    def test_sent_in_rtty(self):
        """A plain teletype reads what we send, on the mark's frequency, and it's on the screen as it goes out."""
        self.open("rtty", "ham")
        self.screen.listen("Digital", "mark", hz=900)
        self.screen.send("Digital", "say", text="Q9XYZ de Q0ABC ur 599 k")
        self.wait_on_air(6)
        self.assertTrue(until(lambda: self.written(yours=True), 5))
        self.assertTrue("Q9XYZ DE Q0ABC UR 599 K".startswith(self.written(yours=True)))
        self.assertTrue(until(lambda: self.digital()["doing"] != "sending", 15))
        self.wait_quiet(1)
        self.assertEqual(self.written(yours=True), "Q9XYZ DE Q0ABC UR 599 K")
        sent = self.air()[0]
        read = read_rtty(self.sound(sent), HERE + 900 - sent["hz"])
        self.assertEqual(read.replace("\r", "").strip("\n\0"), "Q9XYZ DE Q0ABC UR 599 K")
        self.assertNotIn("Q9XYZ", self.written(), "our own signal was read")

    def test_the_weather_service_is_only_heard(self):
        self.open("rtty", "weather")
        self.assertEqual(self.digital()["mark_hz"], 1500)
        self.screen.send("Digital", "say", text="CQ")
        time.sleep(1.5)
        self.assertEqual(self.air(), [])

    def test_mcp_only_listens(self):
        self.open("psk31")
        with Bus(service="Mcp") as mcp:
            for action, args in (("next_signal", {}), ("squelch", {"on": False}), ("mark", {"hz": 700})):
                self.refused(mcp.listen, "Digital", action, **args)
            self.refused(mcp.send, "Digital", "say", text="CQ")
        self.assertTrue(self.text()["squelch"])
        self.assertEqual(self.air(), [])


if __name__ == "__main__":
    unittest.main(verbosity=2)
