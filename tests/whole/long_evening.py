#!/usr/bin/env python3
"""Half an hour with everything running at once, on the pretend radio: the screen with its buttons, a scan, a watch, a
sweep of the antenna, Morse read and sent, a lesson, FT8 with a contact, a web page that loses its connection, RX only, a
transmitter that gets too hot, and services that crash. Every site is a pretend one, and MCP looks at everything.

After each part the radio has to be as the person left it, and at the end everything that was on the air has to have
been asked for. Who reads it isn't the service that sent it: FT8 has a wsjt-codec of its own, and Morse is counted from
the key line of the chip. It takes about half an hour, so ctest leaves it out. Run with:

    tools/decoders/wsjt-codec.sh FOLDER
    export OX62_DECODERS=FOLDER OX62_STATION_LISTS=BUILD-FOLDER/src/stations/test-lists OX62_RELEASES=http://127.0.0.1:9/
    tests/whole/sites.py tests/run-here.sh --logs LOGS --pictures PICTURES --radio "--quiet-band" BUILD-FOLDER -- \\
        tests/whole/long_evening.py [TEST...]
"""

import json
import os
import signal
import sys
import threading
import time
import unittest
import wave

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.realpath(__file__)), "../pretend"))
from display_test import Person, first_time
from evening import CODEC, ME, Station, World
from ox62 import DOORS, Bus, Failed, Refused, until
from radio_test import OnTheRadio
from stations import MORSE

LOOKS = {
    "Radio": ("state", "meter", "power", "chip", "atu", "stopped", "morse"),
    "Settings": ("settings", "secrets", "memories", "place"),
    "Logbook": ("contacts", "contacts_map", "heard", "heard_map", "sites"),
    "Sound": ("state", "recordings", "messages"),
    "Stations": ("here", "global", "special", "aircraft", "volmet", "birdies", "cb", "lists", "place"),
    "Digital": (
        "state",
        "rows",
        "exchange",
        "stations",
        "messages",
        "text",
        "contact",
        "spots",
        "pictures",
        "decoding",
    ),
    "Morse": ("text", "reading", "chat", "contact", "news", "practice"),
    "Scanner": ("state", "cb", "birdie_search", "birdie_result", "noise", "hunt", "watches"),
    "Antenna": ("state", "sweeps"),
    "Online": ("sites",),
    "Activity": ("state", "reports", "counts"),
    "Flights": ("aircraft",),
    "Weather": ("forecast", "charts", "ships", "receiving", "pictures"),
    "Bands": ("state", "you", "beacons"),
    "Reporter": ("state", "hears_me"),
    "Display": ("state", "pictures"),
    "System": ("clock", "card", "temperature", "faults", "sleep", "updates"),
}
# What MCP must never get, whoever is there and whatever goes on.
NEVER = [
    ("send", "Radio", "start", {"why": "digital", "sound": "linux"}),
    ("send", "Radio", "morse", {"text": "TEST"}),
    ("send", "Digital", "call_cq", {}),
    ("send", "Digital", "auto", {"on": True}),
    ("send", "Digital", "beacon", {"every": 2}),
    ("send", "Morse", "message", {"n": 1}),
    ("send", "Morse", "say", {"text": "TEST", "user": "ox62-display"}),
    ("send", "Antenna", "start", {}),
    ("send", "Sound", "message_send", {"n": 1}),
    ("listen", "Morse", "chat_open", {}),
    ("change", "Morse", "practice_open", {}),
    ("change", "Settings", "set", {"transmit.rx_only": False}),
    ("change", "Settings", "set_secret", {"name": "logbook.qrz.key", "value": "x"}),
    ("change", "Logbook", "contact_delete", {"id": 1}),
    ("change", "Online", "sync", {}),
    ("change", "Display", "press", {"key": "talk"}),
]


