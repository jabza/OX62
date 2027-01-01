#!/usr/bin/env python3
"""Runs Display without a screen, on pretend services, to look at it or to test it.

    screen.py PROGRAM FOLDER [--theme THEME] [--set NAME=VALUE]... COMMAND...

saves pictures in FOLDER. The commands:

    press KEY, hold KEY, down KEY, up KEY   a button at the radio: gen, f1, app, knob, talk, ...
    turn KNOB CLICKS                        big, volume, outer or inner
    type LETTERS                            on a keyboard
    keyboard on, keyboard off               whether one is plugged in
    glide on, glide off                     whether lists and growing text glide. They don't at first
    says WORDS                              checks what is said over the screen
    pass MS                                 the clock stands still, and only goes on with this
    tell SERVICE WHAT JSON                  what a service says from now on; an object only has to have what changes
    lines NUMBER                            more lines of the spectrum
    picture NAME                            saves FOLDER/NAME.png

For example: screen.py build/src/display/ox62-display /tmp/pictures "press app" "picture apps"
"""

import argparse
import json
import os
import pathlib
import signal
import socket
import subprocess
import sys
import tempfile

import pretend
from PIL import Image, ImageChops, ImageStat

here = pathlib.Path(__file__).resolve().parent
SERVICES = ("Settings", "Radio", "Stations", "Sound", "System", "Mcp")


class Screen:
    """Everything a test needs. Leave it with `with`, so that nothing it started stays."""

    def __init__(self, program, pictures=None, settings=None, without=(), environment=None, data=None):
        self.program, self.settings = str(program), settings or {}
        self.data = data or here.parent.parent / "data"
        self.folder = tempfile.TemporaryDirectory(prefix="ox62-screen-")
        self.root = pathlib.Path(self.folder.name)
        self.pictures = pathlib.Path(pictures or self.root / "pictures")
        self.asked, self.services = [], {}
        self.bus = f"unix:path={self.root}/bus"
        self.environment = {**os.environ, "OX62_BUS": self.bus, "OX62_ROOT": str(self.root),
                            "OX62_PICTURES": str(self.pictures), "OX62_STILL": "1", "TZ": "UTC", **(environment or {})}
        self.daemon = self.display = self.control = self.spectrum = None
        try:
            self.begin(without)
        except BaseException:
            self.close()
            raise

    def begin(self, without):
        share = self.root / "usr/share"
        share.mkdir(parents=True)
        (share / "ox62").symlink_to(self.data)
        with open(self.root / "bus.log", "w") as log:
            self.daemon = subprocess.Popen(["dbus-daemon", "--session", "--nofork", "--address=" + self.bus], stderr=log)
        pretend.wait_for(lambda: self.connect(self.root / "bus"), "D-Bus didn't start")
        for name in SERVICES:
            if name not in without:
                self.start(name)
        self.start_display()

    def start_display(self):
        with open(self.root / "display.log", "a") as log:
            self.display = subprocess.Popen([self.program], env=self.environment, stderr=log)
        pretend.wait_for(lambda: self.connect(self.root / "run/ox62/screen") or self.display.poll() is not None,
                         "Display didn't start")
        if self.display.poll() is not None:
            raise RuntimeError("Display ended:\n" + self.log())
        self.control.settimeout(60)
        self.answers = self.control.makefile()
        self.rest()

    def connect(self, file):
        if self.control:
            self.control.close()
        self.control = socket.socket(socket.AF_UNIX)
        return self.control.connect_ex(str(file)) == 0

    def close(self):
        for part in (self.control, *self.services.values()):
            if part:
                part.close()
        ended = []
        for process in (self.display, self.daemon):
            if process:
                process.terminate()
                try:
                    ended.append(process.wait(20))
                except subprocess.TimeoutExpired:
                    process.kill()
                    ended.append(process.wait())
        log = self.log()
        self.folder.cleanup()
        if "ERROR: " in log or "runtime error" in log:
            raise RuntimeError("Display's memory check found something:\n" + log)

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.close()

    def log(self):
        file = self.root / "display.log"
        return file.read_text() if file.exists() else ""

    # ---- at the radio

    def do(self, line):
        try:
            self.control.sendall(line.encode() + b"\n")
            answer = self.answers.readline().strip()
        except ConnectionError:
            answer = ""
        if answer != "ok":
            raise RuntimeError(f"{line}: {answer or 'Display ended'}\n{self.log()}")

    def at_once(self, service, what, value, *lines):
        """A service says something and these come from the radio, all before Display looks again."""
        self.display.send_signal(signal.SIGSTOP)
        self.services[service].tell(what, value)
        self.control.sendall("".join(line + "\n" for line in lines).encode())
        self.display.send_signal(signal.SIGCONT)
        for line in lines:
            if (answer := self.answers.readline().strip()) != "ok":
                raise RuntimeError(f"{line}: {answer or 'Display ended'}\n{self.log()}")
        self.rest()

    def rest(self):
        """Until everything has been answered and nothing on the screen changes."""
        self.do("rest")

    def press(self, *keys):
        for key in keys:
            self.do("press " + key)
            self.rest()

    def hold(self, key):
        self.do("hold " + key)
        self.rest()

    def down(self, key):
        self.do("down " + key)
        self.rest()

    def up(self, key):
        self.do("up " + key)
        self.rest()

    def turn(self, knob, clicks):
        self.do(f"turn {knob} {clicks}")
        self.rest()

    def type(self, letters):
        self.do("type " + letters)
        self.rest()

    def passes(self, ms):
        self.do(f"pass {ms}")
        self.rest()

    def says(self, words=""):
        """Checks the words of the message or the card over the screen: "Delete this? | You can't bring it back."."""
        self.do(f"says {words}")

    def shows(self, what, light):
        """Checks what is on the screen: "screen", "rain" or "dark", and with how much light in percent."""
        self.do(f"shows {what} {light}")

    def keyboard(self, there):
        """A real keyboard is plugged in."""
        self.do("keyboard " + ("on" if there else "off"))
        self.rest()

    def glides(self, on=True):
        """Lists and text that grows glide as at the radio, while time passes. Without it they're there at once."""
        self.do("glide " + ("on" if on else "off"))

    def picture(self, name="now"):
        self.do("picture " + name)
        return Image.open(self.pictures / f"{name}.png").convert("RGB")

    def worked(self):
        """The processor time Display has used, in seconds."""
        return int(pathlib.Path(f"/proc/{self.display.pid}/schedstat").read_text().split()[0]) / 1e9

    # ---- the services

    def start(self, name):
        kind = {"Settings": pretend.Settings, "Stations": pretend.Stations}.get(name, pretend.Service)
        service = self.services[name] = kind(self.bus, name, self.asked)
        if name == "Settings":
            service.looks["settings"].update(self.settings)

    def stop(self, name):
        """Comes back when D-Bus has told Display."""
        self.services.pop(name).close()
        with pretend.ox62.Bus(self.bus) as asks:
            pretend.wait_for(lambda: not asks.there(name), f"{name} is still there")
        self.rest()

    def tell(self, service, what, value=None, **changes):
        """What a service says from now on: another value, or only some of its fields."""
        one = self.services[service]
        one.tell(what, {**one.looks[what], **changes} if changes else value)
        self.rest()

    def lines(self, number, centre_hz=None, span_hz=None):
        """The next lines of the spectrum, never more at once than Display can miss."""
        if not self.spectrum:
            self.spectrum = pretend.Spectrum(self.root)
        state = self.services["Radio"].looks["state"] if "Radio" in self.services else None
        state = state if isinstance(state, dict) else {}
        for i in range(number):
            self.spectrum.write(centre_hz or state.get("hz", 14100000), span_hz or state.get("span_hz", 96000))
            if i % 32 == 31 or i == number - 1:
                self.rest()

    def asks(self, service=None):
        """What Display has asked since the last time, without the touches it tells Radio of."""
        asked = [one for one in self.asked if one[1] != "touched"]
        self.asked.clear()
        return asked


