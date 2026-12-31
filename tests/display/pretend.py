"""Pretend services on a D-Bus of their own, for Display's tests. What they say is in answers/, one file for each
service, as docs/services.md describes it:

    look      what it says about itself; tell() changes it, and Display hears that
    answers   what it says to a request, when that is more than yes
"""

import json
import mmap
import os
import pathlib
import struct
import sys
import time

import numpy as np

here = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(here.parent / "whole"))
import broadcasts
import ox62

REPLACE_NOTHING = struct.pack("<I", 4)  # RequestName: don't wait when somebody else has it


class Service(ox62.Bus):
    """One pretend service. Its requests are kept in `asked`, as (door, action, arguments)."""

    def __init__(self, address, name, asked):
        self.service, self.asked = name, asked
        known = json.loads((here / "answers" / f"{name.lower()}.json").read_text())
        self.looks, self.does = known["look"], known.get("answers", {})
        self.refuses = {}
        self.waits, self.waiting = set(), []  # what isn't answered before answer_now()
        super().__init__(address)
        self.call_daemon("RequestName", "su", f"org.ox62.{name}", REPLACE_NOTHING)

    def call_daemon(self, member, signature, text, rest):
        head = {ox62.PATH: "/org/freedesktop/DBus", ox62.INTERFACE: "org.freedesktop.DBus", ox62.MEMBER: member,
                ox62.DESTINATION: "org.freedesktop.DBus"}
        body = bytearray()
        ox62.put_text(body, text)
        ox62.pad(body, 4)
        self.write(ox62.CALL, head, signature, bytes(body) + rest)

    def write(self, kind, fields, signature="", body=b"", reply_to=None):
        head = bytearray()
        for code, value in fields.items():
            ox62.pad(head, 8)
            head.extend(bytes([code, 1]) + (b"o\0" if code == ox62.PATH else b"s\0"))
            ox62.put_text(head, value)
        if reply_to is not None:
            ox62.pad(head, 8)
            head.extend(bytes([ox62.REPLY_TO, 1]) + b"u\0" + struct.pack("<I", reply_to))
        if signature:
            ox62.pad(head, 8)
            head.extend(bytes([ox62.SIGNATURE, 1]) + b"g\0" + bytes([len(signature)]) + signature.encode() + b"\0")
        with self.changed:
            self.serial += 1
            whole = bytearray(struct.pack("<cBBBIII", b"l", kind, 0, 1, len(body), self.serial, len(head)) + head)
        ox62.pad(whole, 8)
        self.socket.sendall(bytes(whole) + body)

    def write_texts(self, kind, fields, *texts, reply_to=None):
        body = bytearray()
        for text in texts:
            ox62.put_text(body, text)
        self.write(kind, fields, "s" * len(texts), bytes(body), reply_to)

    def take(self, kind, data, fields_end):
        if kind != ox62.CALL:
            return super().take(kind, data, fields_end)
        reader, fields = ox62.Reader(data, 16), {}
        while reader.at < fields_end:
            reader.at += -reader.at % 8
            code = data[reader.at]
            reader.at += 1
            fields[code] = reader.one(reader.signature())
        reader.at += -reader.at % 8
        what, args = reader.text(), json.loads(reader.text() or "{}")
        door = fields[ox62.INTERFACE].removeprefix("org.ox62.").removesuffix("1").lower()
        answer = self.look(what, args) if door == "look" else self.obey(door, what, args)
        serial, back = struct.unpack_from("<I", data, 8)[0], {ox62.DESTINATION: fields[ox62.SENDER]}
        if isinstance(answer, ox62.Refused):
            answer = (ox62.ERROR, {**back, ox62.ERROR_NAME: "org.ox62.Refused"}, str(answer))
        else:
            answer = (ox62.ANSWER, back, json.dumps(answer))
        if what in self.waits:
            self.waiting.append((answer, serial))
        else:
            self.write_texts(*answer, reply_to=serial)

    def answer_now(self):
        """Whatever has waited is answered. Screen.rest() waits for that, so a test only has do() until then."""
        self.waits = set()
        while self.waiting:
            answer, serial = self.waiting.pop(0)
            self.write_texts(*answer, reply_to=serial)

    def look(self, what, args):
        return self.looks.get(what)

    def obey(self, door, action, args):
        self.asked.append((door, action, args))
        if action in self.refuses:
            return ox62.Refused(self.refuses[action])
        return self.does.get(action)

    def tell(self, what, value):
        self.looks[what] = value
        fields = {ox62.PATH: f"/org/ox62/{self.service}", ox62.INTERFACE: "org.ox62.Look1", ox62.MEMBER: "Changed"}
        self.write_texts(ox62.SIGNAL, fields, what, json.dumps(value))


