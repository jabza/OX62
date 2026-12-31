#!/usr/bin/env python3
"""Broadcasts, Logbook, Settings and the first switch-on are neat to the dot, in all three themes: columns don't run
into each other or cut what they are made for, and what belongs together has the same space around it.

    neat_apps_test.py DISPLAY [TEST]..."""

import contextlib
import copy
import unittest

import logbook_pictures
import logbook_world
import screen as s
import settings_pictures
import settings_world
from neat_test import PROGRAM, THEMES, far, runs

LONG = "W" * 40
FLAG = 18  # dots wide, with its frame


def drawn(picture, box, least=150):
    """What is drawn inside box (left, top, right, bottom), as such a box, or None. least: how far a dot is from the
    ground before it counts. The soft edges of letters don't."""
    part = picture.crop(box)
    ground = max(part.getcolors(part.width * part.height))[1]
    dots = [(x, y) for x in range(part.width) for y in range(part.height) if far(part.getpixel((x, y)), ground) > least]
    if not dots:
        return None
    (left, right), (top, bottom) = ((min(ones), max(ones) + 1) for ones in zip(*dots))
    return box[0] + left, box[1] + top, box[0] + right, box[1] + bottom


def in_every_theme(opened, **more):
    """The test is given a theme and a screen as `opened` makes it, three times."""
    def with_them(test):
        def run(self):
            for theme in THEMES:
                with self.subTest(theme=theme), opened(theme, **more) as screen:
                    test(self, theme, screen)
        run.__doc__ = test.__doc__
        return run
    return with_them


@contextlib.contextmanager
def broadcasts(theme):
    with s.Screen(PROGRAM, settings={"display.theme": theme, "display.last_app": "broadcasts"}) as screen:
        screen.press("app", "knob", "f1")  # Global
        yield screen


@contextlib.contextmanager
def logbook(theme):
    on = {f"logbook.{site}.on": True for site in ("lotw", "qrz", "eqsl", "clublog")}
    with s.Screen(PROGRAM, settings={"display.theme": theme, "display.last_app": "logbook", **on}) as screen:
        logbook_world.join(screen)
        screen.press("app", "knob")
        yield screen


@contextlib.contextmanager
def settings(theme):
    with s.Screen(PROGRAM, settings={"display.theme": theme, "display.last_app": "settings"}) as screen:
        settings_world.begin(screen)
        yield screen


@contextlib.contextmanager
def first(theme, web=False):
    given = {"display.theme": theme, "system.setup_done": False, "me.call": "N0CALL", "me.grid": "IO91WM"}
    with s.Screen(PROGRAM, settings=given, data=settings_world.everything_built() if web else None) as screen:
        settings_world.begin(screen)
        yield screen


class Neat(unittest.TestCase):
    def blocks(self, picture, box, apart=7):
        """The words in a row of a list, each as its first dot and the one after its last. Letters of one word are
        nearer to each other than `apart`."""
        part = picture.crop(box)
        ground = max(part.getcolors(part.width * part.height))[1]
        ink = [any(far(part.getpixel((x, y)), ground) > 150 for y in range(part.height)) for x in range(part.width)]
        out = []
        for start, end in runs(ink, False):
            if out and box[0] + start - out[-1][1] < apart:
                out[-1] = (out[-1][0], box[0] + end)
            else:
                out.append((box[0] + start, box[0] + end))
        return out

    def flags(self, picture, left, right, foot=383):
        """Where a flag's frame begins, as (x, y): 18 dots of one colour above, and the same below them."""
        dots, out = picture.load(), []
        for y in range(174, foot - 13):
            for x in range(left, right - FLAG):
                upper = {dots[at, y] for at in range(x, x + FLAG)}
                if len(upper) == 1 and dots[x - 1, y] not in upper and dots[x + FLAG, y] not in upper and \
                        {dots[at, y + 13] for at in range(x, x + FLAG)} == upper == \
                        {dots[x, at] for at in range(y, y + 14)} == {dots[x + FLAG - 1, at] for at in range(y, y + 14)}:
                    out.append((x, y))
        return out

    def last_letter_shows(self, screen, box, words):
        """Words that differ in their last letter look different in the box, so they aren't cut there."""
        pictures = []
        for last in ("A", "B"):
            words(last)
            screen.rest()
            pictures.append(screen.picture().crop(box))
        self.assertIsNotNone(s.difference(*pictures), "what is at the end can't be read")

    def even(self, first, second, most=1):
        self.assertLessEqual(abs(first - second), most, (first, second))


