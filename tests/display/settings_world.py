"""What the services say in the tests of Settings and the first switch-on, beside answers/: as docs/services.md has it."""

import json
import pathlib
import tempfile

NOW = 1798676081  # 00:14:41 on 31 December 2026, when the clock of the tests stands still
HOUR, DAY = 3600, 86400

NETWORKS = [
    {"name": "Home Wi-Fi", "bars": 4, "locked": True, "can_join": True, "saved": True, "joined": True},
    {"name": "Garden", "bars": 3, "locked": True, "can_join": True, "saved": False, "joined": False},
    {"name": "Cafe", "bars": 1, "locked": False, "can_join": True, "saved": False, "joined": False},
    {"name": "Office", "bars": 2, "locked": True, "can_join": False, "saved": False, "joined": False},
    {"name": "Holiday home", "bars": 0, "locked": True, "can_join": True, "saved": True, "joined": False}]

DEVICES = [{"id": "AA:01", "name": "Headphones", "kind": "headphones", "connected": True, "battery_percent": 80},
           {"id": "AA:02", "name": "Keyboard", "kind": "keyboard", "connected": False, "battery_percent": None}]

SYSTEM = {
    "network": {"state": "joined", "name": "Home Wi-Fi", "bars": 4, "address": "192.168.1.62", "cable": False,
                "cable_address": "", "hotspot": False, "ssh": False, "radio_name": "x6200",
                "adapters": [{"value": "wlan0", "label": "Built in"}, {"value": "wlan1", "label": "USB stick"}],
                "job": None, "result": None},
    "wifi_networks": NETWORKS,
    "bluetooth": {"state": "connected", "name": "x6200", "devices": DEVICES, "found": [], "job": None, "result": None,
                  "adapters": [{"value": "hci0", "label": "Built in"}]},
    "clock": {"time": NOW, "zone": "Europe/London", "offset_s": 0, "date": "2026-12-31", "clock": "00:14",
              "set_by": "internet", "set_at": NOW - HOUR, "job": None, "result": None},
    "gps": {"state": "found", "satellites": 8, "grid": "IO91WM", "lat": 51.52, "lon": -0.12},
    "countries": [{"value": code, "label": name} for code, name in [
        ("AR", "Argentina"), ("AU", "Australia"), ("AT", "Austria"), ("BE", "Belgium"), ("BR", "Brazil"),
        ("CA", "Canada"), ("CL", "Chile"), ("DK", "Denmark"), ("FI", "Finland"), ("FR", "France"), ("DE", "Germany"),
        ("IS", "Iceland"), ("IE", "Ireland"), ("IT", "Italy"), ("JP", "Japan"), ("NL", "Netherlands"),
        ("NO", "Norway"), ("ES", "Spain"), ("SE", "Sweden"), ("GB", "United Kingdom"), ("US", "United States")]],
    "time_zones": [{"value": zone, "label": zone.replace("_", " ").replace("/", ", ")} for zone in (
        "America/New_York", "Asia/Tokyo", "Europe/London", "Europe/Paris", "Pacific/Auckland")],
    "updates": {"ox62": "1.0.0", "ready": None, "restart": None, "spare": {"version": "0.9.4", "settings_from": None},
                "checked": NOW - HOUR, "job": None, "result": None},
    "versions": {"ox62": "1.0.0", "built": NOW - 3 * DAY, "linux": "7.1.4", "spare": "0.9.4",
                 "radio_firmware": {"version": "1.0.6", "right": "1.0.6", "ready": False, "unfinished": False,
                                    "job": None, "result": None}},
    "backups": {"files": [
        {"id": "card/a", "where": "card", "name": "a", "time": NOW - 2 * DAY, "version": "1.0.0",
         "contents": ["settings", "memories", "logbook"], "bytes": 2_400_000},
        {"id": "usb/b", "where": "usb", "name": "b", "time": NOW - 40 * DAY, "version": "0.9.4",
         "contents": ["settings", "memories", "logbook", "passwords"], "bytes": 1_900_000}], "job": None, "result": None},
    "faults": [], "temperature": {"celsius": 41.3},
    "card": {"free_bytes": 23.4e9, "total_bytes": 31.9e9, "recordings_bytes": 1.42e9, "pictures_bytes": 38e6,
             "lists_bytes": 212e6, "backups_bytes": 4.3e6, "faults_bytes": 0, "low": False}}

WEB = {"devices": [{"id": 1, "name": "Phone", "home": True, "connected": True, "last_used": NOW},
                   {"id": 2, "name": "Laptop", "home": False, "connected": False, "last_used": NOW - 5 * HOUR}],
       "tunnel": {"state": "off"}}

MCP = {"connections": [{"id": 1, "name": "Laptop", "connected": True, "last_used": NOW},
                       {"id": 2, "name": "Desk", "connected": False, "last_used": NOW - 3 * DAY}],
       "history": [
           {"time": NOW - 120, "connection": "Laptop", "what": "Tuned to 7.074.00", "result": "Done"},
           {"time": NOW - 900, "connection": "Laptop", "what": "Changed Loudness", "result": "Done"},
           {"time": NOW - 4000, "connection": "Desk", "what": "Asked what's on 6070 kHz", "result": "Not found"}]}

TOWNS = [{"name": "London", "grid": "IO91WM", "country": "United Kingdom"},
         {"name": "Long Beach", "grid": "DM03VS", "country": "United States"},
         {"name": "Longyearbyen", "grid": "JQ78TF", "country": "Norway"}]

STATIONS = {"lists": {"made_time": NOW - 4 * DAY, "updating": False, "stations": 4211}, "find_town": TOWNS}