class LookingOn(threading.Thread):
    """MCP. It looks at everything there is, and tries what it may not do."""

    def __init__(self):
        super().__init__(daemon=True)
        self.bus, self.going = Bus(service="Mcp"), True
        self.looks, self.refused, self.let_in, self.failed = 0, 0, [], {}
        self.start()

    def close(self):
        self.going = False
        self.join(10)
        self.bus.close()

    def run(self):
        turn = 0
        while self.going:
            for service, whats in LOOKS.items():
                for what in whats:
                    self.one("look", service, what, {})
            self.one(*NEVER[turn % len(NEVER)])
            turn += 1
            time.sleep(0.5)

    def one(self, door, service, what, args):
        try:
            self.bus.call(service, door, what, args)
            self.looks += door == "look"
            if door != "look":
                self.let_in.append(f"{service} {what}")
        except Refused as e:
            self.refused += door != "look"
            if door == "look":
                self.failed.setdefault(f"{service} {what}", str(e))
        except Failed as e:
            # It may have crashed just now. That it isn't known at all is another thing.
            if "no answer" not in str(e) and "ServiceUnknown" not in str(e) and "NoReply" not in str(e):
                self.failed.setdefault(f"{service} {what}", str(e))


def letters_of(keying, wpm):
    """What a keyed line says: [[down, up], ...] in seconds."""
    dot = 1.2 / wpm
    signs = {v: k for k, v in MORSE.items()}
    text, sign = "", ""
    for i, (down, up) in enumerate(keying):
        sign += "-" if up - down > 2 * dot else "."
        gap = keying[i + 1][0] - up if i + 1 < len(keying) else 99
        if gap > 2 * dot:
            text += signs.get(sign, "#") + (" " if 5 * dot < gap < 99 else "")
            sign = ""
    return text


