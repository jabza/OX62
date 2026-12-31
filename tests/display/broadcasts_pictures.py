#!/usr/bin/env python3
"""Pictures of Broadcasts and Memories: broadcasts_pictures.py DISPLAY FOLDER [THEME]..."""

import pathlib
import sys

import screen as s


def take(program, pictures, theme, only=None):
    """All of them, or only those whose names are in `only`."""

    def picture(name):
        if only is None or name in only:
            screen.do(f"picture {name}-{theme}")

    def go(rows):
        """Slowly, as a list that is turned quickly takes longer steps."""
        for _ in range(abs(rows)):
            screen.turn("outer", 1 if rows > 0 else -1)
            screen.passes(300)

    settings = {"display.theme": theme, "radio.nr": True, "radio.nb": True, "radio.notch": True}
    with s.Screen(program, pictures, {**settings, "display.last_app": "broadcasts"}) as screen:
        stations = screen.services["Stations"]
        screen.press("app", "knob")
        picture("broadcasts-local")
        go(100)
        picture("broadcasts-local-am")
        screen.press("f1")
        go(2)
        picture("broadcasts-global")
        screen.turn("inner", 1)
        picture("broadcasts-global-second")
        go(7)
        screen.press("f3")
        go(1)
        picture("broadcasts-station")
        screen.press("f1", "f4")
        go(2)
        picture("broadcasts-off-air")
        screen.press("f4", "f1")
        go(6)
        picture("broadcasts-countries")
        screen.press("f3")
        picture("broadcasts-country")
        screen.press("f1", "f1")
        picture("broadcasts-special")
        screen.press("f4")
        picture("broadcasts-kinds")
        screen.press("f3")
        go(2)
        picture("broadcasts-kind")
        screen.press("f1", "f4", "f1")
        go(1)
        picture("broadcasts-aircraft")
        screen.press("f1")
        picture("broadcasts-search-keyboard")
        screen.type("bbc")
        screen.press("enter")
        go(1)
        picture("broadcasts-search")
        go(-9)
        screen.press("f3")
        screen.type(" nobody")
        screen.press("enter")
        picture("broadcasts-search-nothing")
        go(-1)
        screen.press("f3", *["erase"] * 10)
        screen.type("ballsmacker")
        screen.press("enter")
        picture("broadcasts-search-not-now")
        screen.tell("System", "clock", set_by=None)
        go(1)
        picture("broadcasts-clock")
        screen.tell("System", "clock", set_by="internet")
        stations.tell("lists", {**stations.world.look_lists(), "season_over": True})
        first, *others = stations.world.stations
        stations.world.stations = [{**first, "name": "The Voice of the Islands and the Highlands"}, *others]
        screen.press("f1", "f1")
        go(-30)
        picture("broadcasts-long-name")
        stations.world.stations = []
        stations.news("global")
        screen.rest()
        picture("broadcasts-none-on-air")
        screen.press("f4")
        picture("broadcasts-no-lists")
        screen.press("f2")
        picture("broadcasts-nothing")

    with s.Screen(program, pictures, {**settings, "display.last_app": "memories"}) as screen:
        screen.press("app", "knob")
        picture("memories")
        screen.press("f2")
        screen.turn("outer", -1)
        picture("memories-edit")
        screen.press("f1")
        picture("memories-rename")
        screen.press("app", "f3", "f4")
        picture("memories-delete")
        screen.press("f1")
        screen.tell("Settings", "memories", [])
        picture("memories-none")


# Those that pictures_test.py compares.
KEPT = {"matrix": ("broadcasts-local", "broadcasts-global", "broadcasts-station", "broadcasts-countries", "broadcasts-country",
                   "broadcasts-special", "broadcasts-kinds", "broadcasts-aircraft", "broadcasts-search",
                   "broadcasts-search-not-now", "broadcasts-clock", "broadcasts-long-name", "broadcasts-no-lists",
                   "memories-edit"),
        "xiegu": ("broadcasts-global", "broadcasts-special", "broadcasts-long-name", "memories-edit"),
        "1bit": ("broadcasts-local", "broadcasts-global", "broadcasts-special", "memories-edit")}

if __name__ == "__main__":
    folder = pathlib.Path(sys.argv[2]).resolve()
    folder.mkdir(parents=True, exist_ok=True)
    for each in sys.argv[3:] or KEPT:
        take(sys.argv[1], folder, each)