RADIO = {"power": {"volts": 7.9, "percent": 82, "plugged_in": True, "charging": True, "outside_volts": 13.8,
                   "weak_charger": False}}

# Passwords are never in any of these: see `secrets` in docs/services.md.
SETTINGS = {"secrets": {"hotspot.password": True, "tunnel.key": False}}


TOP = pathlib.Path(__file__).resolve().parents[2]
ROWS = json.loads((TOP / "data" / "settings.json").read_text())
_folders = []
HIDDEN = {row["name"] for row in ROWS if "hidden_until" in row}
SOMETIMES = {"radio.wr12"}  # a row that is only there while a WR12 is plugged in: see wr12_test.py
# Every page as the design has it, the left column and then the right one. With each row, what a click of the inner ring
# to the right (or to the left, for a switch that's on) asks for.
ORDER = {
    "Radio": [("radio.band_buttons", 1, "all"), ("radio.tuning", 1, None), ("transverter.1.on", 1, True),
              ("radio.side_socket", 1, "speaker"), ("mic.menu", 1, None),
              ("filter.menu", 1, None), ("radio.agc_fine", 1, None), ("radio.noise", 1, None), ("sound.menu", 1, None)],
    "Transmit": [("transmit.rx_only", -1, False), ("transmit.allowed", 1, "anywhere"), ("transmit.limits", 1, None),
                 ("transmit.split", 1, True), ("transmit.xit_hz", 1, 10),
                 ("transmit.talk", 1, "press"), ("transmit.vox", 1, True), ("transmit.mic_menu", 1, None),
                 ("transmit.compression", 1, "low"), ("morse.menu", 1, None)],
    "Display": [("display.brightness", 1, 75), ("display.button_lights", 1, "off"), ("display.left_alone", 1, None),
                ("display.theme", 1, "xiegu"), ("display.status_bar", 1, None),
                ("display.waterfall_menu", 1, None), ("display.spectrum", 1, None), ("display.freq_line", -1, False),
                ("display.marks", 1, None), ("display.sound_view", 1, True)],
    "Connect": [("wifi.on", -1, False), ("hotspot.on", 1, ("System", "hotspot", {"on": True})), ("network.menu", 1, None),
                ("bluetooth.on", -1, False), ("gps.on", -1, False),
                ("web.on", -1, False), ("mcp.on", -1, False), ("tunnel.on", 1, True),
                ("system.ssh", 1, ("System", "ssh", {"on": True})), ("logbook.auto_sync", -1, False)],
    "System": [("system.language_menu", 1, None), ("clock.menu", 1, None), ("system.sleep_min", 1, 15),
               ("me.call_menu", 1, None), ("me.grid_menu", 1, None),
               ("system.charging", -1, False), ("system.updates", 1, None), ("system.backup", 1, None),
               ("system.reset", 1, None), ("system.about", 1, None)]}


def rows_on(page, everything=False):
    """Those of what isn't built yet aren't there."""
    return [row for row in ORDER[page] if everything or row[0] not in HIDDEN]


def inside(name, everything=False):
    """The rows inside one of a page, as they are on the screen: without those of what isn't built yet, and without
    "Stay on this version", which is only there sometimes."""
    rows = next(row for row in ROWS if row["name"] == name)["inside"]
    return [row for row in rows if (everything or "hidden_until" not in row) and row["name"] != "system.update_stay"]


def place(row, name, everything=False):
    """How far a row inside is from the first one there."""
    rows = inside(row, everything)
    tab = next(one.get("tab") for one in rows if one["name"] == name)
    return [one["name"] for one in rows if one.get("tab") == tab].index(name)


def everything_built():
    """A folder in place of data/, in which no row waits for something that isn't built yet."""
    if not _folders:
        _folders.append(tempfile.TemporaryDirectory(prefix="ox62-built-"))
        folder = pathlib.Path(_folders[0].name)
        for one in (TOP / "data").iterdir():
            (folder / one.name).symlink_to(one)
        (folder / "settings.json").unlink()
        built = json.loads((TOP / "data" / "settings.json").read_text(),
                           object_hook=lambda row: {key: row[key] for key in row if key != "hidden_until"})
        (folder / "settings.json").write_text(json.dumps(built))
    return pathlib.Path(_folders[0].name)


def begin(screen, **changes):
    """Everything above on the services of a Screen. changes: System={"network": {...}} has only what is different."""
    screen.start("Web")
    for service, looks in {"System": SYSTEM, "Web": WEB, "Mcp": MCP, "Stations": STATIONS, "Radio": RADIO,
                           "Settings": SETTINGS}.items():
        if service not in screen.services:
            continue
        one = screen.services[service]
        for what, value in looks.items():
            new = changes.get(service, {}).get(what)
            value = {**value, **new} if isinstance(value, dict) and isinstance(new, dict) else new or value
            if service == "Radio":
                value = {**(one.looks.get(what) or {}), **value}
            one.tell(what, value)
    screen.rest()


def add_licences(screen):
    """Beside what is in data/, as the installer does it."""
    share = screen.root / "usr/share/ox62"
    share.unlink()
    (share / "licences").mkdir(parents=True)
    for one in screen.data.iterdir():
        (share / one.name).symlink_to(one)
    for one in (*TOP.glob("tools/display/*/LICENSE-*"), *TOP.glob("src/morse/*/LICENSE-*"), *TOP.glob("licences/L*.txt"),
                TOP / "licences/list.txt"):
        (share / "licences" / one.name).symlink_to(one)
    (share / "licences/LICENSE-OX62-GPL-3.txt").symlink_to(TOP / "LICENSE")
