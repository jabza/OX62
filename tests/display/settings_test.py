#!/usr/bin/env python3
"""Settings, the cards for what System is busy with, and the first switch-on: settings_test.py DISPLAY PARTS [TEST]..."""

import unittest

import screen as s
import settings_world as world
from PIL import Image
from pretend import wait_for
from screen_test import Test

ROWS = world.ROWS
PAGES = tuple(world.ORDER)

LONG_ROW = {"name": "N" * 5000, "bars": 99, "locked": "x", "time": -(2**62), "last_used": 2**62, "connected": 7,
            "value": "\u0000", "label": "\t\n\u00e9" * 500, "why": "W" * 9000}
JUNK = [None, 7, "text", [], {}, [None, 7, "x", {}, []], {"job": 7, "devices": "x", "found": {}, "files": [None, 1, {}]},
        {"state": "?" * 5000, "name": "N" * 5000, "address": 7, "cable": "yes", "bars": -9, "ready": [], "restart": {},
         "checked": -1e300, "job": {"what": "button", "until": 1e300, "percent": 10**9, "left_s": -5, "step": []},
         "result": 1, "celsius": 1e308, "free_bytes": -1, "files": [{"time": 1e18, "contents": 7, "bytes": "x"}],
         "devices": [{"name": 7, "battery_percent": 1e9, "connected": "x"}], "made_time": -(2**60)},
        [LONG_ROW] * 12 + [{**LONG_ROW, "name": "N", "label": "\t", "why": "W"}] * 300]


def names(rows):
    for row in rows:
        yield row
        yield from names(row.get("inside", []))


def visit(screen, everything):
    """Every row of every page: turned, pressed, looked at inside, and left again. Not waiting for each answer is much
    quicker, and a person doesn't either."""
    for number, page in enumerate(PAGES, 1):
        for i in range(len(world.rows_on(page, everything))):
            for line in ("press gen", "press app", "press knob", f"press f{number}", f"turn outer {i}", "turn inner 1",
                         "press knob", "picture inside", "turn outer 1", "turn inner 1", "press f3", "picture further",
                         "press f1", "press f1"):
                screen.do(line)
            screen.rest()


class Settings(Test):
    options = {"settings": {"display.last_app": "settings", "me.call": "N0CALL", "me.grid": "IO91WM", "transmit.rx_only": True}}
    page_name, everything = "Radio", False

    def setUp(self):
        super().setUp()
        world.begin(self.screen)
        self.screen.press("app", "knob")
        if self.page_name != "Radio":
            self.go(self.page_name)
        self.screen.asks()

    def go(self, page, row=None):
        """To a page of Settings from anywhere, and to one of its rows."""
        self.screen.press("gen", "app", "knob", f"f{PAGES.index(page) + 1}")
        if row:
            self.screen.turn("outer", [name for name, *_ in world.rows_on(page, self.everything)].index(row))
        self.screen.asks()

    def open(self, page, row, inside=0):
        """What is inside a row, and there the row that is so many further."""
        self.go(page, row)
        self.screen.press("knob")
        self.screen.turn("outer", inside)
        self.asked()

    def place(self, row, inside):
        """How far that is from the first row inside."""
        return world.place(row, inside, self.everything)

    def setting(self, **values):
        """Somebody else changes a setting: the web page."""
        self.screen.tell("Settings", "settings", **{name.replace("__", "."): value for name, value in values.items()})

    def now(self, name):
        return self.screen.services["Settings"].looks["settings"][name]

    def says(self, words=""):
        self.screen.says(words)