class Broadcasts(Neat):
    @in_every_theme(broadcasts)
    def test_special_has_room_between_its_columns(self, theme, screen):
        stations = screen.services["Stations"]
        for one in stations.world.known["special"]:
            one.update(name=LONG)
            for f in one["freqs"]:
                f.update(hz=11_616_500, mode="usb")
        stations.news("special")
        screen.press("f1", "f1")
        screen.turn("outer", 6)
        for row in (173, 202, 231):
            words = self.blocks(screen.picture(), (196, row + 2, 742, row + 27))
            name, frequency, unit, mode = words[:4]
            self.assertGreaterEqual(frequency[0] - name[1], 8, words)
            self.assertLessEqual(mode[0] - unit[1], 13, words)

    @in_every_theme(broadcasts)
    def test_words_have_the_place_of_days_that_are_not_there(self, theme, screen):
        stations = screen.services["Stations"]
        station = copy.deepcopy(next(one for one in stations.world.stations if sum(f["on"] for f in one["freqs"]) > 1))
        stations.world.stations = [station]
        starts = []
        for days in ("Sa", None):
            for f in station["freqs"]:
                f.update(start=0, stop=1430, lang=LONG)
                f.pop("days", None)
                if days:
                    f["days"] = days
            stations.news("global", "station")
            if not starts:
                screen.press("f3")
            screen.rest()
            words = self.blocks(screen.picture(), (322, 206, 684, 230))  # of a row that isn't the chosen one
            starts.append(words[-1][0])
        self.assertGreater(starts[0] - starts[1], 90, starts)
        self.assertLess(starts[1], 335)

    @in_every_theme(broadcasts)
    def test_a_name_with_a_dot_at_its_end_gets_no_second_one(self, theme, screen):
        stations = screen.services["Stations"]
        station = stations.world.stations[0]
        status = []
        for name in ("Merseyland Alternative Radio", "Merseyland Alternative Radio."):
            stations.world.stations = [{**station, "name": name}]
            stations.news("global")
            screen.rest()
            status.append(screen.picture().crop((14, 386, 786, 424)))
        self.assertIsNone(s.difference(*status))

    @in_every_theme(broadcasts)
    def test_frequencies_for_aircraft_stand_under_each_other(self, theme, screen):
        """5640 kHz and 11378 kHz end at the same dot."""
        screen.press("f1", "f1", "f1")  # Countries, Special, Aircraft
        picture = screen.picture()
        ends = [drawn(picture, (18, 173 + row * 30 + 4, 200, 173 + row * 30 + 26))[2] for row in (3, 4, 5, 6)]
        self.assertLessEqual(max(ends) - min(ends), 1, ends)


class Flags(Neat):
    def beside(self, picture, left, right, name_to):
        """How far each flag is from the name after it."""
        out = []
        for x, y in self.flags(picture, left, right):
            # In 1-bit there is a white dot around it, which only shows in the chosen row.
            words = self.blocks(picture, (x + FLAG + 1, y - 4, name_to, y + 17))
            out.append(words[0][0] - x - FLAG)
        return out

    @in_every_theme(broadcasts)
    def test_in_broadcasts(self, theme, screen):
        """Its frame shows how large it is, and the name is always equally far from it."""
        for name, column in (("Global", (590, 640, 764)), ("Countries", (20, 70, 300))):
            picture = screen.picture()
            gaps = self.beside(picture, *column)
            self.assertGreaterEqual(len(gaps), 3, name)
            self.assertTrue(all(8 <= gap <= 12 for gap in gaps), (name, gaps))
            screen.press("f1")

    @in_every_theme(logbook)
    def test_in_the_logbook(self, theme, screen):
        for name in ("Contacts", "Heard"):
            gaps = self.beside(screen.picture(), 480, 520, 664)
            self.assertGreaterEqual(len(gaps), 5, name)
            self.assertTrue(all(8 <= gap <= 12 for gap in gaps), (name, gaps))
            screen.press("f1")


