#!/usr/bin/env python3
"""What the eye finds in a picture and no other test looks for: things that go away in their ground, stand off their
line, or are said twice. In all three themes.

    look_test.py DISPLAY [TEST]..."""

import sys
import unittest

import logbook_world
import screen as s
import settings_world as world

PROGRAM = sys.argv.pop(1)
THEMES = ("matrix", "xiegu", "1bit")


def contrast(one, other):
    """From 1 to 21, as in the design's table: 4.5 is enough for letters, 3 for marks."""
    def light(colour):
        parts = [(c / 255) / 12.92 if c / 255 <= .04045 else ((c / 255 + .055) / 1.055) ** 2.4 for c in colour]
        return .2126 * parts[0] + .7152 * parts[1] + .0722 * parts[2]
    dark, bright = sorted((light(one), light(other)))
    return (bright + .05) / (dark + .05)


def colours(picture, box):
    """The one most of it has first."""
    return [colour for _, colour in sorted(picture.crop(box).getcolors(10_000), reverse=True)]


def in_every_theme(app="settings"):
    """The test is given a screen with that app open, three times."""
    def with_them(test):
        def run(self):
            for theme in THEMES:
                settings = {"display.theme": theme, "display.last_app": app, "web.on": True, "mcp.on": True,
                            "bluetooth.on": True}
                with self.subTest(theme=theme), s.Screen(PROGRAM, settings=settings,
                                                         data=world.everything_built()) as screen:
                    if app == "settings":
                        world.begin(screen)
                    screen.press("app", "knob")
                    test(self, screen)
        return run
    return with_them


def open_row(screen, page, row, inside=None):
    screen.press("gen", "app", "knob", f"f{page}")
    screen.turn("outer", row)
    screen.press("knob")
    if inside is not None:
        screen.turn("outer", inside)
        screen.press("knob")


class Look(unittest.TestCase):
    @in_every_theme("broadcasts")
    def test_the_scroll_mark_is_seen_on_the_chosen_row(self, screen):
        screen.services["Stations"].world.many = 50
        screen.press("f1")
        for chosen in (True, False):
            picture = screen.picture()
            row, mark = picture.getpixel((770, 180)), picture.getpixel((775, 180))
            self.assertGreater(contrast(mark, row), 3, "on the chosen row" if chosen else "on another one")
            screen.turn("outer", 1)

    @in_every_theme()
    def test_bars_not_reached_are_seen_on_the_chosen_row(self, screen):
        open_row(screen, 4, 0, 1)
        for row in range(1, 4):
            screen.turn("outer", 1)
            picture = screen.picture()
            foot = 134 + 30 * row  # Garden has three bars, Cafe one and Office two: none has the fourth
            self.assertGreater(contrast(picture.getpixel((330, foot)), picture.getpixel((325, foot))), 2, row)

    @in_every_theme()
    def test_words_can_be_read_while_a_button_is_held(self, screen):
        open_row(screen, 5, 8, 2)
        words = (670, 440, 772, 466)
        before = screen.picture()
        screen.down("f5")
        screen.passes(2900)
        held = screen.picture()
        self.assertIsNone(s.difference(before.crop(words), held.crop(words)), "nothing comes under the words")
        ground, *letters = colours(held, words)
        self.assertGreater(max(contrast(ground, dot) for dot in letters), 4.5)
        foot = (640, 466, 800, 480)
        self.assertIsNotNone(s.difference(before.crop(foot), held.crop(foot)), "it fills")
        screen.up("f5")

    @in_every_theme()
    def test_the_square_code_stands_as_far_from_the_edge_as_the_words(self, screen):
        screen.services["System"].does["hotspot_show"] = {
            "name": "x6200", "password": "correct horse", "address": "http://10.62.0.1",
            "square_code": "WIFI:T:WPA;S:x6200;P:correct horse;;"}
        open_row(screen, 4, 1, 3)
        picture = screen.picture()
        black = [x for x in range(440, 679) for y in range(160, 380) if picture.getpixel((x, y)) == (0, 0, 0)]
        self.assertTrue(black)
        self.assertEqual(max(black), 679 - 26 - 4 * 5, "with four white dots of 5 around it")

    @in_every_theme()
    def test_letters_the_fonts_do_not_have_are_no_boxes(self, screen):
        open_row(screen, 4, 0, 1)
        pictures = []
        for name in ("Łódź, Żywiec – Đurđa’s “Café”", "Lódz, Zywiec - Durda's \"Café\""):
            screen.services["System"].tell("wifi_networks", [{**world.NETWORKS[1], "name": name}])
            screen.rest()
            pictures.append(screen.picture())
        self.assertIsNone(s.difference(*pictures))

    @in_every_theme()
    def test_an_empty_list_is_not_explained_twice(self, screen):
        help_words = (440, 74, 800, 100)
        for page, row, inside, empty in ((4, 3, 2, lambda: None),
                                         (4, 5, 3, lambda: screen.services["Web"].tell("devices", [])),
                                         (4, 6, 2, lambda: screen.services["Mcp"].tell("history", []))):
            open_row(screen, page, row, inside)
            empty()
            screen.rest()
            self.assertEqual(len(colours(screen.picture(), help_words)), 1, (page, row, inside))

    @in_every_theme()
    def test_only_off_and_none_are_quiet(self, screen):
        def ink(box):
            ground, *letters = colours(screen.picture(), box)
            return max(letters, key=lambda colour: contrast(ground, colour))
        screen.press("f5")
        off, two_days_ago = (330, 222, 388, 250), (640, 252, 758, 280)
        quiet, usual = ink(off), ink(two_days_ago)
        value = (670, 236, 784, 262)
        open_row(screen, 3, 5)
        self.assertEqual(ink(value), quiet, "Zoom in on Morse: Off, which is 1")
        open_row(screen, 5, 1)
        self.assertEqual(ink(value), usual, "Time server: Automatic, which is nothing at all")

    @in_every_theme()
    def test_the_question_is_a_sentence_and_the_help_is_not(self, screen):
        for row, inside, name, after in ((5, 3, "Phone", "It needs a new code to get back in"),
                                         (6, 1, "Laptop", "Its key stops working at once")):
            open_row(screen, 4, row, inside)
            help_line = screen.picture().crop((440, 74, 800, 100))
            ground = colours(help_line, (0, 0, 360, 26))[0]
            inked = [x for x in range(360) if any(help_line.getpixel((x, y)) != ground for y in range(14))]
            self.assertGreater(max(inked), 786 - 440 - 4, "a full stop at its end has nothing in its upper half")
            screen.press("f3")
            screen.says(f'Remove "{name}"? | {after}.')
            screen.press("f1")

    @in_every_theme("memories")
    def test_the_longest_name_is_said_in_the_same_words(self, screen):
        help_line = (500, 80, 780, 104)
        screen.press("f2", "f1")
        of_a_memory = screen.picture().crop(help_line)
        logbook_world.join(screen)
        screen.press("gen", "app")
        screen.turn("outer", 1)
        screen.press("knob", "f1", "f1", "f2", "f3")  # the name of a recording
        of_a_recording = screen.picture().crop(help_line)
        self.assertGreater(len(of_a_memory.getcolors(10_000)), 1)
        self.assertIsNone(s.difference(of_a_memory, of_a_recording))


if __name__ == "__main__":
    unittest.main()