class Pages(Settings):
    def test_every_row_is_where_the_design_has_it(self):
        for page in PAGES:
            self.go(page)
            for i, (name, clicks, value) in enumerate(world.rows_on(page, self.everything)):
                with self.subTest(name):
                    if i:
                        self.screen.turn("outer", 1)
                    self.screen.passes(100)  # or it's turned fast, and goes five steps
                    self.screen.turn("inner", clicks)
                    if value is None:
                        self.asked()
                    elif isinstance(value, tuple):
                        self.asked(("change", *value[1:]))
                    else:
                        self.asked(("change", "set", {name: value}))
            self.screen.turn("outer", 1)  # it stops at the end
            self.screen.turn("inner", 1)
            self.screen.asks()

    def test_the_file_has_no_row_that_this_test_does_not_know(self):
        on_pages = {page: {row["name"] for row in ROWS if row.get("page") == page} - world.SOMETIMES for page in PAGES}
        self.assertEqual(on_pages, {page: {name for name, *_ in rows} for page, rows in world.ORDER.items()})

    def test_everything_inside_fits_on_the_screen(self):
        for row in names(ROWS):
            inside = row.get("inside", [])
            modes = {mode for one in inside for mode in one.get("modes", [])} or {""}
            for tab in {one.get("tab", "") for one in inside}:
                for mode in modes:
                    shown = [one for one in inside if one.get("tab", "") == tab and mode in one.get("modes", [mode])]
                    self.assertLessEqual(len(shown), 10, (row["name"], tab, mode))

    def test_the_last_page_is_kept(self):
        self.screen.press("f3")
        self.asked(("change", "set", {"display.settings_page": "Display"}))
        self.screen.press("gen", "app", "knob")
        self.screen.asks()
        self.screen.turn("inner", 1)
        self.asked(("change", "set", {"display.brightness": 75}))

    def test_a_press_does_what_the_row_is_for(self):
        self.go("Radio")
        self.screen.press("knob")
        self.screen.press("knob")  # two choices: back at the first
        self.asked(("change", "set", {"radio.band_buttons": "all"}), ("change", "set", {"radio.band_buttons": "ham"}))
        self.go("Transmit", "transmit.split")
        self.screen.press("knob", "knob")
        self.asked(("change", "set", {"transmit.split": True}), ("change", "set", {"transmit.split": False}))
        self.go("Display")
        self.screen.press("knob")  # a slider has nothing to press
        self.asked()

    def test_the_ring_stops_at_the_ends_and_goes_faster_when_turned_fast(self):
        self.go("Display")
        self.screen.turn("inner", 50)
        self.asked(("change", "set", {"display.brightness": 100}))
        self.screen.turn("inner", 3)
        self.asked()
        self.screen.turn("inner", -99)
        self.asked(("change", "set", {"display.brightness": 5}))
        self.go("Transmit", "transmit.talk")
        self.screen.turn("inner", -1)
        self.asked()

    def test_somebody_else_changes_it_while_you_look(self):
        """The web page: the row on the screen is right at once, and what the ring does begins there."""
        self.go("Display")
        before = self.screen.picture()
        self.setting(display__brightness=30)
        after = self.screen.picture()
        self.assertFalse(self.same(before, after, (12, 92, 394, 148)))
        self.assertTrue(self.same(before, after, (406, 68, 788, 420)))  # and nothing else moved
        self.screen.turn("inner", 1)
        self.asked(("change", "set", {"display.brightness": 35}))

    def test_a_refusal_puts_it_back_and_is_shown_as_it_is(self):
        self.go("Display")
        before = self.screen.picture("before")
        self.screen.services["Settings"].refuses["set"] = "Brightness is broken today."
        self.screen.turn("inner", 1)
        self.says("Brightness is broken today.")
        self.screen.passes(10_000)
        self.assertTrue(self.same(before, self.screen.picture("after"), (0, 66, 800, 480)))

    def test_the_theme_changes_under_your_hands(self):
        self.go("Display", "display.theme")
        for theme in ("xiegu", "1bit"):
            self.screen.turn("inner", 1)
            self.asked(("change", "set", {"display.theme": theme}))
        self.assertEqual(self.screen.picture().getpixel((790, 300)), self.screen.picture().getpixel((5, 300)))

    def test_no_words_run_out_of_the_rows(self):
        """The longest things people and services can put there."""
        self.setting(me__call="W" * 11, network__name="w" * 63)
        self.screen.tell("System", "network", name="W" * 32, address="192.168.100.200")
        self.screen.tell("System", "bluetooth", devices=[{**world.DEVICES[0], "name": "W" * 248}])
        for page in PAGES:
            self.go(page)
            picture = self.screen.picture(f"long-{page}")
            empty = picture.getpixel((400, 300))
            for y in range(70, 420):  # between the columns, and right of the second
                self.assertEqual(picture.getpixel((400, y)), empty, (page, y))
                self.assertEqual(picture.getpixel((796, y)), empty, (page, y))


class Inside(Settings):
    def test_default_and_undo(self):
        self.setting(radio__agc_hang=1000, radio__agc_slope_db=9)
        self.open("Radio", "radio.agc_fine")
        self.screen.press("f5")
        self.asked(("change", "set", {"radio.agc_hang": 0, "radio.agc_slope_db": 6}))
        self.screen.press("f5")
        self.asked(("change", "set", {"radio.agc_hang": 1000, "radio.agc_slope_db": 9}))
        # After a change of your own there's nothing to undo any more: it's Default again.
        self.screen.press("f5")
        self.screen.turn("inner", 1)
        self.screen.asks()
        self.screen.press("f5")
        self.asked(("change", "set", {"radio.agc_hang": 0}))
        self.screen.press("f1", "knob")
        self.screen.press("f5")  # and after leaving, too
        self.asked()
        self.says("Nothing was changed here.")

    def test_nothing_to_put_back(self):
        self.open("Radio", "radio.agc_fine")
        self.screen.press("f5")
        self.asked()
        self.says("Nothing was changed here.")

    def test_default_leaves_the_switch_of_the_page_alone(self):
        """It's another setting's row, shown again: only what is really inside goes back."""
        self.setting(transmit__vox=True, transmit__vox_sensitivity=80)
        self.open("Transmit", "transmit.vox")
        self.screen.press("f5")
        self.asked(("change", "set", {"transmit.vox_sensitivity": 50}))

    def test_tabs(self):
        self.open("Display", "display.waterfall_menu")
        flat = self.screen.picture("2d")
        self.screen.press("f4")
        self.assertFalse(self.same(flat, self.screen.picture("3d"), (0, 110, 800, 420)))
        self.screen.press("f2")
        self.assertTrue(self.same(flat, self.screen.picture("2d")))
        self.asked()

    def test_filters_follow_the_mode(self):
        self.screen.tell("Radio", "state", mode="usb")
        self.open("Radio", "filter.menu")
        self.screen.turn("inner", 1)
        self.asked(("change", "set", {"filter.voice.1.low_hz": 150}))
        self.screen.tell("Radio", "state", mode="cw")
        self.screen.turn("inner", 1)
        self.asked(("change", "set", {"filter.morse.1.width_hz": 550}))

    def test_two_edges_never_cross(self):
        self.screen.tell("Radio", "state", mode="usb")
        self.open("Radio", "filter.menu")
        self.screen.turn("inner", 500)
        self.asked(("change", "set", {"filter.voice.1.low_hz": 2550}))
        self.screen.turn("outer", 1)
        self.screen.turn("inner", -500)
        self.asked()
        self.assertEqual(self.now("filter.voice.1.high_hz"), 2600)

    def test_a_row_that_waits_for_another_one_says_so(self):
        self.setting(radio__notch_kind="auto")
        self.open("Radio", "radio.noise", 2)
        self.screen.turn("inner", 1)
        self.asked()
        self.says("Set Notch to By hand first.")
        self.setting(radio__notch_kind="hand")
        self.screen.passes(100)
        self.screen.turn("inner", 1)
        self.asked(("change", "set", {"radio.notch_hz": 1010}))

    def test_steps_of_a_tenth_stay_tenths(self):
        self.open("Transmit", "morse.menu", self.place("morse.menu", "morse.dash"))
        for _ in range(9):
            self.screen.turn("inner", 1)
        self.assertEqual([args["morse.dash"] for _, _, args in self.screen.asks()],
                         [3.1, 3.2, 3.3, 3.4, 3.5, 3.6, 3.7, 3.8, 3.9])

    def test_hold_key_opens_the_morse_key_and_back_returns(self):
        self.screen.press("gen")
        self.screen.hold("key")
        self.assertEqual(self.shown()["screen"], "settings")
        self.screen.asks()
        self.screen.press("f5")
        self.says("Nothing was changed here.")
        self.screen.press("f1")
        self.assertEqual(self.shown()["screen"], "main")

    def test_what_the_front_buttons_open_when_held(self):
        for key, page, row in [("key", "Transmit", "morse.menu"), ("dfn", "Radio", "radio.noise"),
                               ("dfl", "Radio", "filter.menu")]:
            with self.subTest(key):
                self.open(page, row)
                from_settings = self.screen.picture()
                self.screen.press("gen")
                self.screen.hold(key)
                self.assertTrue(self.same(from_settings, self.screen.picture()))
                self.screen.press("f1")
                self.assertEqual(self.shown()["screen"], "main")

    def test_typing_a_text(self):
        self.open("System", "me.call_menu")
        self.screen.press("knob")
        for _ in range(6):
            self.screen.press("erase")
        self.screen.type("n0call/p")
        self.screen.press("f5")
        self.asked(("change", "set", {"me.call": "N0CALL/P"}))

    def test_typing_a_frequency(self):
        self.open("Radio", "transverter.1.on", 1)
        self.screen.press("knob")
        self.screen.type("10501.")
        self.screen.press("f5")
        self.asked()
        self.says("From 0 to 10500 MHz.")
        self.screen.press("escape", "knob")
        self.screen.type("432.5")
        self.screen.press("f5")
        self.asked(("change", "set", {"transverter.1.from_hz": 432_500_000}))

    def test_a_long_list(self):
        """More than six choices open a list of their own, and there the inner ring goes by first letters."""
        self.open("Connect", "wifi.on", self.place("wifi.on", "wifi.country"))
        self.screen.press("knob")
        self.screen.turn("inner", 2)  # from Automatic to the A, the B
        self.screen.press("f3")
        self.asked(("change", "set", {"wifi.country": "BE"}))
        self.screen.press("knob")  # it opens at the one you have
        self.screen.turn("outer", 1)
        self.screen.press("knob")
        self.asked(("change", "set", {"wifi.country": "BR"}))


