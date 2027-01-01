#!/usr/bin/env python3
"""The messages with the real Radio service, from the hand microphone to the air. Run with:

    tests/run-here.sh --only "radio settings sound" BUILD-FOLDER -- src/sound/whole_test.py [TEST...]
"""

import os
import sys
import time
import unittest
import wave

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.realpath(__file__)), "../../tests/whole"))
from ox62 import Refused, until  # noqa: E402
from radio_test import OnTheRadio  # noqa: E402


RATE = 24000  # a message's own. At less, samples fall between its own, and what is the same doesn't look it.


def samples(path, begin=0, end=None):
    with wave.open(path) as f:
        x = np.frombuffer(f.readframes(f.getnframes()), "<i2").astype(float)
        rate = f.getframerate()
    x = x[begin:end]
    return np.interp(np.arange(0, len(x) / rate, 1 / RATE), np.arange(len(x)) / rate, x)


def pieces_in(message, out, size=RATE // 5):
    """Whether each 0.2 s of a message is there, in the right order. A busy computer can put a little silence between
    them, so each is looked for from where the last one was until half a second later."""
    there, at = [], 0
    for i in range(0, len(message) - size, size):
        piece = message[i : i + size]
        if np.abs(piece).max() < 3000:
            continue
        room = out[at + i : at + i + size + RATE // 2 + (RATE * 3 // 2 if not there else 0)]
        alike = [0.0]
        if len(room) >= size:
            total = np.concatenate([[0], np.cumsum(room**2)])
            power = np.maximum(total[size:] - total[:-size], 1)
            alike = np.correlate(room, piece) / np.sqrt(power * np.dot(piece, piece))
        there.append(bool(np.max(alike) > 0.9))
        if there[-1]:
            at = max(0, at + int(np.argmax(alike)) - RATE // 100)
    return there


class Messages(OnTheRadio):
    def setUp(self):
        super().setUp()
        self.set({"me.call": "N0CALL", "me.ending": "", "morse.wpm": 40, "sound.beeps": False, "sound.recordings": 0})
        self.change("message_change", n=1, text="TEST {MY}", repeat=False, wait_s=3)
        self.addCleanup(self.quiet)

    def quiet(self):
        self.bus.send("Sound", "message_stop")
        self.change("message_change", n=1, repeat=False)

    def change(self, what, **args):
        return self.bus.change("Sound", what, args)

    def message(self):
        return self.bus.look("Sound", "state")["message"]

    def stretch(self):
        """When it began and ended on the air, in one go. If Radio writes too late to the chip because this computer is
        busy, the power is gone for a moment, and it counts as two."""
        sent = self.air()
        self.assertEqual({x["who"] for x in sent}, {"linux"})
        ends = [x["start"] + x["seconds"] for x in sent]
        for before, after in zip(ends, sent[1:]):
            self.assertLess(after["start"] - before, 0.2, "it was sent twice")
        return sent[0]["start"], ends[-1]

    def heard_on_air(self):
        sent = self.air()
        return samples(os.path.join(os.environ["OX62_LOGS"], "on-air.wav"), sent[0]["wav_from"], sent[-1]["wav_to"])

    def record(self, seconds):
        self.change("message_record", n=1)
        # The screen says "Talk now..." then.
        records = lambda: (self.bus.look("Sound", "state")["message"] or {}).get("state") == "recording"
        self.assertTrue(until(records, 3), "the microphone doesn't come in")
        self.pretend.press(what="speak", seconds=seconds)
        time.sleep(seconds + 0.5)
        self.change("message_record_stop", keep=True)
        self.assertTrue(until(lambda: self.chip()["voice_recorder"] == 0, 3), "the receiver didn't come back")
        self.assertEqual(self.air(), [], "recording a message was on the air")
        length, spoken = self.bus.look("Sound", "messages")[0]["seconds"], self.pretend.state()["spoken_s"]
        self.assertGreater(spoken, seconds / 2)
        # A tenth of a second of quiet stays at each end, where there was some.
        self.assertGreater(length, spoken, "some of what was said isn't in it")
        return length

    def test_voice_goes_out_whole(self):
        length = self.record(3)
        self.bus.send("Sound", "message_send", n=1)
        self.wait_on_air()
        self.assertTrue(until(lambda: self.message() is None, length + 3))
        self.wait_quiet(0.5)
        begin, end = self.stretch()
        self.assertLess(end - begin, length + 1)
        kept = samples(os.path.join(os.environ["OX62_ROOT"], "data/ox62/messages/1.wav"))
        there = pieces_in(kept, self.heard_on_air())
        self.assertTrue(there[0] and there[-1], f"its begin or its end is missing: {there}")
        self.assertGreater(np.mean(there), 0.85, f"parts of it are missing: {there}")

    def test_a_second_press_stops_it(self):
        self.record(3)
        self.bus.send("Sound", "message_send", n=1)
        self.wait_on_air()
        time.sleep(0.5)
        self.bus.send("Sound", "message_send", n=1)
        self.wait_quiet(0.5)
        self.assertIsNone(self.message())

    def test_a_crash_ends_it(self):
        self.record(3)
        self.bus.send("Sound", "message_send", n=1)
        self.wait_on_air()
        time.sleep(0.5)
        crashed = self.pretend.state()["now"]
        self.kill("Sound")
        self.assertFalse(self.on_air())
        time.sleep(1)
        self.assertLess(self.stretch()[1] - crashed, 1)

    def test_morse(self):
        """Each time it's keyed whole, until somebody tunes."""
        self.listen("mode", mode="cw")
        self.change("message_change", n=1, repeat=True)
        self.assertTrue(until(lambda: self.state()["mode"] == "cw" and self.state()["can_send"] is None))
        begin = self.pretend.state()["now"]
        self.bus.send("Sound", "message_send", n=1)
        self.assertTrue(until(lambda: (self.message() or {}).get("state") == "waiting", 15), "it isn't sent whole")
        dots = lambda: len(self.pretend.keying(since=begin))  # noqa: E731
        whole = sum(map(len, "- . ... - -. ----- -.-. .- .-.. .-..".split()))
        self.assertEqual(dots(), whole)
        self.assertTrue(until(lambda: self.message()["state"] == "sending", 5), "it doesn't repeat")
        self.assertTrue(until(lambda: self.message()["state"] == "waiting", 15))
        self.assertEqual(dots(), 2 * whole)
        self.tune(7030000)
        self.assertTrue(until(lambda: self.message() is None, 1), "it goes on after tuning")

    def test_beeps_stay_here(self):
        self.set({"sound.beeps": True})
        lease = self.start(why="digital", sound="linux")
        self.wait_on_air()
        for _ in range(10):
            self.bus.listen("Sound", "beep", kind="press")
            time.sleep(0.1)
        self.bus.send("Radio", "stop", id=lease)
        self.wait_quiet(0.5)
        self.assertLess(np.abs(self.heard_on_air()).max(), 30)
        before = len(self.air())
        self.bus.listen("Sound", "beep", kind="press")
        self.assertTrue(until(lambda: self.chip()["voice_recorder"] == 1, 2), "nobody hears it")
        time.sleep(0.5)
        self.assertEqual(len(self.air()), before)

    def test_rx_only(self):
        self.record(1)
        self.set({"transmit.rx_only": True})
        self.assertTrue(until(lambda: self.state()["can_send"]))
        try:  # Sound says no, or Radio does, a moment later
            self.bus.send("Sound", "message_send", n=1)
        except Refused:
            pass
        self.assertTrue(until(lambda: self.message() is None, 2))
        self.assertEqual(self.air(), [])


if __name__ == "__main__":
    unittest.main()
