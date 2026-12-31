#!/usr/bin/env python3
"""Pictures of the main screen in every state: main_pictures.py DISPLAY FOLDER [THEME]..."""

import pathlib
import sys

import screen as s
from main_world import ANSWER, MESSAGES, NAMES, QSO, READING

# These are kept and compared, in all three themes: together they have every part of the screen.
KEPT = ("main-names", "main-messages", "main-filter", "main-playback", "main-morse", "main-sending", "main-station")


def named(screen, names):
    screen.services["Stations"].looks["names"] = names
    screen.passes(61_000)


def take(program, pictures, theme, only=None):
    """All of them, or only those whose names are in `only`."""

    def picture(name):
        if only is None or name in only:
            screen.do(f"picture {name}-{theme}")

    def tell(service, what, value=None, **changes):
        screen.tell(service, what, value, **changes)

    settings = {"display.theme": theme, "radio.nr": True}
    with s.Screen(program, pictures, settings) as screen:
        picture("main-starting")
        screen.lines(720)
        screen.press("key", "f2")
        picture("main-key")
        screen.press("dfn")
        picture("main-noise")
        screen.press("dfl", "f4")
        picture("main-filter")
        screen.press("gen")
        screen.turn("outer", 9)
        screen.turn("outer", -1)
        picture("main-memory")
        screen.turn("outer", -1)
        picture("main-power")
        tell("Radio", "state", muted=True)
        picture("main-muted")
        tell("Radio", "state", muted=False)
        screen.turn("outer", -9)
        named(screen, NAMES)
        picture("main-names")
        screen.press("f4")
        picture("main-3d-names")
        screen.press("f4")
        named(screen, [])

        tell("Sound", "messages", MESSAGES)
        screen.press("msg")
        screen.passes(9000)
        picture("main-messages")
        tell("Sound", "state", message={"n": 1, "state": "waiting", "left_s": 7.2})
        picture("main-messages-again")
        tell("Sound", "state", message=None)
        tell("Radio", "state", mode="usb-d")
        picture("main-messages-digital")
        tell("Radio", "state", mode="usb")
        screen.press("gen")

        back = {"has_s": 52, "holes": [[31, 24]]}
        screen.services["Sound"].looks["state"]["back"] = back
        screen.press("knob")
        picture("main-playback-live")
        tell("Sound", "state", back=back, playing={"past": True, "behind_s": 11},
             recording={"file": "x.wav", "since": 1798675939})
        picture("main-playback")
        tell("Sound", "state", playing=None, recording=None)
        screen.press("knob")

        tell("Radio", "state", rit_hz=50, control={"who": "web", "name": "Phone"})
        tell("Sound", "state", recording={"file": "x.wav", "since": 1798675939})
        screen.services["Settings"].looks["settings"]["transmit.rx_only"] = True
        tell("Settings", "settings", screen.services["Settings"].looks["settings"])
        picture("main-rx-only")
        screen.services["Settings"].looks["settings"]["transmit.rx_only"] = False
        tell("Settings", "settings", screen.services["Settings"].looks["settings"])
        tell("Radio", "state", split=True, xit_hz=20, locked=True, vfo="B")
        picture("main-split")
        tell("Radio", "state", split=False, xit_hz=0, rit_hz=0, locked=False, vfo="A", control={"who": "radio", "name": ""})
        tell("Sound", "state", recording=None)

        screen.passes(9000)
        screen.start("Morse")
        tell("Radio", "state", hz=14_056_450, mode="cw", bands_part="cw", low_hz=-250, high_hz=250)
        screen.lines(400)
        tell("Morse", "reading", READING)
        picture("main-morse")
        screen.press("msg")
        picture("main-messages-morse")
        screen.press("gen", "f4")
        picture("main-3d-morse")
        screen.press("f4")
        tell("Morse", "reading", live=False, wpm=0, off_hz=20)
        picture("main-morse-tuning")
        tell("Morse", "reading", off_hz=None)

        tell("Radio", "state", hz=14_122_800, mode="usb", bands_part="phone", low_hz=100, high_hz=2600)
        screen.lines(400)
        tell("Radio", "meter", {"watts": 4.9, "swr": 1.3})
        tell("Radio", "state", sending={"why": "talk", "by": "ox62-web", "name": "Phone", "since": 1798676034},
             on_air=True, control={"who": "web", "name": "Phone"})
        screen.passes(9000)
        picture("main-sending")
        tell("Radio", "state", sending=None, on_air=False, control={"who": "radio", "name": ""})
        tell("Radio", "meter", {"dbm": -73, "peak_dbm": -63, "squelched": False})

        tell("Radio", "state", hz=5_505_000, bands_part="", band="", span_hz=48_000)
        tell("Stations", "here", {"name": "Shannon Volmet", "kind": "volmet", "detail": "Aviation weather", "hz": 5_505_000})
        screen.lines(400)
        picture("main-station")
        tell("Radio", "chip", answering=False)
        picture("main-no-chip")

        tell("Radio", "chip", answering=True)
        tell("Stations", "here", {"name": "20m", "kind": "band", "detail": ""})
        tell("Radio", "state", hz=14_056_450, mode="cw", bands_part="cw", band="20m", low_hz=-250, high_hz=250, span_hz=96_000)
        screen.lines(400)
        tell("Morse", "reading", {**READING, "lines": [QSO[1], ANSWER], "off_hz": -20})
        screen.passes(5000)  # what was saved before has been said
        picture("main-morse-yours")
        tell("Radio", "meter", {"watts": 4.9, "swr": 1.3})
        tell("Radio", "state", sending={"id": None, "why": "morse", "by": "radio", "name": None, "since": 1798676060},
             on_air=True)
        screen.passes(10_100)
        picture("main-key-stuck")


def main():
    program, folder = sys.argv[1], pathlib.Path(sys.argv[2])
    folder.mkdir(parents=True, exist_ok=True)
    for theme in sys.argv[3:] or ("matrix", "xiegu", "1bit"):
        take(program, folder.resolve(), theme)


if __name__ == "__main__":
    sys.exit(main())
