#!/usr/bin/env python3
"""Every screen is neat to the dot, in all three themes: what is in the middle is really there, gaps are the same,
and lines touch what they belong to. By the dots that are drawn, not by where the program says that it draws them.

    neat_test.py DISPLAY [TEST]..."""

import sys
import unittest

import screen as s
import settings_world
from main_world import MESSAGES, READING
from settings_pictures import Rows

PROGRAM = sys.argv.pop(1)
THEMES = ("matrix", "xiegu", "1bit")
STRIP_END, RED = 249, range(399, 402)  # the first row of the waterfall, and the red line's dots
RED_IS = {"matrix": (255, 62, 44), "xiegu": (255, 74, 28), "1bit": (0, 0, 0)}


def runs(row, ground):
    """The parts of a row that aren't the ground, each as its first dot and the one after its last."""
    out, start = [], None
    for x, dot in enumerate([*row, ground]):
        if dot != ground and start is None:
            start = x
        elif dot == ground and start is not None:
            out.append((start, x))
            start = None
    return out


def far(a, b):
    return sum(abs(x - y) for x, y in zip(a, b))


def strengths(picture, box, ground=None):
    """How far the strongest dot in each column of the box and in each row is from the ground, 1 for the strongest."""
    inside = picture.crop(box)
    if ground is None:
        ground = max(inside.getcolors(inside.width * inside.height))[1]
    dots = inside.load()
    rows = [[far(dots[x, y], ground) for x in range(inside.width)] for y in range(inside.height)]
    most = max(60, *map(max, rows))
    return [max(column) / most for column in zip(*rows)], [max(row) / most for row in rows]


def margin(strength, weakest):
    """Empty dots before the first that is drawn. The soft edge of a letter counts as a part of a dot."""
    first = next(i for i, one in enumerate(strength) if one > .12)
    return first + max(0, 1 - strength[first] / weakest)


def sides(picture, box, ground=None, weakest=1):
    """How many empty dots there are to the left and to the right of what is drawn in the box (left, top, right,
    bottom). weakest: of words in a weaker colour beside the others, from 0 to 1."""
    columns, _ = strengths(picture, box, ground)
    return margin(columns, weakest), margin(columns[::-1], weakest)


def above_and_below(picture, box, ground=None):
    _, rows = strengths(picture, box, ground)
    return margin(rows, 1), margin(rows[::-1], 1)


def gaps(line, ground):
    """The short stretches of nothing between tiles, along a line where no words are."""
    out, high = [], 0
    for dot in [*line, None]:
        if dot == ground:
            high += 1
        elif high:
            out.append(high)
            high = 0
    return [gap for gap in out if gap < 15]


def in_every_theme(settings=None):
    """The test is given a theme and a screen in it, three times."""
    def with_them(test):
        def run(self):
            for theme in THEMES:
                with self.subTest(theme=theme), s.Screen(PROGRAM, settings={"display.theme": theme, **(settings or {})}) as screen:
                    screen.lines(4)
                    test(self, theme, screen)
        run.__doc__ = test.__doc__
        return run
    return with_them


