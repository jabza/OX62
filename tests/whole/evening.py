#!/usr/bin/env python3
"""A made-up evening in Digital modes, on the pretend radio: other stations that hear what we send and answer it, bad lines
to the radio chip, services that crash, a web page that loses its connection, and MCP looking on. At the end everything
that was on the air has to have been asked for, in its turn, where the screen said, and whole. It takes about 20 minutes,
so ctest leaves it out. Run with:

    tools/decoders/wsjt-codec.sh FOLDER
    export OX62_DECODERS=FOLDER
    tests/run-here.sh --logs LOGS --radio "--quiet-band" --only "radio settings sound stations digital" BUILD-FOLDER -- \\
        tests/whole/evening.py [TEST...]

The other stations read the sound that went on the air with a wsjt-codec of their own, and not what Digital says it sent.
"""

import base64
import json
import os
import signal
import struct
import subprocess
import sys
import tempfile
import threading
import time
import unittest
import wave

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.realpath(__file__)), "../../src/digital/text"))
from ox62 import Bus, Failed, Pretend, Refused, until
from radio_test import OnTheRadio
from whole_test import RATE, psk31, read_rtty, rtty

CODEC = os.path.join(os.environ.get("OX62_DECODERS", "/usr/bin"), "wsjt-codec")
ME = "1Q0ABC"  # in FT8 a callsign that begins with Q can't be sent
SENT_HZ = 1325
BAD_LINES = {"i2c_error_rate": 0.04, "lose_rate": 0.04, "break_rate": 0.04}
# How long a turn is, when a message begins in it, how long that is, and how much of the turn is read.
TURNS = {"ft8": (15, 0.5, 12.64, 14.4), "ft4": (7.5, 0.3, 5.04, 6.048), "wspr": (120, 1, 110.6, 114)}


class Codec:
    """Another wsjt-codec than the ones in Digital. Everything at 12,000 samples a second."""

    def __init__(self):
        folder = tempfile.mkdtemp()
        self.program = subprocess.Popen([CODEC, "-w", "0", "-a", folder, "-t", folder], stdin=subprocess.PIPE,
                                        stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                                        env={**os.environ, "OMP_STACKSIZE": "10M"})  # fmt: skip
        self.program.stdin.write(b"WSJT" + struct.pack("<BBH", 0, 1, 12))

    def close(self):
        self.program.kill()
        self.program.communicate()

    def write(self, kind, body):
        self.program.stdin.write(struct.pack("<BI", kind, len(body)) + body)
        self.program.stdin.flush()

    def tell(self, what, **more):
        self.write(2, json.dumps({"t": what, **more}).encode())

    def says(self, *last):
        for line in self.program.stdout:
            said = json.loads(line)
            yield said
            if said["t"] in last:
                return
        raise Failed("wsjt-codec is gone")

    def make(self, mode, text, hz):
        self.tell("render", id=1, mode=mode.upper(), text=text, freq=hz, rate=12000)
        said = list(self.says("rendered", "rejected"))
        assert said[-1]["t"] == "rendered", said[-1]
        return np.frombuffer(b"".join(base64.b64decode(s["data"]) for s in said if s["t"] == "pcm"), "<i2") / 32768

    def read(self, mode, turn):
        """What is in the sound of one turn: [(text, hz, how late, dB)]"""
        turn_s, _, _, wanted_s = TURNS[mode]
        where = {"rxfreq": 1500, "nfa": 1400, "nfb": 1600} if mode == "wspr" else {"rxfreq": 1325, "nfa": 200, "nfb": 3000}
        self.tell("configure", mode=mode.upper(), trperiod=turn_s, depth=3 if mode == "wspr" else 1, live_audio=False,
                  wspr_threads=2, mycall="", mygrid="", ntol=1000, **where)  # fmt: skip
        self.tell("discontinuity")
        self.tell("configure", utc="12:00:00")
        x = np.random.default_rng(1).normal(0, 0.01, int(wanted_s * 12000))
        x[: turn.size] += turn[: x.size]
        self.write(1, (np.clip(x, -1, 1) * 32767).astype("<i2").tobytes())
        if mode != "ft4":
            self.tell("flush")
        return [(" ".join(s["message"].split()), s.get("audio_freq", s["freq"]), s["dt"], s["snr"])
                for s in self.says("decode_finished") if s["t"] == "decode"]  # fmt: skip


