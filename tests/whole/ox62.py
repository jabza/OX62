#!/usr/bin/env python3
"""Talks to OX62's services over D-Bus, and to the pretend radio, for the tests and for trying things by hand:

    ox62.py Radio look state
    ox62.py Radio listen tune hz=7074000
    ox62.py pretend press what=hand_mic seconds=2

run-here.sh says where they are: OX62_BUS and OX62_PRETEND. D-Bus is spoken here directly, because a lease ends when the
program that has it ends, and a command like busctl ends at once.
"""

import json
import os
import socket
import struct
import sys
import threading
import time

DOORS = {
    "look": ("org.ox62.Look1", "Get"),
    "listen": ("org.ox62.Listen1", "Do"),
    "change": ("org.ox62.Change1", "Do"),
    "send": ("org.ox62.Send1", "Do"),
}
CALL, ANSWER, ERROR, SIGNAL = 1, 2, 3, 4
PATH, INTERFACE, MEMBER, ERROR_NAME, REPLY_TO, DESTINATION, SENDER, SIGNATURE = range(1, 9)


class Refused(Exception):
    """The service said no, with a sentence for a person."""


class Failed(Exception):
    """Anything else: no such service, no such action, no answer in time."""


def pad(data, to):
    data.extend(bytes(-len(data) % to))


def put_text(data, text):
    raw = text.encode()
    pad(data, 4)
    data.extend(struct.pack("<I", len(raw)) + raw + b"\0")


def message(kind, serial, fields, *values):
    """values are texts, or whole numbers for D-Bus itself."""
    head = bytearray()
    if values:
        fields = {**fields, SIGNATURE: "".join("u" if isinstance(v, int) else "s" for v in values)}
    for code, value in fields.items():
        pad(head, 8)
        if code == SIGNATURE:
            head.extend(bytes([code, 1]) + b"g\0" + bytes([len(value)]) + value.encode() + b"\0")
        else:
            head.extend(bytes([code, 1]) + (b"o\0" if code == PATH else b"s\0"))
            put_text(head, value)
    body = bytearray()
    for value in values:
        if isinstance(value, int):
            pad(body, 4)
            body.extend(struct.pack("<I", value))
        else:
            put_text(body, value)
    whole = bytearray(struct.pack("<cBBBIII", b"l", kind, 0, 1, len(body), serial, len(head)) + head)
    pad(whole, 8)
    return bytes(whole + body)


class Reader:
    def __init__(self, data, at=0):
        self.data, self.at = data, at

    def number(self):
        self.at += -self.at % 4
        self.at += 4
        return struct.unpack_from("<I", self.data, self.at - 4)[0]

    def text(self):
        size = self.number()
        self.at += size + 1
        return self.data[self.at - size - 1 : self.at - 1].decode()

    def signature(self):
        size = self.data[self.at]
        self.at += size + 2
        return self.data[self.at - size - 1 : self.at - 1].decode()

    def one(self, kind):
        return self.signature() if kind == "g" else self.text() if kind in "so" else self.number()


