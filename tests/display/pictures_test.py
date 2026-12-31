#!/usr/bin/env python3
"""Compares what Display draws with the pictures in kept/, in all three themes:

    pictures_test.py DISPLAY PARTS FOLDER [--keep]

FOLDER gets the new pictures. When one differs, FOLDER/different-NAME.png shows the kept one, the new one, and where
they differ in red. Look at it. When the new one is right, --keep puts it in kept/.
"""

import argparse
import pathlib
import shutil
import sys

import around_pictures
import main_pictures
import broadcasts_pictures
import logbook_pictures
import screen as s
import settings_pictures
from PIL import Image, ImageChops, ImageDraw

THEMES = ("matrix", "xiegu", "1bit")
kept = pathlib.Path(__file__).resolve().parent / "kept"


def main_screen(program, pictures, theme):
    settings = {"display.theme": theme, "radio.nr": True, "radio.pre": True, "display.last_app": "memories"}
    with s.Screen(program, pictures, settings) as screen:
        screen.lines(330)
        screen.do(f"picture main-{theme}")
        screen.press("f4")
        screen.do(f"picture main-3d-{theme}")
        if theme != "matrix":
            return
        screen.press("f4", "app")
        screen.do("picture apps")
        screen.press("knob")
        screen.do("picture memories")
        screen.press("f4")
        screen.do("picture question")
        screen.press("f1", "gen")
        screen.tell("Radio", "meter", {"watts": 4.9, "swr": 2.3})
        screen.tell("Radio", "state", sending={"why": "talk", "by": "ox62-web", "name": "Phone", "since": 1798676034},
                    on_air=True)
        screen.do("picture sending")


def everything_on(program, pictures, theme):
    """The top of the screen at its fullest, and a needle."""
    settings = {"display.theme": theme, "display.meter_style": "needle", "display.battery": "volts", "clock.hours": 12,
                "transmit.rx_only": True, "radio.nr": True, "radio.nb": True, "radio.notch": True}
    with s.Screen(program, pictures, settings) as screen:
        screen.tell("Radio", "state", hz=145_500_000, mode="usb-d", rit_hz=20, xit_hz=10, split=True, locked=True)
        screen.tell("Stations", "here", name="A station with a long name", kind="volmet", detail="Weather for aircraft")
        screen.do(f"picture everything-{theme}")


def parts(program, pictures, theme):
    with s.Screen(program, pictures, {"display.theme": theme, "display.sound_view": True}) as screen:
        for sheet in "1234576":  # the card of 6 stays over whatever comes after it
            screen.type(sheet)
            screen.do(f"picture parts-{sheet}-{theme}")


def compare(new, old, difference_file):
    now, before = Image.open(new).convert("RGB"), Image.open(old).convert("RGB")
    box = s.difference(now, before)
    if box is None:
        return None
    where = ImageChops.difference(now, before).convert("L").point(lambda level: 255 if level > 2 else 0)
    marked = Image.blend(now, Image.new("RGB", now.size), 0.6)
    marked.paste((255, 40, 40), mask=where)
    ImageDraw.Draw(marked).rectangle(box, outline=(255, 200, 0))
    sheet = Image.new("RGB", (now.width, now.height * 3))
    for i, one in enumerate((before, now, marked)):
        sheet.paste(one, (0, i * now.height))
    sheet.save(difference_file)
    return box


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("display")
    parser.add_argument("parts")
    parser.add_argument("folder", type=pathlib.Path)
    parser.add_argument("--keep", action="store_true")
    parser.add_argument("--theme", choices=THEMES, action="append")
    options = parser.parse_args()
    pictures = options.folder.resolve() / "pictures"
    shutil.rmtree(pictures, ignore_errors=True)
    pictures.mkdir(parents=True)
    for theme in options.theme or THEMES:
        main_screen(options.display, pictures, theme)
        main_pictures.take(options.display, pictures, theme, main_pictures.KEPT)
        broadcasts_pictures.take(options.display, pictures, theme, broadcasts_pictures.KEPT[theme])
        logbook_pictures.take(options.display, pictures, theme,
                              logbook_pictures.KEPT[: 4 if theme != "matrix" else None])
        settings_pictures.take(options.display, pictures, theme,
                               settings_pictures.KEPT[: 3 if theme != "matrix" else None])
        everything_on(options.display, pictures, theme)
        parts(options.parts, pictures, theme)
        around_pictures.take(options.display, pictures, theme,
                             around_pictures.KEPT[: {"matrix": None, "xiegu": 3, "1bit": 2}[theme]])

    wrong = 0
    for new in sorted(pictures.glob("*.png")):
        old = kept / new.name
        if options.keep:
            if not old.exists() or compare(new, old, options.folder / f"different-{new.name}"):
                shutil.copy(new, old)
                print("Kept", new.name)
        elif not old.exists():
            wrong += 1
            print("There is no kept", new.name)
        elif box := compare(new, old, options.folder / f"different-{new.name}"):
            wrong += 1
            print(f"{new.name} differs from x {box[0]}, y {box[1]} to x {box[2]}, y {box[3]}:",
                  options.folder / f"different-{new.name}")
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