class Settings(Service):
    """The only one that has to do what it's asked: a switch that doesn't switch would hide a mistake."""

    def __init__(self, address, name, asked):
        super().__init__(address, name, asked)
        self.looks["settings"] = {**start_values(), **self.looks["settings"]}
        self.kept = {}

    def look(self, what, args):
        keeps = what == "kept" and "kept" not in self.looks  # or a test says what is kept
        return self.kept.get(args["name"]) if keeps else super().look(what, args)

    def obey(self, door, action, args):
        answer = super().obey(door, action, args)
        if action == "set" and answer is None:
            self.looks["settings"].update(args)
            self.tell("settings", self.looks["settings"])
        elif action == "keep":
            self.kept[args["name"]] = args["value"]
        return answer


def start_values():
    """Every setting as it is when the radio is new, but for RX only: most of the pictures are of a radio that may
    send."""
    values = {}

    def add(rows):
        for row in rows:
            if "start" in row:
                values[row["name"]] = row["start"]
            add(row.get("inside", []))

    add(json.loads((here.parent.parent / "data" / "settings.json").read_text()))
    values["transmit.rx_only"] = False
    return values


class Stations(Service):
    """Its `name` knows who is on a frequency: each one in the file stands under its hertz. What the Broadcasts app asks
    is in `world`, unless the test says otherwise."""

    def __init__(self, address, name, asked):
        self.world = broadcasts.World()
        super().__init__(address, name, asked)

    def look(self, what, args):
        if what not in self.looks and hasattr(self.world, "look_" + what):
            return self.world.look(what, args)
        value = super().look(what, args)
        return value.get(str(args["hz"]), value["else"]) if what == "name" else value

    def news(self, *whats):
        """There is something new in the world: Display asks again."""
        for what in whats:
            fields = {ox62.PATH: "/org/ox62/Stations", ox62.INTERFACE: "org.ox62.Look1", ox62.MEMBER: "Changed"}
            self.write_texts(ox62.SIGNAL, fields, what, "null")


class Spectrum:
    """Radio's lines, in the shared memory of src/common/ring.hpp: a piece of the 20 m band with some life in it."""

    POINTS, LINES, HEAD = 512, 64, 32
    SLOT = 40 + POINTS * 4

    def __init__(self, root):
        self.file = pathlib.Path(root) / "run/ox62/spectrum"
        self.file.parent.mkdir(parents=True, exist_ok=True)
        size = self.HEAD + self.LINES * self.SLOT
        self.file.write_bytes(struct.pack("<IIII", 0x4F583631, self.POINTS, self.LINES, self.SLOT).ljust(size, b"\0"))
        with open(self.file, "r+b") as file:
            self.map = mmap.mmap(file.fileno(), size)
        self.number, self.random = 0, np.random.default_rng(62)

    def write(self, centre_hz, span_hz, sending=False):
        line = self.band(self.number / 28, centre_hz, span_hz)
        self.number += 1
        at = self.HEAD + self.number % self.LINES * self.SLOT
        self.map[at : at + 8] = bytes(8)
        time_us = 1798675200_000000 + self.number * 1_000_000 // 28
        slot = struct.pack("<QqddII", self.number, time_us, centre_hz, span_hz, sending, 0)
        slot += line.astype("<f4").tobytes()
        self.map[at + 8 : at + self.SLOT] = slot[8:]
        self.map[at : at + 8] = slot[:8]
        self.map[16:24] = struct.pack("<Q", self.number)

    def close(self):
        self.map[24:28] = struct.pack("<I", 1)

    def band(self, now, centre_hz, span_hz):
        db = self.random.normal(-124, 2.2, self.POINTS)
        hz = centre_hz + ((np.arange(self.POINTS) + 0.5) / self.POINTS - 0.5) * span_hz

        def add(low, high, dbm, rough):
            here = (hz >= low - span_hz / self.POINTS) & (hz <= high)
            db[here] = np.maximum(db[here], dbm + self.random.normal(0, rough, here.sum()))

        def keyed(speed, pattern):
            return pattern >> int(now * speed) % 24 & 1

        def talk(a, b, c):
            return abs(np.sin(now * a) * np.sin(now * b + c)) ** 0.4

        if keyed(7, 0x5D1D75):
            add(14056200, 14056700, -92, 1)
        if keyed(9, 0x1757D5):
            add(14061700, 14062200, -99, 1)
        if keyed(6, 0x75D5D1):
            add(14066000, 14066500, -95, 1)
        for i in range(10):
            if now % 7.5 < 6.3 and (int(now / 7.5) + i) % 3:
                add(14074000 + i * 320, 14074060 + i * 320, -88 + i * 7 % 15, 1)
        if keyed(5, 0x3F5D77):
            add(14082400, 14082900, -104, 1)
        add(14096050, 14096150, -114, 1)
        add(14117000, 14120000, -112 + 32 * talk(2.1, 5.3, 1), 5)
        add(14124200, 14127000, -114 + 20 * talk(1.3, 6.1, 2), 4)
        add(14132000, 14135100, -106 + 38 * talk(1.7, 4.7, 2), 5)
        add(14142500, 14145600, -112 + 26 * talk(2.3, 5.9, 0), 5)
        return db


def wait_for(there, what, limit_s=20):
    end = time.monotonic() + limit_s
    while not there():
        if time.monotonic() > end:
            raise TimeoutError(what)
        time.sleep(0.01)
