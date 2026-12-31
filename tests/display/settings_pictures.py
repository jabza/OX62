#!/usr/bin/env python3
"""Pictures of Settings and the first switch-on: settings_pictures.py DISPLAY FOLDER [THEME]..."""

import pathlib
import sys

import screen as s
import settings_world as world

PAGES = ("radio", "transmit", "display", "connect", "system")
KEPT = ("settings-connect", "settings-check", "first-wifi",  # these in every theme, the others in one
        "settings-waterfall", "settings-networks", "settings-hotspot-code", "settings-backups", "first-grid",
        "first-ready")


class Album:
    def __init__(self, program, folder, theme, only):
        self.program, self.folder, self.theme, self.only = program, folder, theme, only

    def screen(self, data=None, **settings):
        named = {name.replace("__", "."): value for name, value in settings.items()}
        return s.Screen(self.program, self.folder, {
            "display.theme": self.theme, "display.last_app": "settings", "me.call": "N0CALL", "me.grid": "IO91WM",
            "display.settings_page": "Display", "web.on": True, "mcp.on": True, "bluetooth.on": True,
            "transmit.rx_only": True, **named}, data=data)

    def take(self, screen, name):
        if self.only is None or name in self.only:
            screen.do(f"picture {name}-{self.theme}")


def pages(album):
    with album.screen() as screen:
        world.begin(screen)
        screen.press("app", "knob")
        for i, page in enumerate(PAGES, 1):
            screen.press(f"f{i}")
            album.take(screen, f"settings-{page}")


class Rows:
    """Opens a row of a page by its name, and moves to one inside it."""

    def __init__(self, screen, everything=False):
        self.screen, self.everything = screen, everything

    def open(self, name, inside=None, press=False):
        page, rows = next((page, rows) for page in world.ORDER if name in (
            rows := [row[0] for row in world.rows_on(page, self.everything)]))
        self.screen.press("gen", "app", "knob", f"f{list(world.ORDER).index(page) + 1}")
        self.screen.turn("outer", rows.index(name))
        self.screen.press("knob")
        if inside:
            self.screen.turn("outer", world.place(name, inside, self.everything))
        if press:
            self.screen.press("knob")


def inside(album):
    """Everything that opens from a page, and what is inside that."""
    with album.screen() as screen:
        world.begin(screen)
        world.add_licences(screen)
        rows = Rows(screen)
        screen.press("app", "knob")

        rows.open("radio.tuning")
        album.take(screen, "settings-tuning")
        screen.tell("Settings", "settings", **{"radio.speed_up_after": 5})
        rows.open("filter.menu")
        album.take(screen, "settings-filters")
        rows.open("display.waterfall_menu")
        screen.turn("outer", 2)
        album.take(screen, "settings-waterfall")
        screen.press("f4")
        album.take(screen, "settings-waterfall-3d")
        rows.open("display.marks")
        album.take(screen, "settings-marks")
        rows.open("display.theme")
        album.take(screen, "settings-theme")
        networks(album, screen, rows)
        rows.open("hotspot.on", "hotspot.square_code")
        screen.services["System"].does["hotspot_show"] = {
            "name": "x6200", "password": "correct horse", "address": "http://10.62.0.1",
            "square_code": "WIFI:T:WPA;S:x6200;P:correct horse;;"}
        screen.press("knob")
        album.take(screen, "settings-hotspot-code")
        rows.open("bluetooth.on", "bluetooth.devices")
        album.take(screen, "settings-bluetooth")
        screen.press("knob")
        album.take(screen, "settings-bluetooth-devices")
        rows.open("bluetooth.on", "bluetooth.find", press=True)
        album.take(screen, "settings-nothing-found")
        rows.open("clock.menu", "clock.zone")
        album.take(screen, "settings-clock")
        updates(album, screen, rows)

        rows.open("system.backup", "system.backup_restore")
        album.take(screen, "settings-backup")
        screen.press("knob")
        album.take(screen, "settings-backups")
        screen.press("f3")
        album.take(screen, "settings-bring-back")
        rows.open("system.reset", "system.reset_all")
        album.take(screen, "settings-reset")
        screen.press("knob")
        screen.down("f5")
        screen.passes(1800)
        album.take(screen, "settings-check")
        screen.up("f5")
        screen.press("f1")
        rows.open("system.about")
        album.take(screen, "settings-about")
        for row in world.inside("system.about"):
            rows.open("system.about", row["name"], press=True)
            album.take(screen, f"settings-about-{row['name'].split('.')[1]}")
        screen.press("knob")
        album.take(screen, "settings-licence")


