#!/usr/bin/env python3
"""Pictures of what appears around the apps: around_pictures.py DISPLAY PARTS FOLDER [THEME]..."""

import pathlib
import sys

import screen as s
from around_world import MESSAGES, TOWNS
from pretend import ox62

# What pictures_test.py compares: the first two in every theme, the rain where it has colours of its own.
KEPT = ("keyboard", "number-pad", "rain", "message-morse", "code", "battery")


def take(program, pictures, theme, only=None):
    """All of them, or only those whose names are in `only`."""

    def picture(name):
        if only is None or name in only:
            screen.do(f"picture {name}-{theme}")

    def code(**args):
        web = ox62.Bus(screen.bus)
        web.call("Display", "change", "code", args)
        web.close()
        screen.rest()

    settings = {"display.theme": theme, "display.last_app": "settings", "transmit.rx_only": True}
    with s.Screen(program, pictures, settings) as screen:
        system, radio = screen.services["System"], screen.services["Radio"]
        screen.lines(330)
        screen.tell("Radio", "state", mode="usb-d")  # no app yet for what's here
        screen.hold("app")
        picture("message-over-the-main-screen")
        screen.passes(5000)
        screen.tell("Radio", "state", mode="usb")

        for down in (True, False):  # F-INP
            screen.tell("Radio", "mic_key", {"key": "f_inp", "down": down})
        screen.type("7.074")
        picture("number-pad")
        screen.keyboard(True)
        picture("number-pad-real-keyboard")
        screen.keyboard(False)
        screen.press("escape", "app")
        system.tell("updates", {"ready": {"version": "1.1", "what": "", "bytes": 1}, "restart": None})
        screen.rest()
        picture("apps")
        screen.press("f1")
        picture("apps-2")

        screen.press("gen")
        screen.tell("Radio", "state", mode="cw", hz=14_030_000)
        screen.tell("Sound", "messages", MESSAGES)
        screen.press("msg")
        picture("messages")
        screen.passes(4000)
        screen.press("f2")
        screen.type("n0ca")
        picture("their-callsign")
        screen.press("f1")
        screen.hold("f2")
        picture("message-morse")
        screen.press("knob")
        picture("keyboard-morse")
        screen.press("escape")
        screen.turn("outer", 1)
        screen.press("knob")
        picture("keyboard")
        screen.keyboard(True)
        picture("keyboard-real-keyboard")
        screen.keyboard(False)
        screen.press("gen", "gen")
        screen.tell("Radio", "state", mode="usb", hz=14_200_000)
        screen.press("msg")
        screen.hold("f1")
        picture("message-voice")
        screen.tell("Sound", "state", message={"n": 1, "state": "recording", "left_s": 41, "level_db": -20})
        picture("message-recording")
        screen.press("gen")
        screen.tell("Sound", "state", message=None)

        code(kind="web", code="482916", name="Phone", seconds=120)
        screen.passes(36_000)
        picture("code")
        screen.press("f1")
        code(kind="ssh", code="h7Km-p3Wt-x9Rd", name="ox62@192.168.1.50", seconds=300)
        picture("ssh")
        screen.press("f1")
        screen.tell("Radio", "power", percent=1, switching_off_in_s=24)
        picture("battery")
        screen.tell("Radio", "power", switching_off_in_s=None, plugged_in=True)
        screen.tell("Radio", "chip", answering=False, gone=True)
        picture("chip")
        screen.press("gen")
        screen.tell("Radio", "chip", answering=True, gone=False)
        screen.tell("System", "sleep", {"off_at": 1, "last_minute": True})
        screen.passes(10_000)
        screen.lines(330)
        picture("sleep-timer")
        screen.tell("System", "sleep", {"off_at": None, "last_minute": False})
        radio.tell("power", {**radio.looks["power"], "percent": 80, "plugged_in": False})
        screen.rest()
        # From above the screen to somewhere on it.
        screen.passes(300_000)
        for _ in range(60):
            screen.passes(70)
        picture("rain")


def asking(program, pictures, theme):
    """With the parts' program, as these belong to Settings."""
    with s.Screen(program, pictures, {"display.theme": theme}) as screen:
        screen.services["Stations"].looks["find_town"] = TOWNS
        screen.type("t")
        screen.type("lon")
        screen.passes(1000)
        screen.do(f"picture town-{theme}")
        screen.keyboard(True)
        screen.do(f"picture town-real-keyboard-{theme}")
        screen.keyboard(False)
        screen.press("escape")
        screen.type("p")
        screen.type("correct horse")
        screen.do(f"picture password-{theme}")
        screen.press("escape")
        screen.type("a")
        screen.do(f"picture address-{theme}")


def main():
    program, parts, folder = sys.argv[1], sys.argv[2], pathlib.Path(sys.argv[3])
    folder.mkdir(parents=True, exist_ok=True)
    for theme in sys.argv[4:] or ("matrix", "xiegu", "1bit"):
        take(program, folder.resolve(), theme)
        asking(parts, folder.resolve(), theme)


if __name__ == "__main__":
    sys.exit(main())