class Logbook(Neat):
    @in_every_theme(logbook)
    def test_the_longest_callsign_band_and_mode_are_whole(self, theme, screen):
        book = screen.services["Logbook"]

        def says(last):
            for one in book.contacts[1], book.heard[1]:
                one.update(call="VP2E/N0CAL" + last, band="23c" + "mn"["AB".index(last)])
                one["mode_name" if "mode_name" in one else "mode"] = "PSK12" + "56"["AB".index(last)]
            book.news("contacts", "heard")
        for _ in ("Contacts", "Heard"):
            for left, right in ((150, 280), (280, 336), (336, 410)):
                self.last_letter_shows(screen, (left, 204, right, 232), says)
            screen.press("f1")

    @in_every_theme(logbook)
    def test_a_recording_can_be_hours_long(self, theme, screen):
        screen.press("f1", "f1")
        one = {**logbook_world.RECORDINGS[0], "mode": "usb-d", "seconds": 35999.0, "name": ""}
        screen.tell("Sound", "recordings", [{**one, "file": f"{i}.wav"} for i in range(3)])
        words = self.blocks(screen.picture(), (310, 206, 455, 230))
        self.assertEqual(len(words), 2, words)
        self.assertGreaterEqual(words[1][0] - words[0][1], 10, words)

    @in_every_theme(logbook)
    def test_no_headings_over_an_empty_list(self, theme, screen):
        book = screen.services["Logbook"]
        book.contacts, book.heard = [], []
        book.news("contacts", "heard")
        screen.tell("Sound", "recordings", [])
        for name in ("Contacts", "Heard", "Recordings"):
            screen.rest()
            self.assertIsNone(drawn(screen.picture(), (14, 154, 786, 170)), name)
            screen.press("f1")

    @in_every_theme(logbook)
    def test_what_is_beside_the_map_has_the_same_space_above_and_below(self, theme, screen):
        for _ in ("Contacts", "Heard"):
            screen.press("f2")
            left, top, _, bottom = drawn(screen.picture(), (450, 176, 782, 380))
            self.even(top - 173, 383 - bottom, 4)
            self.even(left - 446, 10, 2)
            screen.press("f1")

    @in_every_theme(logbook)
    def test_the_longest_country_is_whole_beside_the_map(self, theme, screen):
        book = screen.services["Logbook"]
        place = next(i for i, one in enumerate(logbook_world.STATIONS) if one[0] == book.contacts[0]["call"])
        was = logbook_world.STATIONS[place]

        def says(last):
            country = "Saint Vincent and the Grenadine" + last
            logbook_world.STATIONS[place] = (was[0], was[1], country, was[3], was[4], with_grid)
            book.news("contacts_map")
        try:
            screen.press("f2")
            for with_grid in (False, True):
                self.last_letter_shows(screen, (450, 176, 784, 382), says)
        finally:
            logbook_world.STATIONS[place] = was

    @in_every_theme(logbook)
    def test_the_line_beside_a_picture_touches_the_rows(self, theme, screen):
        screen.press("f1", "f1", "f1")
        file = str(logbook_pictures.received(screen.root))
        screen.services["Digital"].tell("pictures", [
            {"file": f"{i}.png", "path": file, "time": logbook_world.utc("2026-12-30 13:51") - i, "hz": 1_296_230_000 + i % 2 * 10_000,
             "kind": "Robot 36", "name": "", "bytes": 60_000} for i in range(4)])
        screen.passes(50)
        picture = screen.picture()
        row = [picture.getpixel((x, 180)) for x in range(302, 312)]
        self.assertNotEqual(row[1], row[0], "the line")
        self.assertNotEqual(row[2], row[0], "the chosen row right beside it")
        # The last figure of the longest frequency: 1296.23 and 1296.24.
        self.assertIsNotNone(s.difference(picture.crop((440, 208, 570, 230)), picture.crop((440, 238, 570, 260))))

    @in_every_theme(logbook)
    def test_what_a_site_says_is_whole_on_its_own_page(self, theme, screen):
        """With one letter more it goes on a letter further."""
        screen.press("f4")
        screen.turn("outer", 2)
        screen.press("knob")
        ends = []
        for message in ("That password isn't righ.", "That password isn't right."):
            screen.services["Online"].tell("sites", {"syncing": False, "synced": None, "sites": [
                {"site": "eqsl", "state": "refused", "message": message, "fetched": settings_world.NOW - settings_world.DAY}]})
            screen.rest()
            ends.append(drawn(screen.picture(), (14, 390, 696, 424))[2])
        self.assertGreater(ends[1] - ends[0], 3, ends)