def networks(album, screen, rows):
    rows.open("wifi.on", "wifi.networks")
    album.take(screen, "settings-wifi")
    screen.press("knob")
    screen.turn("outer", 1)
    album.take(screen, "settings-networks")
    screen.tell("System", "network", internet="")
    album.take(screen, "settings-no-internet")
    screen.tell("System", "network", state="joining", name="Garden", job={"what": "join", "name": "Garden", "try": 2, "tries": 3})
    album.take(screen, "settings-joining")
    screen.tell("System", "network", state="missing", name="", job=None)
    album.take(screen, "settings-no-networks")
    screen.tell("System", "network", state="joined", name="Home Wi-Fi", internet="wifi")
    screen.press("f1")
    screen.tell("System", "network", job={"what": "button", "until": world.NOW + 85})
    album.take(screen, "settings-router-button")
    screen.tell("System", "network", job=None)


def updates(album, screen, rows):
    screen.tell("System", "updates", ready={"version": "1.1.0", "what": "New: Weather, and flights on the map.", "bytes": 88_000_000})
    screen.press("gen", "app", "knob", "f5")
    album.take(screen, "settings-news")
    rows.open("system.updates", "system.update_install")
    album.take(screen, "settings-updates")
    screen.press("f3")
    album.take(screen, "settings-install")
    screen.press("f1")
    screen.tell("System", "updates", job={"what": "ox62", "step": "download", "percent": 40, "left_s": 60})
    album.take(screen, "settings-downloading")
    screen.tell("System", "updates", ready=None, job=None)

    radio = screen.services["System"].looks["versions"]["radio_firmware"]
    firmware = lambda **now: screen.tell("System", "versions", radio_firmware={**radio, **now})
    firmware(version="1.0.5", ready=True)
    rows.open("system.updates", "system.firmware", press=True)
    album.take(screen, "settings-write-firmware")
    screen.press("f1")
    firmware(job={"what": "firmware", "step": "write", "percent": 64, "left_s": 11})
    album.take(screen, "settings-firmware")
    firmware(job={"what": "firmware", "step": "done", "until": world.NOW + 245})
    album.take(screen, "settings-firmware-done")
    firmware()


def when_built(album):
    """What waits for the web page, MCP and other parts, as it will be when they're there."""
    with album.screen(data=world.everything_built()) as screen:
        world.begin(screen)
        rows = Rows(screen, everything=True)
        for page in ("display", "connect"):
            screen.press("gen", "app", "knob", f"f{PAGES.index(page) + 1}")
            album.take(screen, f"built-{page}")
        rows.open("web.on", "web.devices")
        album.take(screen, "built-web")
        screen.press("knob")
        album.take(screen, "built-web-devices")
        rows.open("mcp.on", "mcp.did", press=True)
        album.take(screen, "built-mcp-history")
        rows.open("tunnel.on", "tunnel.key")
        album.take(screen, "built-tunnel")
        rows.open("clock.menu", "clock.from_radio")
        screen.tell("System", "clock", job={"what": "time_station", "step": "listening", "hz": 9_996_000, "name": "RWM"})
        screen.passes(70_000)
        album.take(screen, "built-time-station")
        screen.tell("System", "clock", job=None)
        screen.tell("System", "updates", next_start="0.9.4")
        rows.open("system.updates", "system.firmware")
        album.take(screen, "built-stay")
        rows.open("system.about", "system.save_report")
        album.take(screen, "built-about")


def main():
    program, folder = sys.argv[1], pathlib.Path(sys.argv[2])
    folder.mkdir(parents=True, exist_ok=True)
    for theme in sys.argv[3:] or ("matrix", "xiegu", "1bit"):
        take(program, folder.resolve(), theme)


def first_time(album, name="first", data=None):
    with album.screen(data, system__setup_done=False, me__call="", me__grid="") as screen:
        world.begin(screen, System={"gps": {"state": "none", "grid": ""},
                                    "network": {"state": "not_joined", "name": "", "address": ""},
                                    "wifi_networks": [{**one, "joined": False} for one in world.NETWORKS]})
        album.take(screen, f"{name}-wifi")
        screen.turn("outer", 4)
        album.take(screen, f"{name}-wifi-more")
        screen.tell("System", "network", state="joined", name="Home Wi-Fi", bars=4, address="192.168.1.62")
        screen.press("f5")
        screen.type("n0call")
        album.take(screen, f"{name}-callsign")
        screen.press("f5")
        screen.type("lon")
        screen.passes(1000)
        screen.turn("outer", -60)
        screen.turn("outer", -2)
        album.take(screen, f"{name}-grid")
        screen.press("knob")
        album.take(screen, f"{name}-ready")


def take(program, folder, theme, only=None):
    album = Album(program, folder, theme, only)
    pages(album)
    inside(album)
    first_time(album)
    if only is None:
        when_built(album)
        first_time(album, "built-first", world.everything_built())


if __name__ == "__main__":
    sys.exit(main())