class Neat(unittest.TestCase):
    def red_line(self, theme, picture, y):
        middle = [400] if theme == "1bit" else RED
        self.assertEqual({picture.getpixel((x, y)) for x in middle}, {RED_IS[theme]}, f"row {y}")

    @in_every_theme()
    def test_the_red_line_goes_all_the_way(self, theme, screen):
        picture = screen.picture()
        for y in (116, 117, 160, 205, 206, STRIP_END, STRIP_END + 1, 300, 426):
            self.red_line(theme, picture, y)

    @in_every_theme()
    def test_nothing_lies_over_the_red_line(self, theme, screen):
        """Names on it, just beside it, and long ones that would cross it."""
        for off in (-2000, -300, -100, 0, 100, 300, 2000):
            names = [{"hz": 14_100_000 + off, "name": "A name of a station", "kind": "memory"},
                     {"hz": 14_100_000 + off - 700, "name": "Another long one", "kind": "activity"},
                     {"hz": 14_100_000 + off + 700, "name": "", "kind": "birdie"}]
            screen.services["Stations"].looks["names"] = names
            screen.passes(61_000)
            screen.press("gen")  # or the screen saver begins
            screen.lines(4)
            picture = screen.picture()
            for y in range(STRIP_END, STRIP_END + 38):
                self.red_line(theme, picture, y)

    @in_every_theme()
    def test_every_marker_line_begins_at_the_strip(self, theme, screen):
        # The first has no room beside it, so its name is in the second row.
        names = [{"hz": 14_054_400, "name": "LONG NAME", "kind": "memory"},
                 {"hz": 14_059_200, "name": "LONG NAME", "kind": "memory"}, {"hz": 14_106_000, "name": "", "kind": "birdie"}]  # says "Birdie"
        before = screen.picture()
        screen.services["Stations"].looks["names"] = names
        screen.passes(61_000)
        screen.lines(4)
        after = screen.picture()
        for x, high in ((20, 35), (60, 18), (450, 18)):
            rows = [[after.getpixel((at, y)) for at in (x - 1, x, x + 1)] for y in range(STRIP_END, STRIP_END + high)]
            self.assertEqual(len({row[1] for row in rows}), 1, f"the line at {x} has one colour, top to bottom")
            for y, (left, line, right) in enumerate(rows, STRIP_END):
                self.assertNotEqual(left, line)
                self.assertNotEqual(right, line)
                for at, dot in ((x - 1, left), (x + 1, right)):
                    # In 1-bit the frame of the words may touch it.
                    if theme != "1bit":
                        self.assertLessEqual(sum(dot), sum(before.getpixel((at, y))), f"a dark edge at {at}, {y}")

    @in_every_theme()
    def test_no_line_without_a_label(self, theme, screen):
        """More names than there is room for: each that is drawn has its words, and the others aren't there."""
        nobody = screen.picture()
        screen.services["Stations"].looks["names"] = [
            {"hz": 14_102_000 + 120 * i, "name": f"STATION {i}", "kind": "utility"} for i in range(20)]
        screen.passes(61_000)
        screen.lines(4)
        picture = screen.picture()
        self.assertIsNotNone(s.difference(nobody, picture))
        # A line is as high as its row's words: 18 or 35. Nothing shorter begins at the strip.
        light = {"matrix": (217, 255, 229), "xiegu": (255, 255, 255), "1bit": (0, 0, 0)}[theme]
        for x in range(406, 520):
            column = [sum(abs(a - b) for a, b in zip(picture.getpixel((x, y)), light)) < 90 for y in range(STRIP_END, STRIP_END + 12)]
            if all(column[:3]):
                self.assertTrue(all(column), f"a short line at {x}")

    @in_every_theme({"radio.nr": True, "radio.nb": True, "radio.notch": True})
    def test_tags_are_four_apart(self, theme, screen):
        screen.tell("Radio", "state", split=True, rit_hz=100)
        lit = screen.picture()
        # A row above the letters, through all of the boxes.
        row = [lit.getpixel((x, 73 if theme == "1bit" else 75)) for x in range(550, 796)]
        boxes = [(a + 550, b + 550) for a, b in runs(row, row[-1]) if b - a > 10]
        self.assertEqual(len(boxes), 5)
        self.assertEqual(boxes[-1][1], 782)
        self.assertEqual({b[0] - a[1] for a, b in zip(boxes, boxes[1:])}, {4}, boxes)
        # Switched off they keep their places.
        settings = screen.services["Settings"].looks["settings"]
        screen.tell("Settings", "settings", {**settings, "radio.nr": False, "radio.nb": False, "radio.notch": False})
        off = screen.picture()
        self.assertIsNotNone(s.difference(lit, off))
        for left, right in boxes[-3:]:
            self.assertNotEqual(off.getpixel((left, 80)), off.getpixel((left - 1, 80)))
            self.assertNotEqual(off.getpixel((right - 1, 80)), off.getpixel((right, 80)))
            self.assertEqual({off.getpixel((x, 80)) for x in range(left - 4, left)}, {off.getpixel((left - 1, 80))})

    @in_every_theme()
    def test_recording_is_a_red_dot(self, theme, screen):
        before = screen.picture()
        screen.tell("Sound", "state", recording={"kind": "sound", "from": 1, "bytes": 1})
        after = screen.picture()
        box = after.crop((560, 70, 796, 92))
        changed = s.difference(before.crop((560, 70, 796, 92)), box)
        self.assertIsNotNone(changed)
        left, top, right, bottom = changed.getbbox() if hasattr(changed, "getbbox") else changed
        self.assertEqual((right - left, bottom - top), (10, 10))

    @in_every_theme()
    def test_the_knobs_have_their_middle_in_the_middle(self, theme, screen):
        picture = screen.picture()
        for y in (352, 390):
            box = picture.crop((16, y + 4, 38, y + 26))
            accent = {"matrix": (77, 255, 125), "xiegu": (0, 200, 50)}.get(theme)
            if theme == "1bit":
                # The same from the left as from the right.
                rows = [[box.getpixel((x, r)) for x in range(22)] for r in range(22)]
                self.assertTrue(all(row == row[::-1] for row in rows))
                continue
            dots = [x for x in range(22) for r in range(22)
                    if sum(abs(a - b) for a, b in zip(box.getpixel((x, r)), accent)) < 60]
            self.assertTrue(dots)
            self.assertEqual(min(dots) + max(dots), 21, "as far from the left as from the right")

    @in_every_theme()
    def test_the_meter_is_full_from_edge_to_edge(self, theme, screen):
        screen.tell("Radio", "meter", dbm=-33.0)  # +40
        picture = screen.picture()
        row = [picture.getpixel((x, 35)) for x in range(376, 616)]
        self.assertEqual(row[0], row[-1], "the frame")
        self.assertEqual(row[1], row[-2], "one dot of nothing")
        self.assertNotEqual(row[2], row[1])
        self.assertNotEqual(row[-3], row[-2])