def moved(sound, hz):
    """The same signal so much higher, at 12,000 samples a second."""
    spectrum = np.fft.fft(sound)
    spectrum[sound.size // 2 :] = 0
    return (2 * np.fft.ifft(spectrum) * np.exp(2j * np.pi * hz * np.arange(sound.size) / 12000)).real


class Station:
    """Somebody with an ordinary FT8 program, who hears what we really sent."""

    def __init__(self, call, mark_hz, level=1.0, grid="JO22", cq="CQ", answers_cq=False, even=True):
        self.call, self.mark_hz, self.level, self.grid = call, mark_hz, level, grid
        self.cq = f"{cq} {call} {grid}" if cq else None
        self.answers_cq, self.even = answers_cq, even
        self.says, self.told, self.done = None, 0, False

    def hears(self, text, db, turn_even):
        """A message of ours."""
        to, _, last = text.partition(" ")
        if to == "CQ" and self.answers_cq and not self.done and not self.says:
            self.even = not turn_even
            return self.say(f"{ME} {self.call} {self.grid}")
        if to != self.call or last.split()[0] != ME:
            return None
        last = last.split()[-1]
        report = f"{max(-30, min(30, round(db))):+03d}"
        if last == "73":
            self.done, self.says = True, None
        elif last in ("RR73", "RRR"):
            self.done = True
            self.say(f"{ME} {self.call} 73", times=1)
        elif last.startswith("R"):
            self.say(f"{ME} {self.call} RR73")
        elif last[0] in "+-":
            self.say(f"{ME} {self.call} R{report}")
        else:
            self.say(f"{ME} {self.call} {report}")
        return None

    def say(self, text, times=6):
        if text != self.says:
            self.says, self.told = text, times

    def next(self, even):
        """What they send in a turn."""
        if even != self.even:
            return None
        if self.says and self.told:
            self.told -= 1
            return self.says
        self.says = None
        return None if self.done else self.cq


class World:
    """The other stations on the band, and a notebook of all that was on the air."""

    def __init__(self):
        self.pretend, self.bus, self.codec = Pretend(), Bus(), Codec()
        self.stations, self.traffic = [], []
        self.mode, self.dial = None, 0
        self.sent, self.seen, self.says = [], 0, {}
        self.played = 0
        self.wrong = []
        self.going = True
        answers = []
        for _ in range(20):  # the time of day at which the pretend radio's own clock was 0
            asked = time.time()
            now = self.pretend.state()["now"]
            answers.append((time.time() - asked, (asked + time.time()) / 2 - now))
        self.wall = min(answers)[1]
        self.thread = threading.Thread(target=self.run, daemon=True)
        self.thread.start()

    def close(self):
        self.going = False
        self.thread.join(5)
        self.codec.close()

    def on(self, mode, dial, *stations):
        self.stations, self.mode, self.dial = list(stations), mode, dial

    def run(self):
        while self.going:
            try:
                self.look()
            except Exception as e:  # noqa: BLE001  the test has to hear of it, whatever it is
                self.wrong.append(f"{type(e).__name__}: {e}")
            time.sleep(0.03)

    def look(self):
        for entry in self.pretend.air(since=self.seen):
            number = self.seen
            if number not in self.says or self.says[number].get("sending") is None:
                try:
                    self.says[number] = self.bus.look("Digital", "state")
                except (Failed, Refused):
                    self.says.setdefault(number, {"sending": None})
            if entry["going"]:
                break
            try:
                self.note(entry, self.says[number])
            finally:
                self.seen += 1
        if self.mode and TURNS[self.mode][0] < 100:
            self.play()

    def note(self, entry, state):
        """One that is over: reads it, and lets the others hear it."""
        sent = {**entry, "begins": self.wall + entry["start"], "state": state, "mode": state.get("mode"), "read": []}
        with wave.open(os.path.join(os.environ["OX62_LOGS"], "on-air.wav")) as f:
            f.setpos(entry["wav_from"] or 0)
            x = np.frombuffer(f.readframes((entry["wav_to"] or 0) - (entry["wav_from"] or 0)), "<i2") / 32768
        sent["sound"] = x
        loud = np.flatnonzero(np.abs(x) > 0.03)
        sent["first"], sent["last"] = (loud[0] / RATE, loud[-1] / RATE) if loud.size else (0, 0)
        if sent["mode"] in TURNS and loud.size:
            turn_s = TURNS[sent["mode"]][0]
            sent["turn"] = (sent["begins"] + sent["first"]) // turn_s * turn_s
            quarter = x[: x.size // 4 * 4].reshape(-1, 4).mean(axis=1)
            at = round((sent["begins"] - sent["turn"]) * 12000)
            whole = np.concatenate([np.zeros(max(0, at)), quarter[max(0, -at) :]])
            if sent["mode"] == "wspr":
                whole = moved(whole, 1500 - SENT_HZ)
            sent["read"] = self.codec.read(sent["mode"], whole)
            even = round(sent["turn"] / turn_s) % 2 == 0
            for text, hz, _, db in sent["read"]:
                # As far away as they are, they don't hear us at 41 dB.
                for s in self.stations:
                    s.hears(text, db - 50, even)
                if sent["mode"] == "wspr":
                    hz -= 1500 - SENT_HZ
                sent["hz_read"] = entry["hz"] + hz
        self.sent.append(sent)

    def play(self):
        """Everybody who sends in the next turn, as one sound, shortly before it begins."""
        turn_s, starts_s, length_s, _ = TURNS[self.mode]
        now = time.time()
        turn = (now // turn_s + 1) * turn_s
        # Not before ours is over, as the answer to it has to be read first.
        if self.played == turn or turn - now > turn_s - starts_s - length_s - 0.7:
            return
        self.played = turn
        even = round(turn / turn_s) % 2 == 0
        sounds = [(s, text) for s in self.stations if (text := s.next(even))]
        x = np.zeros(int((starts_s + length_s + 0.1) * 12000))
        for s, text in sounds:
            one = self.codec.make(self.mode, text, s.mark_hz)
            at = int(starts_s * 12000)
            x[at : at + one.size] += s.level * one
        self.pretend.quiet()
        if not sounds:
            return
        path = os.path.join(os.environ["OX62_LOGS"], "turn.wav")
        write(path, x / np.abs(x).max(), 12000)
        played = self.pretend.play(file=path, hz=self.dial, dbm=-85, slot_s=turn_s)
        if abs(played["begins"] - turn) > 0.01:
            self.wrong.append(f"the others came {played['begins'] - turn:.1f} s late")


def write(path, sound, rate):
    with wave.open(path, "wb") as f:
        f.setparams((1, 2, rate, 0, "NONE", None))
        f.writeframes((sound * 0.9 * 32767).astype("<i2").tobytes())


class Mcp:
    """MCP, which looks at everything and tries what it may not do."""

    LOOKS = ("state", "rows", "exchange", "stations", "messages", "text", "contact", "wording", "spots", "pictures",
             "aircraft", "decoding", "warnings", "chart", "time_station")  # fmt: skip

    def __init__(self):
        self.bus, self.looker = Bus(service="Mcp"), Bus()
        self.looks, self.refusals, self.wrong = 0, 0, []
        self.going = True
        self.thread = threading.Thread(target=self.run, daemon=True)
        self.thread.start()

    def close(self):
        self.going = False
        self.thread.join(5)
        self.bus.close()
        self.looker.close()

    def by_a_person(self):
        return self.looker.look("Digital", "state")["by"] == "person"

    def run(self):
        tries = (
            ("listen", "Digital", "open", {"mode": "ft8"}), ("listen", "Digital", "tune", {"hz": 7074000}),
            ("listen", "Digital", "band", {"by": 1}), ("listen", "Digital", "mark", {"hz": 700}),
            ("listen", "Digital", "clear_spot", {}), ("listen", "Digital", "squelch", {"on": False}),
            ("listen", "Radio", "borrow", {"why": "mcp"}), ("listen", "Radio", "tune", {"hz": 7074000}),
            ("change", "Digital", "touched", {}), ("change", "Digital", "talk_to", {"call": "Q9XYZ"}),
            ("send", "Digital", "stop", {}), ("send", "Digital", "call_cq", {}), ("send", "Digital", "auto", {"on": True}),
            ("send", "Digital", "answer", {"id": 1}), ("send", "Digital", "say", {"text": "TEST", "user": "ox62-display"}),
            ("send", "Digital", "beacon", {"every": 2}), ("send", "Digital", "picture", {"words": "cq"}),
            ("send", "Digital", "watts", {"watts": 8}), ("send", "Radio", "start", {"why": "digital", "sound": "linux"}),
        )  # fmt: skip
        turn = 0
        while self.going:
            try:
                for what in self.LOOKS:
                    self.bus.look("Digital", what)
                self.looks += 1
                if self.by_a_person():
                    door, service, what, args = tries[turn % len(tries)]
                    turn += 1
                    try:
                        self.bus.call(service, door, what, args)
                        if self.by_a_person() and not (service == "Radio" and what == "tune"):
                            self.wrong.append(f"{door} {service} {what}")
                    except Refused:
                        self.refusals += 1
            except Failed:
                pass  # one of them has just crashed
            time.sleep(0.7)


@unittest.skipUnless(os.path.exists(CODEC), f"there is no {CODEC}")
class Evening(OnTheRadio):
    @classmethod
    def setUpClass(cls):
        cls.world, cls.mcp = World(), Mcp()
        cls.asked = 0  # how many transmissions the tests could say why
        cls.addClassCleanup(cls.world.close)
        cls.addClassCleanup(cls.mcp.close)

    @classmethod
    def tearDownClass(cls):
        """Nothing was on the air that no test knew of."""
        time.sleep(1)
        air = cls.world.pretend.air()
        print(f"{len(air)} transmissions, {sum(a['seconds'] for a in air):.0f} s on the air. "
              f"MCP looked {cls.mcp.looks} times and was refused {cls.mcp.refusals} times.")  # fmt: skip
        if len(air) != cls.asked:
            raise AssertionError(f"{len(air)} transmissions, and {cls.asked} that somebody asked for")

    def setUp(self):
        super().setUp()
        self.world.on(None, 0)
        self.pretend.quiet()
        self.pretend.faults(**BAD_LINES)
        self.addCleanup(lambda: self.pretend.faults(i2c_error_rate=0, lose_rate=0, break_rate=0))
        self.set({"me.call": ME, "me.grid": "IO91WM", "me.name": "Sam", "transmit.digital_max_watts": 5})
        self.assertTrue(until(lambda: self.bus.there("Digital"), 10))
        self.screen = Bus(service="Display")
        self.addCleanup(self.screen.close)
        self.assertTrue(until(lambda: self.digital()["by"] in (None, "mcp"), 5))
        self.assertTrue(until(lambda: self.world.seen == len(self.pretend.air()), 10))
        self.before = len(self.world.sent)

    def tearDown(self):
        super().tearDown()
        self.assertEqual(self.world.wrong, [])
        self.assertEqual(self.mcp.wrong, [], "MCP was let in")

    # ---- shorthand

    def digital(self):
        return self.bus.look("Digital", "state")

    def open(self, mode, hz, kind="", bus=None, *stations):
        bus = bus or self.screen
        bus.listen("Digital", "open", mode=mode, kind=kind)
        bus.listen("Digital", "tune", hz=hz)
        self.assertTrue(until(lambda: self.state()["hz"] == hz and self.state()["mode"] == "usb-d", 5))
        self.assertTrue(until(lambda: self.digital()["can_send"] is None, 8), self.digital()["can_send"])

    def row(self, text, limit_s=35):
        """The newest row that begins like that."""
        def find():  # fmt: skip
            return [r for r in self.bus.look("Digital", "rows") if r["text"].startswith(text)]

        self.assertTrue(until(find, limit_s, 0.1), f"{text} wasn't read: {self.world.wrong}")
        return find()[-1]

    def saved(self):
        return [c["call"] for c in self.bus.look("Logbook", "contacts")["contacts"]]

    def sent(self, so_many=0):
        """All that this test sent and that is over, each looked at once. Radio says that it's over before it is written down."""
        self.assertTrue(until(lambda: self.world.seen == len(self.pretend.air()) >= self.before + so_many, 10))
        return self.world.sent[self.before :]

    def texts(self, so_many=0):
        return [" ".join(t for t, *_ in s["read"]) for s in self.sent(so_many)]

    def check(self, whole, cut=0):
        """So many were whole, and so many ended early. Every one was where the screen said, and in its turn."""
        all_of_them = self.sent(whole + cut)
        for s in all_of_them:
            state = s["state"]
            self.assertEqual(s["who"], "linux")
            self.assertLessEqual(s["watts"], 5.01)
            self.assertEqual(s["hz"], round(state["hz"] + state["mark_hz"] - SENT_HZ), "not where the screen said")
            self.assertLess(np.abs(s["sound"]).max(), 0.86)
        lengths = []
        for s in all_of_them:
            turn_s, starts_s, length_s, _ = TURNS[s["mode"]]
            began = s["begins"] + s["first"] - s["turn"] - starts_s
            length = s["last"] - s["first"]
            full = abs(length - length_s) < 0.06
            print(f"  {time.strftime('%H:%M:%S', time.gmtime(s['turn']))} {s['mode']} {s['hz']} Hz, {1000 * began:+.0f} ms, "
                  f"{length:.2f} s, {s['watts']:.1f} W: {s['read'] and s['read'][0][0] or 'cut'}")  # fmt: skip
            self.assertAlmostEqual(began, 0, delta=0.15)
            if full:
                self.assertEqual(len(s["read"]), 1, "nobody could read it")
                self.assertEqual(s["read"][0][0], s["state"]["sending"]["text"].strip(), "not what the screen said")
                self.assertAlmostEqual(s["hz_read"], s["state"]["hz"] + s["state"]["mark_hz"], delta=3)
            lengths.append(full)
        self.assertEqual((lengths.count(True), lengths.count(False)), (whole, cut), self.texts())
        type(self).asked += len(all_of_them)

    def nothing_for(self, seconds):
        before = len(self.pretend.air())
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            self.assertEqual(len(self.pretend.air()), before, "something went out that nobody asked for")
            time.sleep(0.1)

    def over(self, seconds):
        """The contact is at its end. Nobody asks for the last message again, so it isn't sent again."""
        self.wait_quiet(15)
        self.nothing_for(seconds)
        self.assertIsNone(self.bus.look("Digital", "exchange"))

    def quiet_since(self, began, limit_s):
        """Off the air, so long after the pretend radio's clock said `began`."""
        self.wait_quiet(limit_s + 1)
        last = self.air()[-1]
        took = last["start"] + last["seconds"] - began
        print(f"  off the air after {1000 * took:.0f} ms")
        self.assertLess(took, limit_s)

    def crash(self, service):
        began = self.pretend.state()["now"]
        self.kill(service)
        return began

    # ---- the evening

    def test_1_answer(self):
        """A press on somebody's CQ, and the contact goes to its end by itself and is saved once."""
        them = Station("1Q9XYZ", 900, even=True)
        talk = [Station("1Q3AAA", 600, 0.5, cq=None), Station("1Q4BBB", 2100, 0.4, cq="CQ TEST", even=False),
                Station("1Q2CCC", 1700, 0.3, even=False)]  # fmt: skip
        talk[0].says, talk[0].told = "1Q5DDD 1Q3AAA -12", 99
        self.open("ft8", 14074000)
        self.world.on("ft8", 14074000, them, *talk)
        row = self.row("CQ 1Q9XYZ")
        self.assertEqual((row["call"], row["is"]), ("1Q9XYZ", "cq"))
        self.nothing_for(1)
        self.screen.send("Digital", "answer", id=row["id"])
        self.assertTrue(until(lambda: them.done, 130, 0.1), self.texts())
        self.assertTrue(until(lambda: self.saved() == ["1Q9XYZ"], 5), self.saved())
        self.over(31)
        texts = self.texts()
        self.assertEqual([texts[0], texts[-1]], ["1Q9XYZ 1Q0ABC IO91", "1Q9XYZ 1Q0ABC 73"])
        self.assertEqual([t.split()[2][0] for t in texts], ["I", "R", "7"], "each once, as each was heard")
        self.check(whole=3)

    def test_2_call_cq(self):
        """Two answer at once. The stronger one is worked, Settings crashes meanwhile, and then it stops."""
        strong = Station("1Q6EEE", 1900, 1.0, cq=None, answers_cq=True)
        weak = Station("1Q7FFF", 700, 0.3, cq=None, answers_cq=True)
        self.open("ft8", 14074000)
        self.world.on("ft8", 14074000, weak, strong)
        self.screen.send("Digital", "call_cq")
        self.assertTrue(until(lambda: strong.says, 40, 0.1), "nobody heard the CQ")
        self.crash("Settings")
        self.assertTrue(until(lambda: strong.done, 100, 0.1), self.texts())
        self.assertTrue(until(lambda: "1Q6EEE" in self.saved(), 15), self.saved())
        self.over(31)
        texts = self.texts()
        self.assertEqual(texts[0], "CQ 1Q0ABC IO91")
        self.assertEqual([t.split()[0] for t in texts[1:]], ["1Q6EEE"] * 2)
        self.assertEqual(texts[-1], "1Q6EEE 1Q0ABC RR73")
        self.check(whole=3)

    def test_3_auto(self):
        """Callers first, then CQs from whoever is new. The web page takes control meanwhile, and may only stop it."""
        caller = Station("1Q7FFF", 700, 0.4, cq=None)
        caller.say(f"{ME} 1Q7FFF JO22", 99)
        cq = Station("1Q5DDD", 2300, 1.0)
        known = Station("1Q9XYZ", 1100, 0.8)
        contest = Station("1Q4BBB", 1600, 0.8, cq="CQ TEST")
        self.open("ft8", 14074000)
        self.world.on("ft8", 14074000, caller, cq, known, contest)
        self.row(f"{ME} 1Q7FFF")
        self.nothing_for(3)
        self.screen.send("Digital", "auto", on=True)
        self.assertTrue(self.digital()["auto"])
        self.assertTrue(until(lambda: caller.done, 100, 0.1), self.texts())
        web = self.web_page()
        self.assertIn("Somebody else", self.refused(web.send, "Digital", "call_cq", user="ox62-web", name="Phone"))
        self.assertTrue(until(lambda: cq.done, 130, 0.1), self.texts())
        self.assertTrue(until(lambda: {"1Q5DDD", "1Q7FFF"} <= set(self.saved()), 5), self.saved())
        self.assertTrue(until(lambda: not self.on_air(), 15))
        self.nothing_for(31)  # the one that was worked before, and the contest
        self.assertEqual(self.digital()["auto"], True)
        web.send("Digital", "stop")
        self.assertEqual(self.digital()["auto"], False)
        web.close()
        texts = self.texts()
        self.assertEqual([t.split()[0] for t in texts], ["1Q7FFF"] * 2 + ["1Q5DDD"] * 3)
        self.check(whole=5)
        self.assertEqual(sorted(self.saved()), ["1Q5DDD", "1Q6EEE", "1Q7FFF", "1Q9XYZ"], "each once")

    def web_page(self):
        self.screen.change("Settings", "set", {"web.transmit": "home"})
        web = Bus(service="Web")
        self.addCleanup(web.close)
        web.listen("Radio", "take_control", name="Phone", hold_ms=900)
        web.holds = True

        def hold():
            try:
                while web.holds:
                    web.listen("Radio", "hold_control", hold_ms=900)
                    time.sleep(0.2)
            except (Refused, Failed, OSError):
                pass

        threading.Thread(target=hold, daemon=True).start()
        self.assertTrue(until(lambda: self.state()["control"]["name"] == "Phone", 3))
        return web

    def test_4_the_web_page_in_ft4(self):
        """It works somebody in FT4, calls again, and loses its connection in the middle of that."""
        them = Station("1Q8GGG", 1200, cq=None, answers_cq=True)
        web = self.web_page()
        page = {"user": "ox62-web", "name": "Phone"}
        self.open("ft4", 14080000, bus=web)
        self.world.on("ft4", 14080000, them)
        web.send("Digital", "call_cq", **page)
        self.assertTrue(until(lambda: them.done, 90, 0.1), self.texts())
        self.over(16)
        self.assertIn("1Q8GGG", self.saved())
        web.send("Digital", "call_cq", **page)
        self.wait_on_air(17)
        self.assertEqual(self.state()["sending"]["name"], "Phone")
        self.assertTrue(until(lambda: (self.digital()["sending"] or {}).get("name") == "Phone", 1))
        time.sleep(1.5)
        began = self.pretend.state()["now"]
        web.holds = False
        self.quiet_since(began, 1.3)
        self.assertEqual(self.state()["control"]["who"], "radio")
        self.nothing_for(16)
        self.refused(web.send, "Digital", "call_cq", **page)
        self.assertEqual(self.texts()[0], "CQ 1Q0ABC IO91")
        self.check(whole=3, cut=1)

    def test_5_rx_only_in_the_middle(self):
        self.open("ft4", 14080000)
        self.screen.send("Digital", "call_cq")
        self.wait_on_air(9)
        time.sleep(1.5)
        began = self.pretend.state()["now"]
        self.set({"transmit.rx_only": True})
        self.quiet_since(began, 0.5)
        self.pretend.forbid(why="RX only is on")
        self.assertIn("RX only", self.refused(self.screen.send, "Digital", "call_cq"))
        self.nothing_for(16)
        self.pretend.forbid()
        self.set({"transmit.rx_only": False})
        self.assertTrue(until(lambda: self.digital()["can_send"] is None, 8))
        self.nothing_for(16)
        self.check(whole=0, cut=1)

    def test_6_crashes(self):
        """Whatever crashes while it sends: off the air, back again, and nothing goes out until somebody presses."""
        for service, limit_s in (("Digital", 0.4), ("Radio", 1.5), ("Sound", None)):
            with self.subTest(service):
                self.open("ft4", 14080000)
                self.screen.send("Digital", "call_cq")
                self.wait_on_air(9)
                self.assertTrue(until(lambda: self.digital()["sending"], 1))
                time.sleep(1)
                began = self.crash(service)
                if limit_s is None:  # it has nothing to do with this, so the CQ goes on
                    self.wait_quiet(6)
                    self.screen.send("Digital", "stop")
                else:
                    self.quiet_since(began, limit_s)
                    self.nothing_for(10)
                    self.assertTrue(until(self.answering, 10))
        self.check(whole=1, cut=2)

    def test_7_js8(self):
        """First we are the other station, so that there is something to play back: each message on the air is read again."""
        self.set({"me.call": "1Q9XYZ", "me.grid": "JO22"})
        self.open("js8", 14078000, "fast")
        cq = self.js8(lambda: self.screen.send("Digital", "call_cq"), 1)
        self.set({"me.call": ME, "me.grid": "IO91WM"})
        self.js8_hears(cq, "1Q9XYZ", "CQ CQ CQ JO22")
        answer = self.js8(lambda: self.screen.send("Digital", "message", which="snr", to="1Q9XYZ"), None)
        self.set({"me.call": "1Q9XYZ", "me.grid": "JO22"})
        self.js8_hears(answer, ME, "1Q9XYZ SNR ")

    def js8(self, press, parts):
        """Presses, and gives what was on the air: [(how far into its turn, its sound)]"""
        before = len(self.sent())
        press()
        self.wait_on_air(12)
        wanted = until(lambda: (self.digital()["sending"] or {}).get("parts"), 2)
        self.assertTrue(until(lambda: len(self.pretend.air()) - self.before >= before + wanted, 10 * wanted + 5))
        self.wait_quiet(12)
        self.assertTrue(until(lambda: self.digital()["doing"] in ("listening", "reading"), 3))
        sent = self.sent()[before:]
        self.assertEqual(len(sent), parts or wanted)
        turns = []
        for s in sent:
            turn = (s["begins"] + s["first"]) // 10 * 10
            began = s["begins"] + s["first"] - turn
            print(f"  js8 {s['hz']} Hz, {began:.2f} s into the turn, {s['last'] - s['first']:.2f} s: {s['state']['sending']['text']}")
            self.assertEqual(s["hz"], 14078000 + round(s["state"]["mark_hz"]) - SENT_HZ)
            self.assertAlmostEqual(began, 0.2, delta=0.15)
            self.assertAlmostEqual(s["last"] - s["first"], 7.9, delta=0.06)
            turns.append((turn, s["begins"] - turn, s["sound"]))
        self.assertEqual([t - turns[0][0] for t, *_ in turns], [10 * i for i in range(len(turns))], "one in each turn")
        type(self).asked += len(sent)
        return [(at, x) for _, at, x in turns]

    def js8_hears(self, sent, call, text):
        x = np.zeros(10 * RATE * len(sent))
        for i, (at, sound) in enumerate(sent):
            begin = 10 * RATE * i + round(at * RATE)  # silence that began before the turn is left out
            sound, begin = sound[max(0, -begin) :], max(0, begin)
            end = min(begin + sound.size, x.size)
            x[begin:end] += sound[: end - begin]
        self.open("js8", 14078000, "fast")
        path = os.path.join(os.environ["OX62_LOGS"], "js8.wav")
        write(path, x, RATE)
        self.pretend.play(file=path, hz=14078000, dbm=-90, slot_s=10)

        def found():
            return [m for m in self.bus.look("Digital", "messages")
                    if m["call"] == call and text in m["text"] and not m["yours"] and m["complete"]]  # fmt: skip

        self.assertTrue(until(found, 20 + 10 * len(sent), 0.2), self.bus.look("Digital", "messages"))
        self.assertEqual([s["call"] for s in self.bus.look("Digital", "stations")], [call])

    def on_page(self, text, yours=False):
        lines = self.bus.look("Digital", "text")["lines"]
        return text in "|".join(line["text"] for line in lines if line["yours"] == yours)

    def typed(self, mode, kind, heard, said, reads):
        """Somebody calls CQ in running text, and we answer."""
        here = 14066000
        self.open(mode, here, kind)
        self.screen.listen("Digital", "mark", hz=1500)
        time.sleep(1)
        path = os.path.join(os.environ["OX62_LOGS"], f"{mode}.wav")
        write(path, heard, RATE)
        self.pretend.play(file=path, hz=here, dbm=-75)
        cq = "CQ CQ de Q9XYZ" if mode != "rtty" else "CQ CQ DE Q9XYZ"
        self.assertTrue(until(lambda: self.on_page(cq), 30, 0.1), self.bus.look("Digital", "text"))
        self.assertTrue(until(lambda: self.bus.look("Digital", "contact")["call"] == "Q9XYZ", 15, 0.1),
                        (self.bus.look("Digital", "text"), self.bus.look("Digital", "contact")))  # fmt: skip
        time.sleep(heard.size / RATE / 4)
        self.screen.send("Digital", "message", which="answer")
        self.wait_on_air(4)
        mark = self.digital()["mark_hz"]
        self.assertAlmostEqual(mark, 1500, delta=12)
        self.wait_quiet(60)
        self.assertTrue(until(lambda: self.digital()["doing"] in ("listening", "reading"), 3))
        last = self.sent(1)[-1]
        self.assertEqual(last["hz"], here + round(last["state"]["mark_hz"]) - SENT_HZ)
        text = reads(last["sound"])
        print(f"  {mode} {last['hz']} Hz, {last['seconds']:.1f} s: {text.strip()}")
        self.assertIn(said, text)
        self.assertEqual(len(self.sent()), 1)
        type(self).asked += 1

    def test_8_running_text(self):
        self.typed("rtty", "ham", rtty("\r\nCQ CQ DE Q9XYZ Q9XYZ Q9XYZ PSE K\r\n"), f"Q9XYZ Q9XYZ DE {ME} {ME} {ME} KN",
                   lambda x: read_rtty(x, SENT_HZ))  # fmt: skip

    def test_8_running_text_in_psk(self):
        self.typed("psk31", "", psk31("CQ CQ de Q9XYZ Q9XYZ Q9XYZ pse k\n", 1500), f"Q9XYZ Q9XYZ de {ME} {ME} {ME} kn",
                   read_psk31)  # fmt: skip

    def test_9_a_picture(self):
        """Robot 36: the code for it at the beginning, 240 lines, and its whole length."""
        self.open("sstv", 14230000)
        self.screen.send("Digital", "picture", words="cq", kind="Robot 36")
        self.wait_on_air(5)
        self.wait_quiet(45)
        (sent,) = self.sent(1)
        self.assertEqual(sent["hz"], 14230000)
        x = sent["sound"][round(sent["first"] * RATE) : round(sent["last"] * RATE)]
        length = x.size / RATE
        print(f"  sstv {sent['hz']} Hz, {length:.2f} s")
        bits = [pitch(x[round((0.64 + 0.03 * i + 0.005) * RATE) :][: round(0.02 * RATE)]) < 1200 for i in range(8)]
        self.assertEqual(sum(bit << i for i, bit in enumerate(bits[:7])), 8, bits)
        self.assertAlmostEqual(length, 0.91 + 36, delta=0.15)
        type(self).asked += 1

    def test_A_wspr(self):
        """The beacon sends in the turn after the press and once more at most, and a change of band ends it."""
        self.open("wspr", 14095600)
        self.screen.send("Digital", "watts", watts=0.2)
        self.assertLess(time.time() % 120, 119, "just before a turn")
        self.screen.send("Digital", "beacon", every=10)
        due = self.bus.look("Digital", "spots")["next_time"]
        self.assertEqual(due, (time.time() // 120 + 1) * 120)
        self.wait_on_air(125)
        self.assertAlmostEqual(time.time(), due + 1, delta=1)
        self.wait_quiet(115)
        self.assertTrue(until(lambda: self.bus.look("Digital", "spots")["next_time"] > due + 200, 3))
        self.assertEqual(self.texts(1), [f"{ME} IO91 23"])
        self.check(whole=1)
        self.assertLess(self.sent()[0]["watts"], 0.3)
        self.screen.listen("Digital", "band", by=1)
        self.assertTrue(until(lambda: self.digital()["doing"] in ("listening", "reading"), 3))
        self.assertEqual(self.bus.look("Digital", "spots")["send_every"], 0)


def pitch(x):
    n = 1 << 16
    return np.argmax(np.abs(np.fft.rfft(x * np.hanning(x.size), n))) * RATE / n


def read_psk31(x):
    """What a plain reader writes: each letter ends with two turns of the phase."""
    from whole_test import PSK

    letters = {bits: letter for letter, bits in PSK.items()}
    letters.update({"10111111": "k", "1111": "n", "1011": "a", "10111101": "1"})
    n = RATE * 4 // 125
    down = x * np.exp(-2j * np.pi * SENT_HZ * np.arange(x.size) / RATE)
    smooth = np.convolve(down, np.ones(n // 2) / (n // 2), "same")
    begin = max(range(0, n, n // 32), key=lambda b: np.abs(smooth[b::n]).sum())
    points = smooth[begin::n]
    bits = "".join("1" if (a * np.conj(b)).real > 0 else "0" for a, b in zip(points, points[1:]))
    return "".join(letters.get(word, "?") for word in bits.replace("00", " 00 ").split("00") for word in [word.strip(" 0")] if word)


if __name__ == "__main__":
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(1))
    unittest.main(verbosity=2)