class AtTheRadio(Settings):
    """What lets the radio send more is changed there, and not from the Screen tab of the web page."""

    def test_rx_only(self):
        self.setting(transmit__rx_only=False)
        self.go("Transmit")
        self.page("change", "press", key="knob")  # on, from the page: that's allowed
        self.asked(("change", "set", {"transmit.rx_only": True, "user": "ox62-web"}))
        self.page("change", "press", key="knob")
        self.asked()
        self.says("Change this at the radio.")
        self.page("change", "turn", knob="inner", clicks=-1)
        self.asked()
        self.screen.press("knob")
        self.asked(("change", "set", {"transmit.rx_only": False}))

    def test_vox(self):
        """Once the page lets go of the radio, VOX sends what is said in the room."""
        self.open("Transmit", "transmit.vox")
        self.page("change", "press", key="knob")
        self.asked()
        self.says("Change this at the radio.")
        self.screen.press("knob")
        self.asked(("change", "set", {"transmit.vox": True}))

    def test_tx_allowed_vox_and_ssh(self):
        for page, row in (("Transmit", "transmit.allowed"), ("Transmit", "transmit.vox"), ("Connect", "system.ssh")):
            with self.subTest(row):
                self.go(page, row)
                self.page("change", "press", key="knob")
                self.page("change", "turn", knob="inner", clicks=1)
                self.asked()
                self.says("Change this at the radio.")

    def test_a_question_asked_at_the_radio_is_not_answered_from_the_page(self):
        for row in ("system.reset_settings", "system.reset_all"):
            with self.subTest(row):
                self.open("System", "system.reset", self.place("system.reset", row))
                self.screen.press("knob")
                for key in ("f5", "enter"):
                    self.page("change", "press", key=key)
                self.page("change", "press", key="f5", how="hold")
                self.asked()
                self.screen.press("gen")


class Reset(Settings):
    page_name = "System"

    def to(self, action):
        """To the row of the reset that does this."""
        self.open("System", "system.reset", self.place("system.reset", action))
        self.screen.press("knob")

    def test_everything_has_to_be_held(self):
        self.to("system.reset_all")
        self.screen.press("f5", "enter")
        self.asked()
        self.screen.down("f5")
        self.screen.passes(2900)
        self.screen.up("f5")
        self.asked()
        self.screen.passes(5000)
        self.asked()
        self.screen.down("f5")
        self.screen.passes(1500)
        half = self.screen.picture("half")
        self.screen.passes(1600)
        self.asked(("change", "factory_reset", {"everything": True}))
        self.screen.up("f5")
        self.asked()
        self.assertFalse(self.same(half, self.screen.picture("after"), (640, 430, 800, 480)))

    def test_cancel(self):
        self.to("system.reset_all")
        self.screen.down("f5")
        self.screen.passes(2000)
        self.screen.press("f1")
        self.screen.passes(5000)
        self.asked()
        self.says()

    def test_only_the_settings(self):
        self.to("system.reset_settings")
        self.screen.press("f5")
        self.asked(("change", "factory_reset", {"everything": False}))