class Settings(Neat):
    def same(self, picture, x, y, right, down):
        """How many dots there are that way before the colour changes."""
        first, count = picture.getpixel((x, y)), 0
        while picture.getpixel((x + count * right, y + count * down)) == first:
            count += 1
        return count

    @in_every_theme(settings)
    def test_the_version_in_a_backup_is_whole(self, theme, screen):
        files = copy.deepcopy(screen.services["System"].looks["backups"]["files"])
        settings_pictures.Rows(screen).open("system.backup", "system.backup_restore", press=True)

        def says(last):
            files[1]["version"] = "10.12.1" + str("AB".index(last))
            screen.tell("System", "backups", files=files)
        self.last_letter_shows(screen, (200, 143, 330, 170), says)

    @in_every_theme(settings)
    def test_the_mark_beside_a_long_list_ends_with_its_last_row(self, theme, screen):
        settings_world.add_licences(screen)
        settings_pictures.Rows(screen).open("system.about", "system.licences", press=True)
        screen.turn("outer", 300)
        self.assertIsNone(drawn(screen.picture(), (2, 412, 798, 427), 30))

    @in_every_theme(settings)
    def test_the_help_beside_a_long_path_is_whole(self, theme, screen):
        """It is the same there as beside the shorter path one page back."""
        settings_pictures.Rows(screen).open("system.language_menu", "system.keyboard")
        before = screen.picture()
        help_box = (drawn(before, (430, 76, 790, 100))[0], 76, 790, 100)
        screen.press("knob")
        self.assertIsNone(s.difference(before.crop(help_box), screen.picture().crop(help_box)))

    @in_every_theme(settings)
    def test_the_hotspots_code_is_as_far_from_three_edges(self, theme, screen):
        for name in ("x6200", "A name that needs a larger code"):
            screen.services["System"].does["hotspot_show"] = {
                "name": name, "password": "12345678", "address": "", "square_code": f"WIFI:T:WPA;S:{name};P:12345678;;"}
            settings_pictures.Rows(screen).open("hotspot.on", "hotspot.square_code", press=True)
            picture = screen.picture()
            dots = {(0, 0, 0) if theme == "1bit" else (255, 255, 255)}  # paper is white, so its edge isn't there in 1-bit
            code = [(x, y) for x in range(430, 670) for y in range(156, 388) if picture.getpixel((x, y)) in dots]
            (left, right), (top, bottom) = ((min(ones), max(ones)) for ones in zip(*code))
            self.assertEqual(right - left, bottom - top)
            middle = ((left + right) // 2, (top + bottom) // 2)
            free = {self.same(picture, middle[0], top - 1, 0, -1), self.same(picture, middle[0], bottom + 1, 0, 1),
                    self.same(picture, right + 1, middle[1], 1, 0)}
            self.assertEqual(len(free), 1, (name, free))
            screen.press("gen")


class FirstSwitchOn(Neat):
    @in_every_theme(first)
    def test_the_rows_of_networks_have_the_same_edges(self, theme, screen):
        screen.tell("System", "wifi_networks", [
            {"name": name, "bars": 3, "locked": locked, "can_join": True, "saved": False, "joined": False}
            for name, locked in (("Home", True), ("Here", False), ("Hotel", True))])
        picture = screen.picture()
        names, ends, icons = [drawn(picture, (92, 110, 760, 142))[0]], [], [drawn(picture, (40, 110, 92, 176))]
        for y in (191, 256, 321):
            names.append(drawn(picture, (92, y + 5, 320, y + 50))[0])
            ends.append(drawn(picture, (700, y + 5, 764, y + 50))[2])
            icons.append(drawn(picture, (40, y + 5, 92, y + 50)))
        self.assertLessEqual(max(names) - min(names), 2, names)
        self.assertLessEqual(max(ends) - min(ends), 2, ends)
        middles = [(left + right) / 2 for left, _, right, _ in icons]
        self.assertLessEqual(max(middles) - min(middles), 1, middles)
        self.even(min(icon[0] for icon in icons) - 32, 768 - max(ends), 4)

    @in_every_theme(first)
    def test_ready_is_in_the_middle(self, theme, screen):
        self.ready(screen)

    @in_every_theme(first, web=True)
    def test_ready_is_in_the_middle_with_more_lines(self, theme, screen):
        screen.tell("System", "clock", set_by="")
        self.ready(screen)

    def ready(self, screen):
        for _ in range(3):
            screen.press("f4")
        _, top, _, bottom = drawn(screen.picture(), (100, 2, 700, 426))
        self.even(top, 428 - bottom, 3)


if __name__ == "__main__":
    unittest.main()