class Bus:
    """One connection, which counts as one program: closing it ends every lease it has."""

    def __init__(self, address=None, service=None):
        """With a service's name, like "Web", the others take it for that one. It must not be running."""
        address = address or os.environ["OX62_BUS"]
        self.socket = socket.socket(socket.AF_UNIX)
        self.socket.connect(address.partition("unix:path=")[2].partition(",")[0])
        uid = str(os.getuid()).encode().hex()
        self.socket.sendall(b"\0AUTH EXTERNAL " + uid.encode() + b"\r\n")
        if not self.socket.recv(4096).startswith(b"OK"):
            raise Failed("D-Bus doesn't let us in")
        self.socket.sendall(b"BEGIN\r\n")
        self.changed = threading.Condition()
        self.writing = threading.Lock()
        self.serial = 0
        self.answers = {}
        self.signals = []  # (service, what, value, when)
        self.closed = False
        threading.Thread(target=self.read, daemon=True).start()
        self.name = self.daemon("Hello")
        if service and self.daemon("RequestName", f"org.ox62.{service}", 4) != 1:  # 4: or not at all
            raise Failed(f"{service} is running")

    def close(self):
        self.closed = True
        try:
            self.socket.shutdown(socket.SHUT_RDWR)
        except OSError:
            pass
        self.socket.close()

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.close()

    def read(self):
        def exactly(n):
            data = bytearray()
            while len(data) < n:
                part = self.socket.recv(n - len(data))
                if not part:
                    raise ConnectionError
                data += part
            return bytes(data)

        try:
            while True:
                first = exactly(16)
                _, kind, _, _, body_size, _, fields_size = struct.unpack("<cBBBIII", first)
                rest = exactly(fields_size + -fields_size % 8 + body_size)
                self.take(kind, first + rest, 16 + fields_size)
        except (OSError, ConnectionError):
            with self.changed:
                self.closed = True
                self.changed.notify_all()

    def take(self, kind, data, fields_end):
        r = Reader(data, 16)
        fields = {}
        while r.at < fields_end:
            r.at += -r.at % 8
            code = data[r.at]
            r.at += 1
            fields[code] = r.one(r.signature())
        r.at += -r.at % 8
        body = [r.one(c) for c in fields.get(SIGNATURE, "")]
        with self.changed:
            if kind in (ANSWER, ERROR):
                self.answers[fields[REPLY_TO]] = (kind, fields.get(ERROR_NAME), body)
            elif kind == SIGNAL and fields.get(INTERFACE) == "org.ox62.Look1":
                service = fields[PATH].rpartition("/")[2]
                self.signals.append((service, body[0], json.loads(body[1]), time.monotonic()))
            self.changed.notify_all()

    def ask(self, destination, path, interface, member, texts, limit_s):
        with self.changed:
            self.serial += 1
            serial = self.serial
        fields = {PATH: path, INTERFACE: interface, MEMBER: member, DESTINATION: destination}
        with self.writing:
            self.socket.sendall(message(CALL, serial, fields, *texts))
        with self.changed:
            if not self.changed.wait_for(lambda: serial in self.answers or self.closed, limit_s):
                raise Failed(f"{destination} {member} {texts}: no answer in {limit_s} s")
            if serial not in self.answers:
                raise Failed("D-Bus is gone")
            kind, error, body = self.answers.pop(serial)
        if kind == ERROR:
            text = body[0] if body and isinstance(body[0], str) else ""
            raise Refused(text) if error == "org.ox62.Refused" else Failed(f"{error}: {text}")
        return body[0] if body else None

    def daemon(self, member, *texts):
        return self.ask("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", member, texts, 5)

    def call(self, service, door, what, args=None, limit_s=5):
        interface, member = DOORS[door]
        texts = (what, json.dumps(args or {}))
        return json.loads(self.ask(f"org.ox62.{service}", f"/org/ox62/{service}", interface, member, texts, limit_s))

    def look(self, service, what, **args):
        return self.call(service, "look", what, args)

    def listen(self, service, what, **args):
        return self.call(service, "listen", what, args)

    def change(self, service, what, args=None, **more):
        return self.call(service, "change", what, {**(args or {}), **more})

    def send(self, service, what, **args):
        return self.call(service, "send", what, args)

    def goes_on(self, door, what, **args):
        """Radio ends what is sent, and what a page controls, when it isn't told again and again that it goes on."""

        def run():
            try:
                while not self.closed:
                    self.call("Radio", door, what, args)
                    time.sleep(0.25)
            except (Refused, Failed, OSError):
                pass  # it's over

        threading.Thread(target=run, daemon=True).start()

    def there(self, service):
        return bool(self.daemon("NameHasOwner", f"org.ox62.{service}"))

    def process(self, service):
        """The process number of the program that has this name now."""
        return self.daemon("GetConnectionUnixProcessID", f"org.ox62.{service}")

    def follow(self, service):
        """From now on self.signals gets what this service tells everyone."""
        path = f"/org/ox62/{service}"
        self.daemon("AddMatch", f"type='signal',path='{path}',interface='org.ox62.Look1',member='Changed'")


class Pretend:
    """The pretend radio. Each do_ function in tests/pretend/radio.py can be called here by its name."""

    def __init__(self, path=None):
        self.socket = socket.socket(socket.AF_UNIX)
        self.socket.connect(path or os.environ["OX62_PRETEND"])
        self.file = self.socket.makefile("rb")

    def close(self):
        self.file.close()
        self.socket.close()

    def __getattr__(self, name):
        def ask(**args):
            self.socket.sendall(json.dumps({"do": name, **args}).encode() + b"\n")
            answer = json.loads(self.file.readline() or b'{"ok": false, "error": "The pretend radio is gone"}')
            if not answer["ok"]:
                raise Failed(f"pretend {name}: {answer['error']}")
            return answer["value"]

        return ask


def until(what, limit_s=5, every_s=0.02):
    """Waits until what() is true, and gives its answer; or its last answer when the time is up."""
    end = time.monotonic() + limit_s
    while not (answer := what()) and time.monotonic() < end:
        time.sleep(every_s)
    return answer


def ready(names, limit_s=60):
    """Waits until every one of these services answers, and Radio's chip too."""
    bus = Bus()
    end = time.monotonic() + limit_s
    for name in names:
        if not until(lambda: bus.there(name), end - time.monotonic()):
            sys.exit(f"{name} doesn't answer")
    # It has no firmware to show before the chip has begun.
    if "Radio" in names and not until(lambda: bus.look("Radio", "chip")["firmware"], end - time.monotonic()):
        sys.exit("Radio doesn't hear from the chip")


def main():
    def value(text):
        try:
            return json.loads(text)
        except ValueError:
            return text

    words = [a for a in sys.argv[1:] if "=" not in a]
    args = {k: value(v) for k, _, v in (a.partition("=") for a in sys.argv[1:] if "=" in a)}
    try:
        if words and words[0] == "ready":
            return ready(words[1:])
        if len(words) == 2 and words[0] == "pretend":
            answer = getattr(Pretend(), words[1])(**args)
        elif len(words) == 3 and words[1] in DOORS:
            answer = Bus().call(*words, args)
        else:
            sys.exit(__doc__)
    except (Refused, Failed) as e:
        sys.exit(f"{type(e).__name__}: {e}")
    print(json.dumps(answer, indent=2, ensure_ascii=False))


if __name__ == "__main__":
    main()