class Lists(Settings):
    page_name = "Connect"

    def networks(self, further=0):
        self.open("Connect", "wifi.on", self.place("wifi.on", "wifi.networks"))
        self.screen.press("knob")
        self.asked(("listen", "wifi_scan", {}))
        self.screen.turn("outer", further)

    def test_it_looks_for_networks_every_ten_seconds(self):
        self.networks()
        self.screen.passes(9000)
        self.asked()
        self.screen.passes(1500)
        self.asked(("listen", "wifi_scan", {}))
        self.screen.press("f1")
        self.screen.passes(30_000)
        self.asked()

    def test_why_yours_may_not_be_there(self):
        self.networks()
        under = lambda: self.screen.picture().crop((12, 388, 788, 426))
        only_24 = under()
        self.assertGreater(len(only_24.getcolors(10_000)), 1)
        self.screen.tell("System", "network", internet="wifi")
        self.assertIsNone(s.difference(only_24, under()))
        self.screen.tell("System", "network", internet="")
        self.assertIsNotNone(s.difference(only_24, under()))
        self.screen.tell("System", "network", state="missing", internet=None)  # the list says that by itself
        self.assertEqual(len(under().getcolors(10_000)), 1)

    def test_joining(self):
        self.networks(1)
        self.screen.press("f3")  # Garden: it's locked, and new
        self.assertEqual(self.shown()["screen"], "keyboard")
        self.screen.type("short")
        self.screen.press("f5")
        self.asked()
        self.says("A Wi-Fi password has at least 8 letters.")
        self.screen.type(" horse")
        self.screen.press("f5")
        self.asked(("change", "wifi_join", {"name": "Garden", "password": "short horse"}))
        self.screen.tell("System", "network", state="joining", name="Garden",
                         job={"what": "join", "name": "Garden", "try": 1, "tries": 3})
        self.screen.press("f3")
        self.asked(("change", "wifi_stop", {}))

    def test_the_other_kinds_of_network(self):
        self.networks()
        self.screen.press("f3")  # the one you're on
        self.asked(("change", "wifi_leave", {}))
        self.screen.turn("outer", 2)
        self.screen.press("knob")  # Cafe is open
        self.asked(("change", "wifi_join", {"name": "Cafe"}))
        self.screen.turn("outer", 1)
        self.screen.press("knob")
        self.asked()
        self.says("The radio can't join this kind of network.")
        self.screen.turn("outer", 1)
        self.screen.press("knob")  # a saved one needs no password
        self.asked(("change", "wifi_join", {"name": "Holiday home"}))

    def test_the_chosen_one_stays_chosen_when_the_order_changes(self):
        self.networks(2)
        self.screen.tell("System", "wifi_networks", [world.NETWORKS[2], world.NETWORKS[0], world.NETWORKS[1]])
        self.screen.press("knob")
        self.asked(("change", "wifi_join", {"name": "Cafe"}))

    def test_forgetting(self):
        self.networks()
        self.screen.press("f4")
        self.says("Forget Home Wi-Fi? | You'll need the password again.")
        self.screen.press("f1")
        self.asked()
        self.screen.press("f4", "f5")
        self.asked(("change", "wifi_forget", {"name": "Home Wi-Fi"}))

    def test_a_cable(self):
        self.open("Connect", "network.menu", self.place("network.menu", "network.cable"))
        seen = []
        for state in ("none", "unplugged", "connecting", "no_internet", "connected"):
            self.screen.tell("System", "network", cable_state=state)
            seen.append(self.screen.picture("cable-" + state).tobytes())
        self.assertEqual(len(set(seen)), 5)
        self.screen.press("knob")
        self.asked()  # it only tells you something

    def test_bluetooth(self):
        self.setting(bluetooth__on=True)
        self.open("Connect", "bluetooth.on", self.place("bluetooth.on", "bluetooth.devices"))
        self.screen.press("knob", "f3")
        self.asked(("change", "bluetooth_connect", {"id": "AA:01", "on": False}))
        self.screen.press("f4")
        self.says("Remove Headphones? | To use it again, pair it again.")
        self.screen.press("f5")
        self.asked(("change", "bluetooth_remove", {"id": "AA:01"}))
        self.open("Connect", "bluetooth.on", self.place("bluetooth.on", "bluetooth.find"))
        self.screen.press("knob")
        self.asked(("change", "bluetooth_find", {}))
        self.screen.tell("System", "bluetooth", found=[{"id": "BB:07", "name": "Keys", "kind": "keyboard"}],
                         job={"what": "find", "until": world.NOW + 20})
        self.screen.press("f2")
        self.says("It's still looking.")
        self.screen.press("f3")
        self.asked(("change", "bluetooth_pair", {"id": "BB:07"}))

    def test_the_hotspots_code_is_not_in_a_screenshot(self):
        saved = []
        for password in ("correct horse", "battery staple"):
            self.screen.services["System"].does["hotspot_show"] = {
                "name": "x6200", "password": password, "address": "http://10.62.0.1",
                "square_code": f"WIFI:T:WPA;S:x6200;P:{password};;"}
            self.open("Connect", "hotspot.on", self.place("hotspot.on", "hotspot.square_code"))
            self.screen.press("knob")
            self.asked(("change", "hotspot_show", {}))
            saved.append((self.screen.picture(password[:4]), self.screenshot()))
        self.assertFalse(self.same(saved[0][0], saved[1][0], (0, 66, 800, 480)))
        self.assertTrue(self.same(saved[0][1], saved[1][1], (0, 66, 800, 480)))

    def screenshot(self):
        folder = self.screen.root / "data/ox62/screenshots"
        before = set(folder.glob("*.png"))
        self.screen.press("screenshot")
        wait_for(lambda: set(folder.glob("*.png")) - before and self.screen.rest() is None, "No screenshot")
        (new,) = set(folder.glob("*.png")) - before
        picture = Image.open(new).convert("RGB")
        self.screen.passes(10_000)
        return picture

    def test_a_password_you_set_yourself(self):
        """It comes and goes through the Change door only, and the row never shows it."""
        self.open("Connect", "hotspot.on", self.place("hotspot.on", "hotspot.password"))
        before = self.screen.picture()
        self.screen.services["Settings"].does["secret"] = "correct horse"
        self.screen.press("knob")
        self.asked(("change", "secret", {"name": "hotspot.password"}))
        for _ in range(len(" horse")):
            self.screen.press("erase")
        self.screen.press("f5")
        self.asked()
        self.says("It needs at least 8 letters.")
        self.screen.type(" staple")
        self.screen.press("f5")
        self.asked(("change", "set_secret", {"name": "hotspot.password", "value": "correct staple"}))
        self.screen.passes(10_000)
        self.assertTrue(self.same(before, self.screen.picture(), (12, 66, 788, 427)))

    def test_licences(self):
        self.open("System", "system.about", self.place("system.about", "system.licences"))
        self.screen.press("knob")
        none = self.screen.picture("no-licences")
        self.screen.press("f3", "f1")  # nothing to open
        world.add_licences(self.screen)
        self.screen.press("knob")
        self.assertFalse(self.same(none, self.screen.picture("licences"), (0, 110, 800, 427)))
        names = [line.split("|")[0].strip() for line in (world.TOP / "licences/list.txt").read_text().splitlines()
                 if line and not line.startswith("#")]
        for _ in range(sorted(names, key=str.upper).index("OpenX6X00")):  # a long one
            self.screen.turn("outer", 1)
            self.screen.passes(1000)  # or it's turned fast, and goes further
        self.screen.press("f3")
        top = self.screen.picture("one-licence")
        self.screen.turn("inner", 1)
        self.assertFalse(self.same(top, self.screen.picture("its-next-page"), (0, 110, 800, 427)))
        self.screen.turn("outer", -99)
        self.assertTrue(self.same(top, self.screen.picture("its-top"), (0, 110, 800, 427)))
        self.screen.press("f1", "f1", "f1", "escape")
        self.assertEqual(self.shown()["screen"], "main")

    def test_a_licence_that_no_line_of_the_list_names(self):
        """So the image job only has to put its files there. One that is named isn't shown twice."""
        world.add_licences(self.screen)
        folder = self.screen.root / "usr/share/ox62/licences"
        def pictures():
            self.open("System", "system.about", self.place("system.about", "system.licences"))
            self.screen.press("knob")
            top = self.screen.picture()
            self.screen.press("f3")
            return top, self.screen.picture()

        (folder / "LICENSE-linux.txt").write_text("The licence of Linux.")
        named, first = pictures()
        self.assertTrue(self.same(named, pictures()[0]))
        (folder / "LICENSE-A_part_of_its_own-MIT.txt").write_text("Some other words.")
        more, words = pictures()
        self.assertFalse(self.same(named, more, (12, 112, 788, 418)))
        self.assertFalse(self.same(first, words, (12, 112, 788, 418)))
        (folder / "LICENSE-A_part_of_its_own-MIT.txt").rename(folder / "LICENSE-A part of its own-MIT.txt")
        self.assertTrue(self.same(more, pictures()[0], (12, 112, 788, 418)))

    def test_the_list_of_licences(self):
        folder = world.TOP / "licences"
        lines = [line.split("|") for line in (folder / "list.txt").read_text().splitlines()
                 if line and not line.startswith("#")]
        self.assertEqual({len(line) for line in lines}, {4})
        names, licences, files, words = ([cell.strip() for cell in column] for column in zip(*lines))
        self.assertEqual(len(set(names)), len(names))
        self.assertTrue(all(names) and all(licences))
        for name, file, said in zip(names, files, words):
            self.assertTrue(file or said, name)  # there's something to read
        here = {one.name for one in folder.glob("LICENSE-*")}
        self.assertLessEqual(here, set(files))
        # A name of ours has the licence in it. One without is for the image job to put there.
        ours = {file for file in files if file.count("-") > 1}
        installed = {one.name for place in ("tools/display/*", "src/morse/*") for one in world.TOP.glob(place + "/LICENSE-*")}
        with_the_program = {"LICENSE-OX62-GPL-3.txt", "LICENSE-LVGL-MIT.txt", "LICENSE-qrcodegen-MIT.txt", "LICENSE-libtsm-MIT.txt",
                            "LICENSE-JS8Core-MIT.txt"}
        self.assertEqual(ours, here | installed | with_the_program)
        self.assertIn("Contains public sector information licensed under the Open Government Licence v3.0.", " ".join(words))

    def test_backups(self):
        self.open("System", "system.backup", self.place("system.backup", "system.backup_restore"))
        self.screen.press("knob")
        self.screen.turn("outer", 1)
        self.screen.press("f3", "f1")
        self.asked()
        self.screen.press("f3", "f5")
        self.asked(("change", "backup_restore", {"id": "usb/b"}))
        self.screen.press("f4", "f5")
        self.asked(("change", "backup_delete", {"id": "usb/b"}))


