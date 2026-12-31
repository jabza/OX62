#!/usr/bin/env python3
"""Pictures of the Logbook: logbook_pictures.py DISPLAY FOLDER [THEME]..."""

import pathlib
import sys

import logbook_world as world
import screen as s


KEPT = ("contacts", "contacts-map", "new", "heard-map", "sites", "heard", "recordings-playing")


def received(folder):
    """A picture as it comes in: the colours of a test picture, 320 x 256."""
    picture = s.Image.new("RGB", (320, 256))
    for i, colour in enumerate(("white", "yellow", "cyan", "lime", "magenta", "red", "blue", "black")):
        picture.paste(s.Image.new("RGB", (40, 256), colour), (i * 40, 0))
    picture.save(folder / "sstv.png")
    return folder / "sstv.png"


def take(program, pictures, theme, only=None):
    """All of them, or only those whose names are in `only`."""

    def picture(name):
        if only is None or name in only:
            screen.do(f"picture logbook-{name}-{theme}")

    settings = {"display.theme": theme, "display.last_app": "logbook", "radio.nr": True, "radio.nb": True,
                "radio.notch": True, "logbook.lotw.on": True, "logbook.qrz.on": True, "logbook.eqsl.on": True}
    with s.Screen(program, pictures, settings) as screen:
        world.join(screen)

        def go(rows):
            """Slowly, as a list that is turned quickly takes longer steps."""
            for _ in range(abs(rows)):
                screen.turn("outer", 1 if rows > 0 else -1)
                screen.passes(300)

        screen.press("app", "knob")
        picture("contacts")
        go(5)
        picture("contacts-refused")
        go(1)
        screen.press("f2")
        picture("contacts-map")
        screen.press("f5")
        picture("contacts-map-8000")
        screen.press("f5")
        picture("contacts-map-2000")
        screen.press("f5", "f2")
        go(-6)
        screen.press("knob")
        picture("contact")
        screen.press("f5")
        picture("question")
        screen.press("f1", "f1")
        screen.turn("outer", 2)
        screen.press("knob")
        screen.turn("inner", 1)
        picture("contact-on-a-site")
        screen.press("f1", "f4")  # Don't save
        screen.turn("outer", -2)

        # New, and what it fills in
        screen.services["Logbook"].looks["worked"] = {"DL0NEW": {"times": 2, "last": world.utc("2026-12-12 14:12"),
                                                                "here": False, "new_country": False}}
        screen.tell("Stations", "country_of", [{"call": "DL0NEW", "name": "Germany"}])
        screen.press("f5")
        picture("new-empty")
        screen.keyboard(True)
        screen.press("knob")
        screen.type("dl0new")
        picture("new-typing")
        screen.press("enter")
        screen.keyboard(False)
        screen.turn("outer", 1)  # HamQTH is asked when the callsign is done
        screen.turn("outer", -1)
        picture("new")
        screen.turn("outer", -2)
        screen.keyboard(True)
        screen.press("knob")
        screen.type("20190503")
        picture("new-date")
        screen.press("enter")
        screen.keyboard(False)
        picture("new-earlier")
        screen.press("f1")
        picture("new-back")
        screen.press("f4")

        screen.press("f4")
        picture("sites")
        screen.press("knob")
        picture("site-lotw")
        screen.press("f1")
        screen.turn("outer", 1)
        screen.press("knob")
        screen.turn("outer", 1)
        picture("site-qrz")
        screen.press("f1", "f1")

        screen.press("f1")
        picture("heard")
        screen.press("f3")
        picture("heard-entry")
        screen.press("f1")
        screen.turn("outer", 1)
        screen.press("f4")
        picture("heard-question")
        screen.press("f1", "f2")
        picture("heard-map")
        screen.press("f2", "f5")
        picture("heard-new")
        screen.press("f1", "f1")

        picture("recordings")
        screen.press("f2")
        picture("name-and-note")
        screen.press("f1")
        screen.turn("outer", 1)
        screen.tell("Sound", "state", playing={"file": "b.wav", "at_s": 77.0, "of_s": 190.0})
        picture("recordings-playing")
        screen.tell("Sound", "state", playing=None, recording={"file": "e.wav", "since": world.NOW - 83})
        picture("recordings-recording")
        screen.tell("Sound", "state", recording=None)

        screen.services["Digital"].tell("pictures", [
            {"file": "sstv.png", "path": str(received(screen.root)), "time": world.utc("2026-12-30 13:51"), "hz": 14_230_000,
             "kind": "Robot 36", "bytes": 60_000}])
        screen.press("f1")
        screen.passes(50)
        picture("pictures")
        screen.press("knob")
        screen.passes(50)
        picture("picture-big")


def main():
    program, folder, *themes = sys.argv[1:]
    pictures = pathlib.Path(folder).resolve()
    pictures.mkdir(parents=True, exist_ok=True)
    for theme in themes or ("matrix", "xiegu", "1bit"):
        take(program, pictures, theme)


if __name__ == "__main__":
    main()
