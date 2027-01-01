#!/usr/bin/env python3
"""FT8, FT4 and FT2 from the band of the pretend radio to the reader, with the real wsjt-codec. Run with:

    export OX62_DECODERS=FOLDER
    tests/run-here.sh --only "radio settings digital" BUILD-FOLDER -- src/digital/turns/whole_test.py [TEST...]

FOLDER is where tools/decoders/wsjt-codec.sh put it. Without it there is nothing to test.
"""

import base64
import json
import os
import struct
import subprocess
import sys
import time
import unittest
import wave

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.realpath(__file__)), "../../../tests/whole"))
from ox62 import Bus, until  # noqa: E402
from radio_test import OnTheRadio  # noqa: E402

CODEC = os.path.join(os.environ.get("OX62_DECODERS", "/usr/bin"), "wsjt-codec")
RATE = 48000


def message(mode, text, hz):
    """The sound of a message, from a program that has nothing to do with the one in Digital."""
    ask = json.dumps({"t": "render", "id": 1, "mode": mode, "text": text, "freq": hz, "rate": RATE}).encode()
    folder = os.environ["OX62_LOGS"]
    codec = subprocess.Popen([CODEC, "-w", "0", "-a", folder, "-t", folder], stdin=subprocess.PIPE,
                             stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)  # fmt: skip
    codec.stdin.write(b"WSJT" + struct.pack("<BBH", 0, 1, 12) + struct.pack("<BI", 2, len(ask)) + ask)
    codec.stdin.flush()
    sound = b""
    for line in codec.stdout:
        said = json.loads(line)
        if said["t"] == "pcm":
            sound += base64.b64decode(said["data"])
        if said["t"] in ("rendered", "rejected"):
            break
    codec.kill()
    codec.communicate()
    return np.frombuffer(sound, "<i2")


@unittest.skipUnless(os.path.exists(CODEC), f"there is no {CODEC}")
class Turns(OnTheRadio):
    def setUp(self):
        super().setUp()
        self.set({"me.call": "1Q0ABC", "me.grid": "IO91WM"})
        self.assertTrue(until(lambda: self.bus.there("Digital"), 10))
        self.screen = Bus(service="Display")
        self.addCleanup(self.screen.close)
        self.addCleanup(self.pretend.quiet)

    def file(self, sound, begins_s):
        path = os.path.join(os.environ["OX62_LOGS"], "message.wav")
        with wave.open(path, "wb") as f:
            f.setparams((1, 2, RATE, 0, "NONE", ""))
            f.writeframes(np.concatenate([np.zeros(int(begins_s * RATE), "<i2"), sound]).tobytes())
        return path

    def looks(self, turn):
        """At a turn, so far."""
        return [e for e in self.bus.look("Digital", "decoding") if e["turn_time"] == turn]

    def heard(self, mode, hz, sound, begins_s, turn_s, looks):
        self.screen.listen("Digital", "open", mode=mode, kind="")
        self.assertTrue(until(lambda: self.state()["borrowed"] and self.state()["hz"] == hz, 5), self.state()["hz"])
        self.pretend.quiet()
        file = self.file(sound, begins_s)
        # A computer with too much to do loses some of the sound, so there are three tries.
        for _ in range(3):
            turn = self.pretend.play(file=file, hz=hz, dbm=-90, slot_s=turn_s)["begins"]
            self.assertTrue(until(lambda t=turn: len(self.looks(t)) >= looks, 2.5 * turn_s + 10, 0.1), "no looks at it")
            if any(e["messages"] for e in self.looks(turn)):
                break
        found = self.looks(turn)
        print(mode, [(round(e["sound_s"], 1), round(e["took_s"], 2), e["messages"]) for e in found])
        self.assertEqual(sum(e["messages"] for e in found), 1)
        self.assertEqual({e["mode"] for e in found}, {mode})
        # One that began long ago is over, and nobody waits any more.
        time.sleep(0.2)
        self.assertEqual(self.bus.look("Digital", "state")["doing"], "listening")

    def test_ft8(self):
        self.heard("ft8", 14074000, message("FT8", "CQ 1Q9XYZ JO22", 1500), 0.5, 15, 3)

    def test_ft4(self):
        self.heard("ft4", 14080000, message("FT4", "CQ 1Q9XYZ JO22", 1500), 0.3, 7.5, 2)

    def test_ft2(self):
        slow = message("FT4", "CQ 1Q9XYZ JO22", 750)
        self.heard("ft2", 14084000, slow[::2], 0.15, 3.75, 2)


if __name__ == "__main__":
    unittest.main(verbosity=2)