class Everywhere(unittest.TestCase):
    """The parts that several screens share, and the screens over the main one."""

    def even(self, picture, box, most=1.9, ground=None, weakest=1):
        """The same space on both sides. Words that are an odd number of dots wide can't be nearer than 1, and the soft
        edge of a letter is less than another one."""
        left, right = sides(picture, box, ground, weakest)
        self.assertLessEqual(abs(left - right), most, f"{left:.1f} dots to the left and {right:.1f} to the right in {box}")

    # ---- at the top

    @in_every_theme()
    def test_the_words_of_a_tag_are_in_its_middle(self, theme, screen):
        for mode in ("usb", "am", "usb-d", "cw-r", "fm"):
            screen.tell("Radio", "state", mode=mode)
            picture = screen.picture()
            wide = max(55, 11 * len(mode) + 22)
            self.even(picture, (467, 80, 465 + wide - 2, 103))
        for i in range(6):
            self.even(picture, (9 + 59 * i, 10, 60 + 59 * i, 25))

    @in_every_theme()
    def test_the_battery_is_in_the_middle_like_the_clock(self, theme, screen):
        settings = screen.services["Settings"].looks["settings"]
        for unit in ("percent", "volts"):
            screen.tell("Settings", "settings", {**settings, "display.battery": unit})
            for percent, minutes, plugged in ((83, 236, False), (100, 599, False), (4, 9, False), (83, None, True)):
                screen.tell("Radio", "power", percent=percent, minutes_left=minutes, plugged_in=plugged)
                self.even(screen.picture(), (634, 7, 794, 27), 2)

    @in_every_theme()
    def test_nothing_touches_the_mode(self, theme, screen):
        """However many tags there are, and however long the callsign is."""
        screen.start("Morse")
        settings = screen.services["Settings"].looks["settings"]
        everything = dict(split=True, rit_hz=100, xit_hz=100)
        screen.tell("Sound", "state", recording={"kind": "sound", "from": 1, "bytes": 1})
        for change, state in (({}, dict(mode="usb-d")),
                              ({"morse.trainer": True}, dict(mode="cw-r")),
                              ({"morse.trainer": True}, dict(mode="usb-d")),
                              ({"transmit.rx_only": True}, dict(mode="usb-d")),
                              ({}, dict(mode="usb-d", on_air=True, sending={"why": "talk", "by": "radio", "name": None, "since": 1})),
                              ({"me.call": "VP2E/N0CALL/QRP"}, dict(mode="usb-d", on_air=False, sending=None))):
            screen.tell("Settings", "settings", {**settings, **change})
            screen.tell("Radio", "state", **everything, **state)
            ends = 465 + 11 * len(state["mode"]) + 22
            picture = screen.picture()
            left, _ = sides(picture, (ends, 70, 700, 112), picture.getpixel((ends + 1, 92)))
            self.assertGreaterEqual(left, 6, (change, state))

    @in_every_theme()
    def test_the_box_of_who_is_sending_fits_the_words(self, theme, screen):
        for name in ("Phone", "A very long name of a phone", "Another name that is long"):
            screen.tell("Radio", "state", on_air=True, sending={"why": "talk", "by": "ox62-web", "name": name, "since": 1})
            picture = screen.picture()
            row = [picture.getpixel((x, 79)) for x in range(12, 460)]
            wide = next(x for x, dot in enumerate(row) if far(dot, row[0]) > 40) + 12
            self.even(picture, (10, 80, wide, 102))

    @in_every_theme({"me.call": "", "me.grid": ""})
    def test_tags_are_in_the_middle_with_nothing_under_them(self, theme, screen):
        picture = screen.picture()
        above, below = above_and_below(picture, (640, 68, 790, 114))
        self.assertLessEqual(abs(above - below), 1.3, (above, below))

    @in_every_theme({"display.meter_style": "needle"})
    def test_the_mark_of_the_peak_is_whole(self, theme, screen):
        """Also at the end of the scale, where it is the lowest."""
        sizes = []
        for dbm in (-73.0, -33.0):
            pictures = []
            for peak in (-127.0, dbm):
                screen.tell("Radio", "meter", dbm=-127.0, peak_dbm=peak)
                pictures.append(screen.picture().crop((500, 24, 624, 64)))
            sizes.append(sum(a != b for a, b in zip(pictures[0].tobytes(), pictures[1].tobytes())))
        self.assertGreater(sizes[1], .9 * sizes[0])

    # ---- lists, rows and buttons

    @in_every_theme({"display.last_app": "memories"})
    def test_a_list_is_as_far_from_the_left_as_from_the_right(self, theme, screen):
        screen.press("app", "knob")
        picture = screen.picture()
        row = [picture.getpixel((x, 172)) for x in range(3, 797)]  # through the upper edge of the list
        frame = [x + 3 for x, dot in enumerate(row) if far(dot, row[400]) < 9]
        self.assertEqual(frame[0] - 2, 797 - frame[-1])

    @in_every_theme({"display.last_app": "memories"})
    def test_rows_fill_the_list(self, theme, screen):
        """The first row touches its upper edge, the last one the lower edge."""
        many = [{"id": i, "hz": 100_000 * i, "mode": "usb", "name": f"Memory {i}"} for i in range(1, 30)]
        screen.tell("Settings", "memories", many)
        screen.press("app", "knob")
        screen.turn("outer", -40)
        first = screen.picture()
        screen.turn("outer", 40)
        last = screen.picture()
        # The chosen row, by the dots that aren't as they are when another one is chosen, and the edges of the list.
        self.assertEqual(s.difference(first.crop((500, 160, 760, 200)), last.crop((500, 160, 760, 200)))[1] + 160, 173)
        self.assertEqual(s.difference(first.crop((700, 300, 760, 390)), last.crop((700, 300, 760, 390)))[3] + 300, 383)
        for y in (172, 383):
            self.assertEqual({first.getpixel((x, y)) for x in range(500, 700)}, {first.getpixel((15, 250))}, y)

    @in_every_theme({"display.last_app": "memories"})
    def test_the_status_is_in_the_middle_under_the_list(self, theme, screen):
        screen.press("app", "knob")
        above, below = above_and_below(screen.picture(), (560, 384, 790, 425))
        self.assertLessEqual(abs(above - below), 2, (above, below))

    @in_every_theme({"display.last_app": "memories"})
    def test_what_an_empty_list_says_is_in_its_middle(self, theme, screen):
        """One line of words or two."""
        screen.tell("Settings", "memories", [])
        screen.press("app", "knob")
        two = screen.picture()
        screen.stop("Settings")
        one = screen.picture()
        for picture in (one, two):
            above, below = above_and_below(picture, (100, 173, 700, 383))
            self.assertLessEqual(abs(above - below), 4, (above, below))  # a comma hangs under a line, and a "y"

    @in_every_theme()
    def test_a_row_has_the_same_space_on_both_sides(self, theme, screen):
        screen.tell("Sound", "messages", MESSAGES)
        screen.press("msg")
        screen.hold("f1")
        picture = screen.picture()
        for x, y in ((12, 112), (406, 112), (12, 168)):  # words, a slider, a switch
            self.even(picture, (x + 3, y + 3, x + 379, y + 47), 2)
        for box in ((594, 115, 706, 159), (326, 171, 372, 215)):  # the slider and the switch, by their own middle
            above, below = above_and_below(picture, box)
            self.assertEqual(above, below, box)

    # ---- over the main screen

    @in_every_theme()
    def test_playback_has_the_same_space_on_both_sides(self, theme, screen):
        screen.services["Sound"].looks["state"]["back"] = {"has_s": 60, "holes": []}
        screen.press("knob")
        picture = screen.picture()
        self.even(picture, (280, 398, 792, 412), 2)

    @in_every_theme()
    def test_boxes_on_the_waterfall_end_on_one_line(self, theme, screen):
        """The Morse that is read and Playback's line, one above the other."""
        screen.start("Morse")
        screen.tell("Radio", "state", mode="cw")
        screen.services["Sound"].looks["state"]["back"] = {"has_s": 60, "holes": []}
        screen.press("knob")
        without = screen.picture()
        screen.tell("Morse", "reading", READING)
        here = (180, 270, 800, 385)
        ends = [180 + s.difference(without.crop(here), screen.picture().crop(here))[2]]
        screen.press("knob")
        screen.passes(5000)
        screen.tell("Morse", "reading", {**READING, "lines": [], "live": False})
        here = (270, 390, 800, 420)
        closed = screen.picture().crop(here)
        screen.press("knob")
        ends.append(270 + s.difference(closed, screen.picture().crop(here))[2])
        self.assertEqual(ends, [794, 794])

    # ---- tiles and keys

    @in_every_theme({"display.last_app": "settings"})
    def test_apps_are_equally_far_apart(self, theme, screen):
        """From each other, and from the box around them, whose edge is one dot."""
        screen.press("app")
        picture = screen.picture()
        ground = picture.getpixel((100, 100))
        # Memories, Logbook and Settings stand next to each other, and Broadcasts above Logbook.
        self.assertEqual(gaps([picture.getpixel((x, 330)) for x in range(300, 799)], ground)[:3], [6, 6, 4])
        self.assertEqual(gaps([picture.getpixel((408, y)) for y in range(230, 425)], ground)[:2], [6, 4])

    @in_every_theme({"display.last_app": "memories"})
    def test_keys_are_equally_far_apart(self, theme, screen):
        """To the side as well as down, and every row is in the middle."""
        screen.press("app", "knob", "f2", "f1")
        picture = screen.picture()
        ground = picture.getpixel((10, 300))
        for y in (194, 246, 298, 350):
            row = [picture.getpixel((x, y)) for x in range(4, 796)]
            keys = [x + 4 for x, dot in enumerate(row) if dot != ground]
            self.assertEqual(set(gaps(row[keys[0] - 4:keys[-1] - 3], ground)), {6}, y)
            self.assertEqual(keys[0] + keys[-1], 799, y)
        self.assertEqual(gaps([picture.getpixel((411, y)) for y in range(200, 370)], ground), [6, 6, 6])

    @in_every_theme({"display.last_app": "memories"})
    def test_the_cursor_is_in_the_gap_between_two_letters(self, theme, screen):
        screen.press("app", "knob", "f2", "f1")
        for _ in range(31):
            screen.press("erase")
        screen.type("nnnn")
        screen.press("left", "left")
        for there, back in ((True, 0), (False, 4)):  # between two of them, and before the first one
            screen.press(*["left"] * back)
            on = screen.picture()
            screen.passes(500)
            off = screen.picture()
            box = (40, 122, 300, 162)
            cursor = s.difference(on.crop(box), off.crop(box))
            letters = max((on, off), key=lambda one: one.getpixel((41 + cursor[0], 129)) == one.getpixel((300, 129)))
            ground = letters.getpixel((300, 124))
            empty = [all(far(letters.getpixel((x, y)), ground) < 200 for y in range(122, 162)) for x in range(40, 300)]
            before = next(n for n in range(20) if not empty[cursor[0] - 1 - n] or cursor[0] - 1 - n == 0)
            after = next(n for n in range(20) if not empty[cursor[2] + n])
            self.assertTrue(all(empty[cursor[0]:cursor[2]]), "no letter under it")
            self.assertGreaterEqual(after, 1)
            if there:
                self.assertLessEqual(abs(before - after), 1, (before, after))

    @in_every_theme()
    def test_the_number_the_cursor_and_the_unit_are_in_the_middle(self, theme, screen):
        for down in (True, False):
            screen.tell("Radio", "mic_key", {"key": "f_inp", "down": down})
        for typed in ("7.0", "74123", "6070"):
            screen.type(typed)
            screen.passes(1000)
            self.even(screen.picture(), (150, 155, 650, 217), 2.5, weakest=.5)
            for _ in range(9):
                screen.press("erase")

    @in_every_theme({"display.last_app": "settings"})
    def test_an_icon_and_its_words_are_in_the_middle_of_a_button(self, theme, screen):
        settings_world.begin(screen)
        screen.press("app", "knob")
        picture = screen.picture()
        for i in range(5):  # the pages
            self.even(picture, (8 + 160 * i, 432, 152 + 160 * i, 474), 2.2, picture.getpixel((8 + 160 * i, 453)), .5)
        Rows(screen).open("display.waterfall_menu")
        self.even(screen.picture(), (8, 432, 152, 474), 2.2, weakest=.5)  # "< Back"

    def test_letters_of_whole_dots_stay_apart(self):
        """In 1-bit there is nothing softer than a dot between them, so they never stand two dots closer."""
        with s.Screen(PROGRAM, settings={"display.theme": "1bit"}) as screen:
            screen.tell("Sound", "messages", MESSAGES)
            screen.hold("msg")
            screen.press("f4")
            picture = screen.picture()
            ground = picture.getpixel((20, 230))
            columns = [any(picture.getpixel((x, y)) != ground for y in range(234, 266)) for x in range(100, 358)]
            letters = sum(now and not before for before, now in zip([False, *columns], columns))
            self.assertEqual(letters, len("UR599599TODEN0CALLK"))

    @in_every_theme()
    def test_the_longest_name_of_a_button_is_whole(self, theme, screen):
        screen.press("dfn")
        name = screen.picture().crop((4, 432, 156, 450))  # "Noise reduction"
        columns, _ = strengths(name, (0, 0, *name.size))
        end = max(x for x, one in enumerate(columns) if one > .3) + 1
        above, _ = above_and_below(name, (end - 6, 0, end, 18))
        self.assertLess(above, 12, "it ends in a letter, and not in the dots of words that are cut")


if __name__ == "__main__":
    unittest.main()