class HowOld(Settings):
    page_name = "System"

    def row(self, files, **more):
        self.screen.services["System"].tell("backups", {"files": files, "job": None, "result": None, **more})
        self.screen.rest()
        return self.screen.picture()

    def test_only_one_that_is_somewhere_else_counts(self):
        """When the card breaks, a backup on it is gone as well."""
        card, stick = world.SYSTEM["backups"]["files"]
        never, not_yet, on_stick = self.row([]), self.row([card]), self.row([card, stick])
        downloaded = self.row([card], off_card={"time": stick["time"], "how": "download"})
        pictures = [never, not_yet, on_stick, downloaded]
        for i, one in enumerate(pictures):
            for other in pictures[i + 1:]:
                self.assertFalse(self.same(one, other))
        self.assertTrue(self.same(not_yet, self.row([{**card, "time": card["time"] - 30 * world.DAY}])))
        self.assertTrue(self.same(on_stick, self.row([stick], off_card={"time": 7, "how": "download"})))
        # The stick is gone again, and System still knows of it.
        self.assertTrue(self.same(on_stick, self.row([card], off_card={"time": stick["time"], "how": "usb"})))

    def test_how_old_the_station_lists_are(self):
        """Each of them says "old": "New" could mean that new ones wait."""
        self.open("System", "system.updates")
        value, old = (560, 180, 784, 214), (742, 180, 784, 214)
        pictures = []
        for days in (0, 1, 4):
            self.screen.tell("Stations", "lists", made_time=world.NOW - days * world.DAY - 3600)
            pictures.append(self.screen.picture())
        for i, one in enumerate(pictures[1:]):
            self.assertFalse(self.same(pictures[i], one, value))
            self.assertTrue(self.same(pictures[i], one, old))