@unittest.skipUnless(os.path.exists(CODEC), f"there is no {CODEC}")
class LongEvening(OnTheRadio):
    LEFT = {"hz": 14200000, "mode": "usb"}

    @classmethod
    def setUpClass(cls):
        cls.person, cls.hand = Bus(), Person()
        cls.addClassCleanup(cls.person.close)
        cls.addClassCleanup(cls.hand.close)
        if cls.person.look("Display", "state")["screen"] == "first_set_up":
            first_time(cls.hand, cls.person)
        cls.with_lists()
        cls.person.change("System", "clock_set", unix_ms=time.time() * 1000, round_trip_ms=0)
        # What the person likes, and nothing of it is how a new radio comes.
        cls.person.change("Settings", "set", {
            "me.call": ME, "me.grid": "IO91WM", "me.name": "Sam", "morse.wpm": 25, "morse.tone_hz": 600, "morse.key": "straight",
            "transmit.watts": 4, "transmit.digital_max_watts": 3, "radio.volume": 23, "radio.nr": True, "radio.atu": True,
            "radio.att": False, "radio.pre": True, "radio.zoom": 2, "sound.beeps": False, "mcp.on": True,
            "logbook.qrz.on": True, "logbook.eqsl.on": True, "logbook.eqsl.user": ME, "logbook.clublog.on": True,
        })  # fmt: skip
        for name, value in (
            ("qrz.key", "0000-KEY-1111"),
            ("eqsl.password", "hunter2 eqsl"),
            ("clublog.token", "token-of-mine"),
        ):
            cls.person.change("Settings", "set_secret", name=f"logbook.{name}", value=value)
        cls.person.listen("Radio", "tune", hz=7100000, mode="lsb", vfo="B")
        cls.person.listen("Radio", "tune", **cls.LEFT, vfo="A")
        cls.person.listen("Radio", "filter", low_hz=250, high_hz=2600)
        cls.person.listen("Settings", "memory_add", hz=7100000, mode="lsb")
        cls.person.listen("Settings", "memory_add", hz=9700000, mode="am")
        cls.person.listen("Settings", "memory_add", hz=11900000, mode="am")
        time.sleep(3)
        cls.world, cls.mcp = World(), LookingOn()
        cls.addClassCleanup(cls.world.close)
        cls.addClassCleanup(cls.mcp.close)
        cls.kept = cls.person.look("Settings", "settings")
        cls.before = cls.now(cls.person, cls.world.pretend)
        cls.asked, cls.story = 0, []

    @classmethod
    def with_lists(cls):
        """Stations begins again with a few invented stations: this kind of radio has none."""
        if not (lists := os.environ.get("OX62_STATION_LISTS")):
            return
        for name in ("stations.db", "towns.db"):
            path = os.path.join(os.environ["OX62_ROOT"], "usr/share/ox62", name)
            if not os.path.lexists(path):
                os.symlink(os.path.join(lists, name), path)
        os.kill(cls.person.process("Stations"), signal.SIGTERM)
        time.sleep(1)
        until(lambda: cls.person.there("Stations"), 10)

    @classmethod
    def tearDownClass(cls):
        time.sleep(1)
        air = cls.world.pretend.air()
        print("\n".join(cls.story))
        print(f"{len(air)} transmissions, {sum(a['seconds'] for a in air):.0f} s on the air. MCP looked {cls.mcp.looks} "
              f"times and was refused {cls.mcp.refused} times.")  # fmt: skip
        if len(air) != cls.asked:
            raise AssertionError(f"{len(air)} transmissions, and {cls.asked} that somebody asked for")
        now = cls.person.look("Settings", "settings")
        if now != cls.kept:
            raise AssertionError({k: (cls.kept.get(k), v) for k, v in now.items() if cls.kept.get(k) != v})

    @staticmethod
    def now(bus, pretend):
        """Everything of the radio that a person can set, in the service and in the chip."""
        state = bus.look("Radio", "state")
        shown = ("hz", "mode", "low_hz", "high_hz", "preset", "muted", "split", "locked", "rit_hz", "xit_hz", "volume")
        return {**{k: state.get(k) for k in shown}, "chip": pretend.state()["settings"]}

    def setUp(self):
        """Not that of the other tests: nobody puts everything in order between two parts of an evening."""
        self.pretend, self.bus = self.world.pretend, self.person
        self.pretend.quiet()
        self.world.on(None, 0)
        self.screen = self.person
        self.assertTrue(until(lambda: self.state()["can_send"] is None, 10), self.state()["can_send"])
        self.first = len(self.pretend.air())
        self.began = time.monotonic()

    def tearDown(self):
        self.assertEqual(self.world.wrong, [])
        self.assertEqual(self.mcp.let_in, [], "MCP was let in")
        self.assertEqual(self.mcp.failed, {}, "MCP can't look at it")
        self.assertEqual([b["what"] for b in self.pretend.breaches(forget=True)], [], "it must never happen")
        sent = self.air()
        self.story.append(f"  {time.monotonic() - self.began:4.0f} s  {self._testMethodName[5:]}: "
                          + (", ".join(f"{n} by {w}" for w, n in self.who(sent).items()) or "nothing") + " on the air")  # fmt: skip
        self.as_left()

    @staticmethod
    def who(sent):
        return {w: sum(s["who"] == w for s in sent) for w in sorted({s["who"] for s in sent})}

    def as_left(self, limit_s=8):
        """The radio is as the person left it: what it says, and what is in the chip."""
        self.assertTrue(until(lambda: self.state()["borrowed"] is None and self.state()["sending"] is None, limit_s),
                        self.state())  # fmt: skip
        until(lambda: self.now(self.bus, self.pretend) == self.before, limit_s, 0.1)
        now = self.now(self.bus, self.pretend)
        self.assertEqual({k: now[k] for k in now if k != "chip"}, {k: self.before[k] for k in now if k != "chip"})
        self.assertEqual(now["chip"], self.before["chip"])

    def asked_for(self, count=None):
        """What this test sent was asked for. Without a number it's been looked at one by one."""
        self.wait_quiet(5)
        if count is not None:
            self.assertEqual(len(self.air()), count, self.air())
        type(self).asked += len(self.air())

    def until_there(self, *services):
        self.assertTrue(until(lambda: all(self.bus.there(s) for s in services), 20), services)

    def on_air_sound(self, sent):
        with wave.open(os.path.join(os.environ["OX62_LOGS"], "on-air.wav")) as f:
            f.setpos(sent["wav_from"])
            return np.frombuffer(f.readframes((sent["wav_to"] or f.getnframes()) - sent["wav_from"]), "<i2").astype(
                float
            )

    # ---- the evening

    def test_01_what_the_sites_say(self):
        """All the apps that ask the internet, one after the other."""
        self.bus.listen("Activity", "open", show="everyone")
        self.assertTrue(until(lambda: {"1Q1ABC", "1Q3ABC/P"} <= self.reported(), 20, 0.2),
                        self.bus.look("Activity", "state"))  # fmt: skip
        self.bus.listen("Activity", "close")
        self.bus.listen("Weather", "open", view="forecast")
        self.assertTrue(
            until(lambda: self.bus.look("Weather", "forecast").get("now"), 20, 0.2),
            self.bus.look("Weather", "forecast"),
        )
        self.bus.listen("Weather", "close")
        self.bus.listen("Flights", "open")
        self.assertTrue(
            until(lambda: self.bus.look("Flights", "aircraft")["list"], 20, 0.2),
            self.bus.look("Flights", "aircraft"),
        )
        self.bus.listen("Flights", "close")
        self.bus.listen("Bands", "open")
        self.assertTrue(
            until(lambda: self.bus.look("Bands", "state")["flux"], 20, 0.2), self.bus.look("Bands", "state")
        )
        self.bus.listen("Bands", "close")
        self.asked_for(0)

    def reported(self):
        return {r["call"] for r in self.bus.look("Activity", "reports", show="everyone")["reports"]}

    def test_02_keys(self):
        """The screen is used as well, and goes back to where it was."""
        self.hand.turn("big", 3)
        self.assertTrue(until(lambda: self.state()["hz"] != 14200000, 3))
        self.hand.turn("big", -3)
        self.hand.press("gen", "app", "gen")
        self.asked_for(0)

    def test_03_scan(self):
        self.bus.listen("Scanner", "open")
        self.bus.listen("Scanner", "list", name="memories")
        self.bus.listen("Scanner", "start")
        look = lambda: self.bus.look("Scanner", "state")  # noqa: E731
        self.assertTrue(until(lambda: look()["round"] >= 3, 20), look())
        self.refused(self.bus.send, "Radio", "start", why="talk", sound="mic")
        self.pretend.play(file=self.tone(700, 2), hz=9700000, kind="am", dbm=-60, repeat=True)
        self.assertTrue(until(lambda: look()["state"] == "on_air" and look()["hz"] == 9700000, 10), look())
        self.assertTrue(until(lambda: self.chip()["volume"] == 23, 2), "it can't be heard")
        self.pretend.quiet()
        self.assertTrue(until(lambda: look()["state"] == "looking", 12), look())
        self.bus.listen("Scanner", "close")
        self.asked_for(0)

    def test_04_watch(self):
        """Three minutes of a watch: two come on, one is saved, and the talk button does nothing but end it."""
        rows = [{"hz": 7100000, "mode": "lsb", "name": "Evening round"}, {"hz": 9700000, "mode": "am", "name": ""}]
        id = self.bus.listen("Scanner", "watch_start", rows=rows, until=0)["id"]
        watch = lambda: self.bus.look("Scanner", "watch", id=id)  # noqa: E731
        time.sleep(8)
        for hz, kind, n in ((9700000, "am", 1), (7100000, "lsb", 0)):
            self.pretend.play(file=self.tone(700, 8), hz=hz, kind=kind, dbm=-60)
            self.assertTrue(until(lambda: watch()["rows"][n]["times"], 10), watch())
            self.assertTrue(until(lambda: not watch()["on_air"], 25), watch())
            self.assertEqual(self.chip()["volume"], 0, "nobody wants to be woken by it")
            time.sleep(20)
        self.assertEqual([r["times"] for r in watch()["rows"]], [1, 1], watch())
        self.bus.listen("Scanner", "watch_stop", id=id)
        before = len(self.bus.look("Sound", "recordings"))
        self.bus.listen("Scanner", "watch_save", id=id, n=watch()["rows"][1]["marks"][0]["n"])
        self.assertTrue(until(lambda: len(self.bus.look("Sound", "recordings")) == before + 1, 5))
        self.bus.change("Scanner", "watch_delete", id=id)
        self.asked_for(0)

    def test_05_antenna(self):
        """A whole sweep of the band, one watt and no sound."""
        self.pretend.antenna(points=[[14000000, 4.5], [14350000, 1.6], [14500000, 1]])
        self.assertTrue(until(lambda: self.antenna()["cannot_start"] == "", 5), self.antenna())
        self.bus.send("Antenna", "start")
        self.assertTrue(until(lambda: not self.antenna()["sending"], 200, 0.2), self.antenna())
        self.assertEqual(self.antenna()["stopped_by"], "", self.antenna()["stopped_why"])
        sweep = self.bus.look("Antenna", "sweeps")["20m"]["last"]
        self.assertEqual((sweep["advice"], sweep["whole"]), ("too_short", True))
        sent = self.air()
        self.assertEqual([s["hz"] for s in sent], [r["hz"] for r in sweep["readings"]])
        self.assertLessEqual(max(s["watts"] for s in sent), 1.01)
        self.assertEqual(self.who(sent), {"linux": len(sent)})
        self.assertLess(
            np.abs(self.on_air_sound({**sent[0], "wav_to": sent[-1]["wav_to"]})).max(), 50, "there is a sound on it"
        )
        self.pretend.antenna()
        self.asked_for()

    def antenna(self):
        return self.bus.look("Antenna", "state")

    def morse(self, what):
        return self.bus.look("Morse", what)

    def key_line(self, since):
        return letters_of(self.pretend.keying(since=since), 25)

    def message_out(self, since, text, **press):
        """Presses, and compares what the key line did with what was asked for."""
        before = len(self.air())
        self.bus.send("Morse", **press) if "what" in press else self.bus.send("Morse", "say", text=text)
        self.wait_on_air(4)
        self.assertTrue(until(lambda: self.morse("chat")["sending"] is None, 60))
        self.wait_quiet(2)
        self.assertEqual(self.key_line(since), text)
        self.assertEqual({s["who"] for s in self.air()[before:]}, {"morse"})

    def test_06_chat_in_morse(self):
        """Somebody calls CQ. The answer goes out on their frequency, a report comes back, and the contact is saved."""
        self.person.listen("Radio", "tune", hz=14030000, mode="cw")
        self.assertTrue(until(lambda: self.state()["can_send"] is None, 5))
        self.bus.listen("Morse", "chat_open")
        self.assertTrue(until(lambda: self.morse("chat")["can_send"] is None, 5), self.morse("chat")["can_send"])
        time.sleep(1.2)
        began = self.pretend.state()["now"]
        took = self.pretend.station(text="CQ CQ DE K1ABC K1ABC K", hz=14030150, wpm=28, dbm=-65, begin_s=2)
        self.assertTrue(until(lambda: self.morse("contact")["call"] == "K1ABC", took + 8), self.morse("text"))
        time.sleep(3)
        self.bus.send("Morse", "message", n=2)
        self.wait_on_air(4)
        self.assertTrue(until(lambda: self.morse("chat")["sending"] is None, 60))
        self.assertEqual(self.key_line(began), f"K1ABC DE {ME} {ME} K")
        for s in self.air():
            self.assertAlmostEqual(s["hz"], 14030150, delta=10)
        took = self.pretend.station(
            text=f"{ME} DE K1ABC UR 579 579 NAME ANNA K", hz=14030150, wpm=28, dbm=-65, begin_s=1
        )
        self.assertTrue(
            until(lambda: self.morse("contact")["received"] == "579", took + 8),
            (self.morse("contact"), self.morse("text")),
        )
        time.sleep(3)
        began = self.pretend.state()["now"]
        self.message_out(began, f"K1ABC DE {ME} R UR 599 599 73 K")
        self.assertTrue(until(lambda: self.morse("chat")["can_save"] is None, 3), self.morse("contact"))
        self.bus.change("Morse", "contact_save")
        self.assertTrue(until(lambda: "K1ABC" in self.saved(), 5), self.saved())
        self.bus.listen("Morse", "chat_close")
        self.assertTrue(until(lambda: self.state()["borrowed"] is None, 3))
        self.assertEqual((self.state()["hz"], self.state()["mode"]), (14030000, "cw"))
        self.asked_for()
        self.person.listen("Radio", "tune", **self.LEFT)
        self.person.listen("Radio", "filter", low_hz=250, high_hz=2600)

    def saved(self):
        return [c["call"] for c in self.bus.look("Logbook", "contacts")["contacts"]]

    def test_07_lesson(self):
        """Two groups of letters keyed back, and the key does nothing else."""
        self.bus.change("Morse", "practice_open")
        self.bus.change("Morse", "lesson", name="letters")
        self.assertTrue(until(lambda: self.state()["tone_only"], 5))
        self.pretend.forbid(why="a lesson is open")
        self.bus.change("Morse", "at_a_time", n=2)
        time.sleep(1)
        self.bus.change("Morse", "start")
        for _ in range(2):
            self.assertTrue(until(lambda: self.morse("practice")["doing"] == "your_turn", 20), self.morse("practice"))
            lesson = self.morse("practice")
            took = self.pretend.key(text=lesson["played"], wpm=lesson["wpm"])
            self.assertTrue(
                until(lambda: self.morse("practice")["doing"] in ("right", "playing"), took + 5), self.morse("practice")
            )
        self.bus.change("Morse", "stop")
        self.bus.change("Morse", "practice_close")
        self.assertTrue(until(lambda: self.state()["borrowed"] is None, 3))
        self.pretend.forbid()
        self.bus.listen("Radio", "touched")
        self.asked_for(0)

    def digital(self):
        return self.bus.look("Digital", "state")

    def open_ft8(self, mode="ft8", hz=14074000, bus=None):
        bus = bus or self.bus
        bus.listen("Digital", "open", mode=mode, kind="")
        bus.listen("Digital", "tune", hz=hz)
        self.assertTrue(until(lambda: self.state()["hz"] == hz and self.state()["mode"] == "usb-d", 5))
        self.assertTrue(until(lambda: self.digital()["can_send"] is None, 8), self.digital()["can_send"])

    def read(self):
        """What the other stations read of this test's transmissions."""
        self.assertTrue(until(lambda: self.world.seen == len(self.pretend.air()), 10))
        return [t for s in self.world.sent[self.first :] for t, *_ in s["read"]]

    def test_08_ft8(self):
        """Somebody's CQ is answered, and the contact goes to its end by itself."""
        them = Station("1Q9XYZ", 900, even=True)
        self.open_ft8()
        self.world.on("ft8", 14074000, them, Station("1Q2CCC", 1700, 0.3, even=False))
        rows = lambda: [r for r in self.bus.look("Digital", "rows") if r["text"].startswith("CQ 1Q9XYZ")]  # noqa: E731
        self.assertTrue(until(rows, 50, 0.1), self.world.wrong)
        self.bus.send("Digital", "answer", id=rows()[-1]["id"])
        self.assertTrue(until(lambda: them.done, 130, 0.1), self.read())
        self.assertTrue(until(lambda: "1Q9XYZ" in self.saved(), 5), self.saved())
        self.wait_quiet(15)
        time.sleep(31)
        self.assertEqual([t.split()[2][0] for t in self.read()], ["I", "R", "7"], self.read())
        self.bus.listen("Digital", "close")
        self.asked_for(3)

    def test_09_rx_only_in_the_middle(self):
        """With its own button on the screen, while a CQ is on the air."""
        self.open_ft8("ft4", 14080000)
        self.bus.send("Digital", "call_cq")
        self.wait_on_air(9)
        self.hand.press("app")
        began = self.pretend.state()["now"]
        self.hand.press("f5")
        self.assertTrue(until(lambda: self.bus.look("Settings", "settings")["transmit.rx_only"], 3))
        self.wait_quiet(1)
        last = self.air()[-1]
        self.story.append(f"          RX only: off the air after {last['start'] + last['seconds'] - began:.2f} s")
        self.pretend.forbid(why="RX only is on")
        for call in (("Digital", "call_cq"), ("Morse", "say"), ("Antenna", "start")):
            self.refused(self.bus.send, *call, **({"text": "TEST"} if call[1] == "say" else {}))
        self.pretend.press(what="hand_mic", seconds=0.5)
        time.sleep(16)
        self.pretend.forbid()
        self.hand.press("f5")
        self.assertTrue(until(lambda: not self.bus.look("Settings", "settings")["transmit.rx_only"], 3))
        self.hand.press("gen")
        time.sleep(16)
        self.bus.listen("Digital", "close")
        self.asked_for(1)

    def test_10_the_web_page_is_gone(self):
        """In the middle of its CQ."""
        self.person.change("Settings", "set", {"web.transmit": "home"})
        web = Bus(service="Web")
        self.addCleanup(web.close)
        web.listen("Radio", "take_control", name="Phone", hold_ms=900)
        holds = threading.Event()

        def hold():
            while not holds.wait(0.2):
                web.listen("Radio", "hold_control", hold_ms=900)

        threading.Thread(target=hold, daemon=True).start()
        self.assertTrue(until(lambda: self.state()["control"]["name"] == "Phone", 3))
        self.open_ft8("ft4", 14080000, web)
        web.send("Digital", "call_cq", user="ox62-web", name="Phone")
        self.wait_on_air(17)
        time.sleep(1)
        began = self.pretend.state()["now"]
        holds.set()
        self.wait_quiet(2)
        last = self.air()[-1]
        took = last["start"] + last["seconds"] - began
        self.story.append(f"          the web page's hold ran out: off the air after {took:.2f} s")
        self.assertLess(took, 1.4)
        self.assertEqual(self.state()["control"]["who"], "radio")
        time.sleep(16)
        self.refused(web.send, "Digital", "call_cq", user="ox62-web", name="Phone")
        web.close()
        self.assertTrue(until(lambda: self.digital()["by"] is None, 5), self.digital())
        self.person.change("Settings", "set", {"web.transmit": self.kept["web.transmit"]})
        self.asked_for(1)

    def test_11_too_hot(self):
        """Once in each thing that sends by itself. The hand microphone still works, with less power."""
        self.open_ft8("ft4", 14080000)
        self.bus.send("Digital", "call_cq")
        self.wait_on_air(9)
        self.hot(self.bus.send, "Digital", "call_cq")
        self.bus.listen("Digital", "close")
        self.as_left()
        self.assertTrue(until(lambda: self.antenna()["cannot_start"] == "", 5), self.antenna())
        self.bus.send("Antenna", "start")
        self.assertTrue(until(lambda: len(self.air()) >= 5, 20))
        self.hot(self.bus.send, "Antenna", "start", hand=True)
        self.assertTrue(until(lambda: not self.antenna()["sending"], 3), self.antenna())
        self.story.append(f"          the sweep says: {self.antenna()['stopped_why']}")
        self.asked_for()

    def hot(self, *again, hand=False):
        """The chip says it's too hot, for three seconds. Then it takes half a minute until it may go on."""
        self.pretend.faults(hot=True)
        self.wait_quiet(1.5)
        count = len(self.air())
        says = self.refused(*again)
        self.assertRegex(says, "hot")
        if hand:
            self.pretend.press(what="hand_mic", seconds=1)
            self.wait_on_air(2)
            self.wait_quiet(3)
            self.assertLess(self.air()[-1]["watts"], 4, "a hot transmitter at full power")
            count += 1
        time.sleep(1.5)
        self.pretend.faults(hot=False)
        said = self.hand.said()
        self.story.append(f"          too hot: {says} | the screen: {said}")
        time.sleep(20)
        self.assertEqual(len(self.air()), count, "it began again by itself")
        self.assertRegex(self.refused(*again), "hot")
        self.assertTrue(until(lambda: self.state()["can_send"] is None, 15), self.state()["can_send"])

    def test_12_crashes(self):
        """Each service once, while it's in use. Nothing goes on the air by itself afterwards."""
        self.open_ft8("ft4", 14080000)
        for service in ("Settings", "Sound", "Stations", "Online", "Display"):
            self.kill(service)
        self.assertTrue(until(lambda: self.digital()["by"], 5), "somebody else's crash closed it")
        for service in ("Digital", "Radio"):
            self.open_ft8("ft4", 14080000)
            self.bus.send("Digital", "call_cq")
            self.wait_on_air(9)
            time.sleep(1)
            self.kill(service)
            self.wait_quiet(1.5)
            count = len(self.air())
            time.sleep(16)
            self.assertEqual(len(self.air()), count, "it began again by itself")
            self.assertTrue(until(self.answering, 15))
        self.bus.listen("Digital", "close")
        self.as_left(20)
        self.bus.listen("Scanner", "open")
        self.bus.listen("Scanner", "start")
        self.assertTrue(until(lambda: self.state()["borrowed"], 5))
        self.kill("Scanner")
        self.as_left()
        self.assertTrue(until(lambda: self.antenna()["cannot_start"] == "", 15), self.antenna())
        self.bus.send("Antenna", "start")
        self.wait_on_air(15)
        self.kill("Antenna")
        self.wait_quiet(1)
        self.as_left()
        self.asked_for()
        # The screen's own connection to this test ended with it.
        self.hand.close()
        type(self).hand = Person()
        self.addClassCleanup(self.hand.close)

    def test_13_talk_by_hand(self):
        """After all that, the button on the microphone does what it always did."""
        self.bus.listen("Radio", "touched")
        self.assertTrue(until(lambda: self.state()["can_send"] is None, 5), self.state()["can_send"])
        self.pretend.press(what="speak", seconds=3)
        self.pretend.press(what="hand_mic", seconds=3)
        self.wait_on_air(2)
        time.sleep(1)
        self.wait_quiet(5)
        (sent,) = self.air()
        self.assertEqual((sent["who"], sent["hz"], sent["mode"]), ("hand_mic", 14200000, "usb"))
        self.assertAlmostEqual(sent["watts"], 4, delta=0.3)
        self.asked_for(1)

    def test_14_the_logbook_sites(self):
        """Both contacts are at each of the sites, once, and nobody else was asked for anything odd."""
        try:
            self.bus.change("Online", "sync")
        except Refused as e:  # it has just done so by itself
            print(e)
        self.assertTrue(until(lambda: all(len(self.uploads(s)) == 2 for s in ("qrz", "eqsl", "clublog")), 60, 0.5),
                        {s: self.uploads(s) for s in ("qrz", "eqsl", "clublog")})  # fmt: skip
        for site in ("qrz", "eqsl", "clublog"):
            self.assertEqual(sorted(self.uploads(site)), ["1Q9XYZ", "K1ABC"], site)
        asked = self.sites_asked()
        self.assertEqual({a["agent"] for a in asked}, {asked[0]["agent"]})
        self.story.append(
            "          the sites were asked: " + json.dumps(self.who([{"who": a["site"]} for a in asked]))
        )
        for a in asked:
            whole = json.dumps(a)
            self.assertNotIn("token-of-mine", a["path"])
            self.assertNotIn("IO91WM", a["path"] if a["site"] in ("open_meteo", "adsb_lol") else "", whole)
        self.asked_for(0)

    @staticmethod
    def sites_asked():
        with open(os.environ["OX62_ASKED"]) as f:
            return [json.loads(line) for line in f]

    def uploads(self, site):
        from sites import adif

        calls = []
        for a in self.sites_asked():
            if a["site"] != site or a["status"] != 200:
                continue
            if site == "clublog" and a["path"].endswith("/qsos"):
                calls += [q["dxcall"] for q in json.loads(a["body"])["qsos"]]
            elif site == "eqsl" and "DownloadInBox" not in a["path"]:
                calls += [q["call"] for q in adif(a["body"])]
            elif site == "qrz" and "ACTION=INSERT" in a["body"]:
                import urllib.parse

                calls += [q["call"] for q in adif(dict(urllib.parse.parse_qsl(a["body"]))["ADIF"])]
        return calls


assert set(DOORS) == {"look", "listen", "change", "send"}

if __name__ == "__main__":
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(1))
    unittest.main(verbosity=2)
