#!/usr/bin/env python3
"""Display with the real services, used with its buttons and knobs. What each screen shows is tested with pretend
services in tests/display, so this is about whether both sides mean the same. Run with:

    tests/run-here.sh --pictures FOLDER BUILD-FOLDER -- tests/whole/display_test.py [TEST...]
"""

import datetime
import os
import pathlib
import socket
import time
import unittest
import zoneinfo

from ox62 import Bus, Failed, Pretend, until


class Person:
    """Somebody at the radio: tests/display/screen.py has what can be asked of the screen."""

    def __init__(self):
        self.screen = socket.socket(socket.AF_UNIX)
        path = str(pathlib.Path(os.environ["OX62_ROOT"], "run/ox62/screen"))
        if not until(lambda: self.screen.connect_ex(path) == 0, 30, 0.1):
            raise Failed("Display doesn't listen: it needs run-here.sh --pictures")
        self.screen.settimeout(30)
        self.answers = self.screen.makefile()

    def close(self):
        self.answers.close()
        self.screen.close()

    def ask(self, line):
        self.screen.sendall(line.encode() + b"\n")
        answer = self.answers.readline().strip()
        if not answer:
            raise Failed(f"Display ended at: {line}")
        return answer

    def do(self, line):
        if (answer := self.ask(line)) != "ok":
            raise Failed(f"{line}: {answer}")
        time.sleep(0.15)  # the services answer in between

    def press(self, *keys):
        for key in keys:
            self.do(f"press {key}")

    def hold(self, key):
        self.do(f"hold {key}")

    def turn(self, knob, clicks):
        self.do(f"turn {knob} {clicks}")

    def type(self, letters):
        self.do(f"type {letters}")

    def said(self):
        """What is said over the screen now. A wrong guess is answered with what it is."""
        return self.ask("says ?").partition('says "')[2].rpartition('"')[0]


def first_time(person, bus):
    """The first switch-on, which a new radio always begins with."""
    person.press("f4")
    person.type("n0call")
    person.press("f5")
    person.type("io91wm")
    until(lambda: bus.look("Settings", "settings")["me.call"] == "N0CALL", 5)
    person.press("f5", "f5")


class AtTheScreen(unittest.TestCase):
    def setUp(self):
        self.bus, self.pretend, self.person = Bus(), Pretend(), Person()
        for each in (self.bus, self.pretend, self.person):
            self.addCleanup(each.close)
        self.press, self.turn = self.person.press, self.person.turn
        if self.bus.look("Display", "state")["screen"] == "first_set_up":
            first_time(self.person, self.bus)
        self.press("gen")
        self.comes(lambda: self.shown()["screen"], "main")
        self.set({"transmit.rx_only": False, "display.waterfall": "2d"})
        self.bus.change("System", "clock_set", unix_ms=time.time() * 1000, round_trip_ms=0)
        self.bus.listen("Radio", "tune", hz=14_200_000, mode="usb")
        self.comes(lambda: self.radio("hz"), 14_200_000)
        self.assertEqual(self.pretend.breaches(), [])
        self.addCleanup(lambda: self.assertEqual(self.pretend.breaches(), []))

    def comes(self, what, wanted, limit_s=8):
        """It becomes this in time."""
        until(lambda: what() == wanted, limit_s)
        self.assertEqual(what(), wanted)

    def says(self, words):
        self.comes(self.person.said, words)

    def shown(self):
        return self.bus.look("Display", "state")

    def radio(self, what):
        return self.bus.look("Radio", "state")[what]

    def set(self, values):
        self.bus.change("Settings", "set", values)

    def settings(self):
        return self.bus.look("Settings", "settings")

    def app(self, name):
        """The outer ring stops at the first app, so this finds it from there."""
        self.press("gen", "app")
        self.turn("outer", -20)
        for _ in range(20):
            self.press("knob")
            if self.comes_to(name):
                return
            self.press("gen", "app")
            self.turn("outer", 1)
        self.fail(f"There is no {name}")

    def comes_to(self, app):
        return until(lambda: self.shown()["app"], 2) == app