class Care(Settings):
    page_name = "System"

    def updates(self, **changes):
        self.screen.tell("System", "updates", **changes)

    def firmware(self, **changes):
        radio = self.screen.services["System"].looks["versions"]["radio_firmware"]
        self.screen.tell("System", "versions", radio_firmware={**radio, **changes})

    def test_ox62(self):
        self.open("System", "system.updates", self.place("system.updates", "system.update_install"))
        self.updates(ready={"version": "1.1.0", "what": "Better.", "bytes": 88_000_000})
        self.screen.press("f3")
        self.says("Install OX62 1.1.0? | Better. | 88 MB. You can go on using the radio. | Trouble with it? Hold VOL while "
                  "switching on, and the old version starts.")
        self.screen.press("f5")
        self.assertIn(("change", "update_install", {}), self.screen.asks())
        self.updates(job={"what": "ox62", "step": "download", "percent": 40, "left_s": 60})
        self.screen.press("f3")
        self.says("Stop the update? | Nothing has changed yet.")
        self.screen.press("f1")
        self.asked()
        self.screen.press("f3", "f5")
        self.asked(("change", "update_stop", {}))

    def test_the_radio_firmware_only_at_the_radio(self):
        self.open("System", "system.updates", self.place("system.updates", "system.firmware"))
        self.firmware(version="1.0.5", ready=True)
        self.page("change", "press", key="knob")
        self.asked()
        self.says("Change this at the radio.")
        self.screen.press("knob")
        self.says("Write radio firmware 1.0.6? | You won't hear anything until it's done. Keep the radio plugged in. The "
                  "new firmware stays in the radio, also without the card. An older Xiegu system may then show no spectrum.")
        self.page("change", "press", key="f5")
        self.asked()
        self.says("Change this at the radio.")
        self.screen.press("knob", "f5")
        self.asked(("change", "firmware_install", {"write": True}))

    def test_nothing_goes_away_while_the_firmware_is_written(self):
        self.firmware(job={"what": "firmware", "step": "write", "percent": 30, "left_s": 21})
        self.says("Writing the radio firmware | Don't switch off or unplug the radio.")
        for key in ("f1", "f5", "gen", "app", "escape", "enter"):
            self.screen.press(key)
            self.says("Writing the radio firmware | Don't switch off or unplug the radio.")
        self.firmware(job={"what": "firmware", "step": "done", "until": world.NOW + 240})
        self.says("Done | The radio switches off by itself when the time is up. Then switch it on again.")
        self.firmware(job=None)
        self.says()

    def test_the_routers_button(self):
        self.screen.press("gen")  # wherever you are
        self.screen.tell("System", "network", job={"what": "button", "until": world.NOW + 100})
        self.says("Now press the WPS button on your router.")
        self.screen.press("f1")
        self.asked(("change", "wifi_stop", {}))
        self.says()
        self.screen.passes(3000)  # it isn't asked again while System is still stopping
        self.says()
        self.screen.tell("System", "network", job=None)
        self.screen.tell("System", "network", job={"what": "button", "until": world.NOW + 120})
        self.says("Now press the WPS button on your router.")
        self.screen.tell("System", "network", state="joined", job=None)
        self.says()

    def test_the_clock_from_a_time_station(self):
        clock = lambda **job: self.screen.tell("System", "clock", job={"what": "time_station", **job} if job else None)
        clock(step="starting")
        self.says("Set the clock from the radio | Listening for a time station...")
        clock(step="listening", hz=9_996_000, name="RWM")
        self.says("Set the clock from the radio | Listening for RWM on 9.996 MHz")
        clock(step="heard", hz=9_996_000, name="RWM")
        self.says("Set the clock from the radio | Heard it. Waiting for the next minute.")
        self.screen.press("f1")
        self.asked(("change", "clock_from_radio", {"on": False}))

    def test_the_time_goes_on_while_you_look(self):
        """System only says what time it is when it sets the clock."""
        self.screen.tell("System", "clock", zone="Asia/Tokyo", offset_s=9 * 3600, date="2026-12-31", clock="09:14")
        self.open("System", "clock.menu", self.place("clock.menu", "clock.time"))
        rows, before = (0, 104, 800, 424), self.screen.picture()
        self.screen.passes(2 * 60_000)
        later = self.screen.picture()
        self.assertFalse(self.same(before, later, rows))
        self.screen.tell("System", "clock", clock="09:16")
        self.assertTrue(self.same(later, self.screen.picture(), rows))

    def test_a_date_and_a_time_get_their_signs_by_themselves(self):
        for row, digits, typed in (("clock.date", "20270103", {"date": "2027-01-03"}), ("clock.time", "0905", {"time": "09:05"})):
            with self.subTest(row):
                self.open("System", "clock.menu", self.place("clock.menu", row))
                self.screen.press("knob")
                self.screen.type(digits)
                self.screen.press("f5")
                self.asked(("change", "clock_set", typed))

    def test_a_morse_key_in_the_usb_socket(self):
        self.open("Transmit", "morse.menu", self.place("morse.menu", "morse.usb_key_learn"))
        self.screen.press("knob")
        self.screen.do("usb")
        self.screen.do("usb 1a86:e026 272")
        self.screen.do("usb 1a86:e026 272")
        self.screen.rest()
        self.says("That was the same paddle. Try again.")
        self.asked()
        self.screen.do("usb 1a86:e026 273")
        self.screen.rest()
        self.asked(("change", "set", {"morse.usb_key": "1a86:e026 272 273"}))
        self.says("Saved.")
        self.screen.press("knob")
        self.screen.passes(10_500)
        self.says("Nothing came in.")
        self.asked()