def difference(now, kept):
    """Where two pictures differ, as (left, top, right, bottom), or nothing."""
    if now.size != kept.size:
        return (0, 0, *now.size)
    # A graphics driver may round a colour the other way.
    return ImageChops.difference(now, kept).point(lambda level: 255 if level > 6 else 0).getbbox()


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("program")
    parser.add_argument("folder")
    parser.add_argument("--theme", default="matrix")
    parser.add_argument("--set", action="append", default=[], metavar="NAME=VALUE")
    parser.add_argument("command", nargs="+")
    options = parser.parse_args()
    settings = {"display.theme": options.theme}
    for one in options.set:
        name, _, value = one.partition("=")
        try:
            settings[name] = json.loads(value)
        except ValueError:
            settings[name] = value
    pictures = pathlib.Path(options.folder)
    pictures.mkdir(parents=True, exist_ok=True)
    with Screen(options.program, pictures.resolve(), settings) as screen:
        screen.lines(320)
        for command in options.command:
            what, *rest = command.split(" ", 3)
            if what == "tell":
                service, about, value = rest
                value = json.loads(value)
                screen.tell(service, about, value, **(value if isinstance(value, dict) else {}))
            elif what == "lines":
                screen.lines(int(rest[0]))
            else:
                screen.do(command)
                screen.rest()
        asked = screen.asks()
    for door, action, args in asked:
        print(door, action, json.dumps(args))


if __name__ == "__main__":
    sys.exit(main())