class TheScreen(AtTheScreen):
    def test_the_first_switch_on(self):
        settings = self.settings()
        self.assertEqual((settings["me.call"], settings["me.grid"], settings["system.setup_done"]),
                         ("N0CALL", "IO91WM", True))

    def test_the_keys_and_knobs_reach_the_radio(self):
        step = self.radio("step_hz")
        self.turn("big", 1)
        self.comes(lambda: self.radio("hz"), 14_200_000 + step)
        self.turn("big", -1)
        self.comes(lambda: self.radio("hz"), 14_200_000)
        self.press("cw")
        self.comes(lambda: self.radio("mode"), "cw")
        self.press("ssb")
        self.comes(lambda: self.radio("mode"), "usb")
        self.press("band_down")
        self.comes(lambda: self.radio("hz") < 14_200_000, True)
        self.press("band_up")
        self.comes(lambda: self.radio("band"), "20m")
        self.person.hold("fst")
        self.comes(lambda: self.radio("locked"), True)
        self.turn("big", 1)
        self.says("Locked. Hold FST to unlock.")
        self.person.hold("fst")
        self.comes(lambda: self.radio("locked"), False)

    def test_a_memory(self):
        names = lambda: [one["name"] for one in self.bus.look("Settings", "memories")]
        for one in self.bus.look("Settings", "memories"):
            self.bus.change("Settings", "memory_delete", id=one["id"])
        self.press("f5")
        self.says("Saved to Memories.")
        self.assertEqual(names(), ["14.200 USB"])
        self.app("memories")
        self.press("f2", "f1")
        self.person.type(" club")
        self.press("f5", "f3")
        self.comes(names, ["14.200 USB club"])
        self.press("band_up", "f3")
        self.comes(lambda: self.radio("hz"), 14_200_000)
        self.press("f4")
        self.says("Delete 14.200 USB club? | 14.200 MHz USB. You can't bring it back.")
        self.press("f5")
        self.comes(names, [])

    def test_a_contact(self):
        before = self.bus.look("Logbook", "contacts", limit=1)["total"]
        self.app("logbook")
        self.set_page("contacts")
        self.press("f5", "f3")
        self.person.type("n0call/p")
        self.press("f5", "f2")
        self.says("Saved to Contacts.")
        contacts = self.bus.look("Logbook", "contacts", limit=1)
        self.assertEqual(contacts["total"], before + 1)
        newest = contacts["contacts"][0]
        self.assertEqual((newest["call"], newest["hz"], newest["band"]), ("N0CALL/P", 14_200_000, "20m"))

    def set_page(self, page):
        """List goes round the four pages of Logbook, and Settings remembers which one it is."""
        kept = lambda: (self.bus.look("Settings", "kept", name="display.logbook") or {}).get("page", "contacts")
        for _ in range(4):
            if kept() == page:
                return
            self.press("f1")
            time.sleep(0.5)
        self.assertEqual(kept(), page)

    def test_your_time_is_the_time_where_you_are(self):
        """What the services give is UTC, and only System knows where you are."""
        self.set({"clock.zone": "Asia/Tokyo"})
        self.addCleanup(self.set, {"clock.zone": "auto"})
        self.comes(lambda: self.bus.look("System", "clock")["zone"], "Asia/Tokyo")
        self.person.hold("gen")
        self.says("Screenshot saved in Logbook.")
        now = datetime.datetime.now(zoneinfo.ZoneInfo("Asia/Tokyo"))
        self.app("logbook")
        self.set_page("pictures")
        self.press("f4")
        until(lambda: "Delete" in self.person.said())
        # It may have been the minute before.
        times = [f"{when.day} {when:%b %H:%M}" for when in (now, now - datetime.timedelta(minutes=1))]
        self.assertIn(self.person.said(),
                      [f"Delete this picture? | Screenshot, {when}. You can't bring it back." for when in times])

    def test_a_recording(self):
        recordings = lambda: self.bus.look("Sound", "recordings")
        before = len(recordings())
        self.press("knob", "f2")
        self.comes(lambda: bool(self.bus.look("Sound", "state")["recording"]), True)
        time.sleep(1)
        self.press("f2")
        self.says("Recording saved in Logbook.")
        self.comes(lambda: len(recordings()), before + 1)
        self.assertEqual(recordings()[0]["hz"], 14_200_000)
        self.press("f3")
        self.assertTrue(self.comes_to("logbook"))
        self.press("f3")
        self.comes(lambda: bool(self.bus.look("Sound", "state")["playing"]), True)
        self.press("gen")
        self.comes(lambda: bool(self.bus.look("Sound", "state")["playing"]), False)

    def test_a_message_in_morse(self):
        first = len(self.pretend.air())
        self.press("cw", "msg")
        self.person.hold("f5")
        self.comes(lambda: self.shown()["screen"], "message")
        self.press("knob")
        for _ in range(12):
            self.press("erase")
        self.person.type("e t")
        self.press("f5", "f1", "f5")
        self.comes(lambda: {one["who"] for one in self.pretend.air(since=first)}, {"morse"})
        self.comes(lambda: self.radio("sending"), None)
        self.press("app", "f5")
        self.comes(lambda: self.settings()["transmit.rx_only"], True)
        sent = len(self.pretend.air())
        self.press("gen", "msg", "f5")
        self.says("RX only is on, so nothing can be sent.")
        self.assertEqual(len(self.pretend.air()), sent)


if __name__ == "__main__":
    unittest.main(verbosity=2)