class Trouble(Settings):
    def test_a_service_stops_while_you_look_at_its_list(self):
        self.open("Connect", "wifi.on", self.place("wifi.on", "wifi.networks"))
        self.screen.press("knob")
        self.screen.stop("System")
        self.screen.rest()
        self.screen.press("knob", "f4", "f1", "f1")
        self.screen.start("System")
        self.screen.rest()
        self.assertEqual(self.shown()["screen"], "settings")

    def test_settings_restarts(self):
        self.go("Display")
        before = self.screen.picture()
        self.screen.stop("Settings")
        self.screen.rest()
        self.assertTrue(self.same(before, self.screen.picture(), (12, 68, 788, 420)))
        self.screen.turn("inner", 1)
        self.says("That part of the radio isn't answering")
        self.screen.passes(10_000)
        self.assertTrue(self.same(before, self.screen.picture(), (12, 68, 788, 420)))


class WhenBuilt(Settings):
    """Every row there is, also what still waits for another part of OX62."""
    everything = True
    options = {**Settings.options, "data": world.everything_built()}

    def test_every_row_is_where_the_design_has_it(self):
        Pages.test_every_row_is_where_the_design_has_it(self)

    def test_who_is_let_in(self):
        for row, inside, action in (("web.on", "web.devices", "device_remove"), ("mcp.on", "mcp.list", "connection_remove")):
            with self.subTest(row):
                self.open("Connect", row, self.place(row, inside))
                self.screen.press("knob")
                self.screen.turn("outer", 1)
                self.screen.press("f3", "f5")
                self.asked(("change", action, {"id": 2}))

    def test_staying_on_this_version(self):
        """Only once the other one would start the next time: after VOL was held while switching on."""
        right = (404, 104, 800, 424)

        def pressed():
            self.open("System", "system.updates", inside=99)
            while_there = self.screen.picture()
            self.screen.turn("outer", -2)
            self.screen.press("knob")
            asks = self.screen.asks()
            self.screen.press("gen")
            return while_there, ("change", "update_stay", {}) in asks

        updates = lambda **changes: self.screen.tell("System", "updates", **changes)
        nothing, stays = pressed()
        self.assertFalse(stays)
        for told in ({"next_start": "1.0.0"}, {"next_start": "1.1.0", "restart": "1.1.0"}, {"next_start": 7, "restart": None}):
            updates(**told)
            picture, stays = pressed()
            self.assertTrue(self.same(nothing, picture, right), told)
        updates(next_start="1.1.0", restart=None)
        picture, stays = pressed()
        self.assertFalse(self.same(nothing, picture, right))
        self.assertTrue(stays)

    def test_save_a_report(self):
        self.open("System", "system.about", self.place("system.about", "system.save_report"))
        self.screen.press("f3")
        self.asked(("listen", "save_report", {}))

    def test_services_that_say_nonsense(self):
        for junk in JUNK:
            with self.subTest(str(junk)[:60]):
                for service, looks in (("System", world.SYSTEM), ("Web", world.WEB), ("Mcp", world.MCP),
                                       ("Stations", world.STATIONS)):
                    for what in looks:
                        self.screen.services[service].tell(what, junk)
                self.screen.rest()
                visit(self.screen, True)

    def test_settings_of_the_wrong_kind(self):
        for wrong in ("x", 7, None, [], {"a": 1}, True):
            with self.subTest(wrong):
                values = {row["name"]: wrong for row in names(ROWS) if "start" in row}
                self.screen.tell("Settings", "settings", {**values, "display.theme": "matrix",
                                                          "display.last_app": "settings", "system.setup_done": True})
                visit(self.screen, True)


class NoServices(Test):
    options = {"without": ("System", "Stations", "Mcp", "Radio"), "settings": {"display.last_app": "settings"}}

    def test_everything_can_be_opened(self):
        visit(self.screen, False)

    def test_rows_of_a_service_that_is_not_there_say_nothing(self):
        """No dots: they'd stay there for ever."""
        self.screen.press("app", "knob", "f5")
        alone = self.screen.picture("alone")
        world.begin(self.screen)
        self.screen.start("System")
        for what, value in world.SYSTEM.items():
            self.screen.services["System"].tell(what, value)
        self.screen.rest()
        known = self.screen.picture("known")
        for name, middle in (("Updates", 209), ("Backup", 265), ("About", 377)):
            with self.subTest(name):
                words = (640, middle - 12, 744, middle + 12)  # left of the arrow
                self.assertGreater(len(known.crop(words).getcolors(10_000)), 1)
                self.assertEqual(len(alone.crop(words).getcolors(10_000)), 1)


class First(Test):
    options = {"settings": {"system.setup_done": False, "me.call": "", "me.grid": ""}}

    def setUp(self):
        super().setUp()
        world.begin(self.screen, System={"gps": {"state": "none", "grid": ""},
                                         "network": {"state": "not_joined", "name": "", "address": ""},
                                         "wifi_networks": [{**one, "joined": False} for one in world.NETWORKS]})
        self.assertEqual(self.shown()["screen"], "first_set_up")
        self.screen.asks()

    def says(self, words=""):
        self.screen.says(words)

    def join(self):
        self.screen.tell("System", "network", state="joined", name="Home Wi-Fi")

    def ready(self, **network):
        """The last page, after three times Skip."""
        self.screen.tell("System", "network", state="joined", name="Home Wi-Fi", **network)
        return self.screen.picture()


class FirstTime(First):
    def test_all_of_it(self):
        self.screen.press("f5")
        self.says("Join a network, or press Skip.")
        self.screen.press("knob")
        self.asked(("change", "wifi_button", {}))
        self.join()
        self.screen.press("f5")
        self.screen.type("nocall")
        self.screen.press("f5")
        self.says("That doesn't look like a callsign. You can press Skip.")
        for _ in range(6):
            self.screen.press("erase")
        self.screen.type("n0call")
        self.screen.press("f5")
        self.asked(("change", "set", {"me.call": "N0CALL"}))
        self.screen.press("f5")
        self.says("Type a grid square or a town, or press Skip.")
        self.screen.type("lon")
        self.screen.turn("outer", -60)  # up from the keys to the last town, and from there to the first
        self.screen.turn("outer", -2)
        self.screen.press("knob")
        self.asked(("change", "set", {"me.grid": "IO91WM"}))
        self.screen.press("f5")
        self.asked(("change", "set", {"system.setup_done": True}))
        self.assertEqual(self.shown()["screen"], "main")

    def test_why_yours_may_not_be_there(self):
        under = lambda: self.screen.picture().crop((32, 384, 768, 422))
        only_24 = under()
        self.assertGreater(len(only_24.getcolors(10_000)), 1)
        self.screen.tell("System", "network", state="joined", name="Cafe", internet="")
        self.assertIsNotNone(s.difference(only_24, under()))
        self.screen.press("f5")
        self.assertIsNone(s.difference(under(), self.screen.picture().crop((32, 384, 768, 422))))

    def test_no_address_of_a_web_page_that_is_not_there(self):
        self.screen.press("f4", "f4", "f4")
        self.assertTrue(self.same(self.ready(address="192.168.1.62"), self.ready(address="192.168.1.63")))

    def test_skipping_all_of_it_changes_nothing(self):
        self.screen.press("f4", "f4", "f4", "f5")
        self.asked(("change", "set", {"system.setup_done": True}))
        self.assertEqual(self.shown()["screen"], "main")

    def test_wifi_that_is_off_is_turned_on_here(self):
        self.screen.tell("System", "network", state="off")
        self.screen.press("f3")
        self.asked(("change", "set", {"wifi.on": True}))
        self.screen.tell("System", "network", state="not_joined")
        self.screen.press("f3")
        self.asked(("change", "wifi_button", {}))

    def test_back_keeps_what_you_typed(self):
        self.screen.press("f4")
        self.screen.type("n0ca")
        half = self.screen.picture("half")
        self.screen.press("f4", "f1")
        self.assertTrue(self.same(half, self.screen.picture("again"), (32, 100, 500, 160)))
        self.asked()
        self.screen.press("f1", "f1")  # there's nothing before the first step
        self.assertEqual(self.shown()["screen"], "first_set_up")

    def test_by_cable(self):
        self.screen.tell("System", "network", cable=True, cable_address="192.168.1.70", cable_state="no_internet")
        self.screen.press("f5")
        self.says("Join a network, or press Skip.")
        self.screen.tell("System", "network", cable_state="connected")
        self.screen.press("f5")
        self.screen.type("n0call")
        self.screen.press("f5")
        self.asked(("change", "set", {"me.call": "N0CALL"}))

    def test_a_password(self):
        self.screen.turn("outer", 2)
        self.screen.press("knob")
        self.screen.type("correct horse")
        self.screen.press("f5")
        self.asked(("change", "wifi_join", {"name": "Garden", "password": "correct horse"}))
        self.assertEqual(self.shown()["screen"], "first_set_up")

    def test_a_gps_knows_where_you_are(self):
        self.screen.press("f4", "f4", "f5")
        self.asked()
        self.screen.tell("System", "gps", state="found", grid="IO91WM")
        self.screen.press("f5")
        self.asked(("change", "set", {"me.grid": "IO91WM"}))

    def test_the_other_buttons_wait(self):
        for key in ("app", "gen", "key", "msg", "dfn", "dfl", "am", "band_up"):
            self.screen.press(key)
            self.says("Finish this first, or press Skip.")
            self.assertEqual(self.shown()["screen"], "first_set_up")
        self.asked()

    def test_with_a_real_keyboard(self):
        self.screen.keyboard(True)
        self.join()
        self.screen.press("enter")
        self.screen.type("n0call")
        self.screen.press("enter")
        self.screen.type("io91")
        self.screen.press("escape", "enter", "enter")
        self.asked(("change", "set", {"me.call": "N0CALL"}), ("change", "set", {"me.call": "N0CALL"}),
                   ("change", "set", {"me.grid": "IO91"}))

    def test_it_can_be_done_again_from_factory_reset(self):
        self.screen.press("f4", "f4", "f4", "f5", "app", "knob")
        self.assertNotEqual(self.shown()["screen"], "first_set_up")

    def test_nobody_answers(self):
        for service in ("System", "Stations", "Settings"):
            self.screen.stop(service)
        self.screen.rest()
        self.screen.press("knob", "f5", "f4")
        self.screen.type("n0call")
        self.screen.press("f5", "f4")
        self.screen.type("lon")
        self.screen.press("f5", "f4", "f1")
        self.assertEqual(self.shown()["screen"], "first_set_up")

    def test_nonsense(self):
        for junk in JUNK:
            for what in ("network", "wifi_networks", "gps", "clock"):
                self.screen.services["System"].tell(what, junk)
            self.screen.services["Stations"].tell("find_town", junk)
            self.screen.rest()
            self.screen.turn("outer", 3)
            self.screen.press("f4")
            self.screen.press("f4")
            self.screen.type("lon")
            self.screen.press("f4", "f1", "f1", "f1", "f1")


class FirstTimeWhenBuilt(First):
    options = {**First.options, "data": world.everything_built()}

    def test_where_a_browser_finds_it(self):
        """The radio's own name, and beside it the number for a phone that can't find it by that."""
        self.screen.press("f4", "f4", "f4")
        first = self.ready(address="192.168.1.62", radio_name="x6200")
        for other in ({"address": "192.168.1.63"}, {"address": ""}, {"radio_name": "kitchen"},
                      {"cable": True, "cable_address": "192.168.1.70"}):
            self.assertFalse(self.same(first, self.ready(**{"address": "192.168.1.62", "radio_name": "x6200", **other})), other)


class NotAgain(Test):
    def test_a_radio_that_has_been_set_up_starts_with_its_main_screen(self):
        self.assertEqual(self.shown()["screen"], "main")


if __name__ == "__main__":
    unittest.main()
