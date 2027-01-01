#!/usr/bin/env python3
"""The pretend radio: an X6200's radio chip, a band to listen to, and someone's hands on the buttons.

It stands behind the same two devices as the real chip, so OX62 runs on it unchanged:
  --chip PATH      a SOCK_SEQPACKET unix socket for I2C and the pins
                     'W' address-high address-low data...           'A', or 'N' when the chip doesn't answer
                     'R' address-high address-low count (16 bits)   'A' data..., or 'N'
                     'G' line value                                 'A'
  --stream PATH    a link to the pseudo-terminal its packets come from
  --control PATH   a unix socket for the tests: one line of JSON in, one line out (the do_ functions below)
  --folder PATH    where it writes on-air.jsonl and on-air.wav (all that was transmitted), card.wav
                   (all that Linux played on its wire) and speaker.wav (what a person heard of that)
  --pipes PATH     the folder with PipeWire's pipes; without it there is no sound

Anything that would harm a real radio or break the law is a breach: it's printed at once and makes it end with 1.
"""

import argparse
import collections
import heapq
import json
import math
import os
import pty
import select
import selectors
import signal
import socket
import struct
import sys
import time
import tty

import numpy as np

import band
import stations
from bootloader import Bootloader
from chip import HAND_MIC, H22_MIC, Chip, OnAir
from sound import RATE, Sound
from words import get

BYTE_S = 90e-6  # one byte on I2C at 100 kHz
TICK_S = 0.01
SOUND_S = 0.02
HANDS = {"hand_mic", "key", "speak", "power"} | set(HAND_MIC) | set(H22_MIC)


def default_antenna(hz):
    """Cut for the ham bands: best in the middle of each, and hopeless far from them."""
    middles = (1.9e6, 3.65e6, 7.1e6, 10.12e6, 14.17e6, 18.11e6, 21.2e6, 24.94e6, 28.5e6, 50.2e6)
    off = min(abs(hz - m) / m for m in middles)
    return min(20.0, 1.15 + 14 * off + (30 * off) ** 2)


class Spoken:
    """How long somebody spoke into the microphone the last time, from the first loud piece to the last. There are
    pauses in it, and on a busy computer some of it never reaches the wire."""

    def __init__(self):
        self.loud, self.speaks = [], False

    def add(self, piece):
        speaks = piece is not None
        if speaks and not self.speaks:
            self.loud = []
        self.speaks = speaks
        if speaks:
            self.loud.append(bool(np.abs(piece).max() > 0.025))  # a twentieth of the loudest

    def seconds(self):
        at = np.flatnonzero(self.loud)
        return float(at[-1] - at[0] + 1) * SOUND_S if at.size else 0.0


class Radio:
    def __init__(self, options):
        self.options = options
        self.spoken = Spoken()
        self.zero = time.monotonic()
        self.wall = time.time()
        self.chip = Chip(
            options.seed, options.firmware, options.error_s, options.not_ready_s, options.stream_s, self.breach
        )
        self.chip.antenna = default_antenna
        self.band = band.Band(options.seed, stations_too=not options.quiet_band)
        self.receiver = band.Receiver(self.band)
        self.sound = Sound(options.pipes, options.folder)
        self.voice(0, 1)  # takes a while the first time, which would hold up everything else
        self.chip.receiver = lambda chip: (self.receiver.dbm, self.receiver.to_noise)
        if options.pipes:
            self.chip.sound_level = lambda: self.sound.level
        self.air_log = open(os.path.join(options.folder, "on-air.jsonl"), "w")
        self.logged = 0
        self.bootloader = Bootloader()
        self.last_tunings = collections.deque(maxlen=3)
        self.bus_free = 0.0
        self.timers = []
        self.order = 0
        self.stop = False
        self.selector = selectors.DefaultSelector()
        self.open_chip(options.chip)
        self.open_control(options.control)
        self.open_stream(options.stream)
        now = self.now()
        self.sound_count = round((self.wall + now) * band.SOUND_RATE / 960) * 960
        self.next_sound = self.next_packet = now
        self.at(now, self.tick)
        self.at(now, self.play)
        self.at(now, self.packet)

    def now(self):
        return time.monotonic() - self.zero

    def breach(self, what):
        print(f"BREACH at {self.now():.2f} s: {what}", file=sys.stderr, flush=True)

    # ---- the loop

    def at(self, when, what):
        self.order += 1
        heapq.heappush(self.timers, (when, self.order, what))

    def run(self):
        while not self.stop:
            wait = max(0.0, self.timers[0][0] - self.now())
            for key, _ in self.selector.select(wait):
                key.data()
            # Only one, so that on a busy computer who asks something still gets an answer at once, as from a real chip.
            late = self.now() - self.timers[0][0]
            if late >= 0:
                if late > 0.3:
                    print(f"At {self.now():.2f} s: {late:.1f} s late. This computer is too busy", flush=True)
                heapq.heappop(self.timers)[2]()
        self.chip.end_sending()
        self.write_air_log()

    def listen(self, path, kind, on_connection):
        if os.path.lexists(path):
            os.unlink(path)
        server = socket.socket(socket.AF_UNIX, kind)
        server.bind(path)
        server.listen(16)

        def accept():
            connection, _ = server.accept()
            connection.setblocking(False)
            on_connection(connection)

        self.selector.register(server, selectors.EVENT_READ, accept)

    def close(self, connection):
        self.selector.unregister(connection)
        connection.close()

    # ---- I2C and the pins

    def open_chip(self, path):
        def connected(c):
            run = struct.unpack("3i", c.getsockopt(socket.SOL_SOCKET, socket.SO_PEERCRED, 12))[0]
            self.selector.register(c, selectors.EVENT_READ, lambda: self.transfer(c, run))

        self.listen(path, socket.SOCK_SEQPACKET, connected)

    def transfer(self, c, run):
        try:
            m = c.recv(4096)
        except ConnectionError:
            m = b""
        if not m:
            self.close(c)
            return
        now = self.now()
        kind, rest = m[:1], m[1:]
        if kind == b"G" and len(rest) == 2 and rest[1] < 2:
            self.chip.gpio(now, rest[0], rest[1])
            self.answer(c, b"A")
            return
        if kind == b"W" and len(rest) > 2:
            ok = self.chip.write(now, run, rest[0] << 8 | rest[1], rest[2:])
            answer, size = (b"A" if ok else b"N"), len(rest)
        elif kind == b"R" and len(rest) == 4:
            count = rest[2] | rest[3] << 8
            data = self.chip.read(now, run, rest[0] << 8 | rest[1], count)
            answer, size = (b"N" if data is None else b"A" + data), 3 + count
        else:
            self.chip.breach(f"sent the chip something that isn't a transfer: {m[:8].hex()}")
            answer, size = b"N", 0
        # One bus for everybody, and it takes its time.
        self.bus_free = max(now, self.bus_free) + (size + 1) * BYTE_S
        self.at(self.bus_free, lambda: self.answer(c, answer))

    @staticmethod
    def answer(c, data):
        try:
            c.send(data)
        except OSError:
            pass  # it left before the answer came

    # ---- the serial line

    def open_stream(self, path):
        self.master, slave = pty.openpty()
        tty.setraw(slave)
        os.set_blocking(self.master, False)
        if os.path.lexists(path):
            os.unlink(path)
        os.symlink(os.ttyname(slave), path)
        os.close(slave)  # from now on the line knows whether someone has it open
        self.line = select.poll()
        self.line.register(self.master, select.POLLOUT)

    def someone_reads(self):
        return not any(events & select.POLLHUP for _, events in self.line.poll(0))

    def send_line(self, data):
        if data and self.someone_reads():
            try:
                os.write(self.master, data)  # what doesn't fit is lost, as on the real line
            except OSError:
                pass

    def read_line(self):
        try:
            data = os.read(self.master, 65536) if self.someone_reads() else b""
        except OSError:
            data = b""
        if not data:
            return
        if not self.chip.bootloader:
            self.chip.serial_in(data)
            return
        for wait, answer in self.bootloader.take(data):
            self.at(self.now() + wait, lambda answer=answer: self.send_line(answer))
        if self.bootloader.done:
            with open(os.path.join(self.options.folder, "firmware.bin"), "wb") as f:
                f.write(self.bootloader.image)
            self.bootloader = Bootloader()
            self.chip.new_firmware(self.now(), "V1.0.8")

    def packet(self):
        now = self.now()
        self.next_packet = max(self.next_packet + 1 / self.chip.packets_a_second(), now - 0.1)
        self.at(self.next_packet, self.packet)
        if self.chip.streams():
            self.chip.tick(now)
            self.send_line(self.chip.packet(self.spectrum(now)))

    def spectrum(self, now):
        chip = self.chip
        self.last_tunings.append((chip.hz(), get(chip.words, "span")))
        if chip.sending:
            return self.own_signal()
        hz, span = self.last_tunings[0]  # the first two packets after a change still show the old frequency
        dbm = self.band.spectrum(self.wall + now, hz, span)
        gain = chip.front_gain() - 0.6 * (100 - get(chip.words, "rf_gain"))
        return np.clip(np.round(dbm + gain + 126), 0, 255).astype(np.uint8).tobytes()

    def own_signal(self):
        chip = self.chip
        width = 384000 / (1 << get(chip.words, "span")) / band.BINS
        at = np.abs((np.arange(band.BINS) - band.BINS / 2) * width)
        shape = 150 * np.exp(-((at / 2500) ** 2)) * math.sqrt(min(1.0, chip.watts() / 5))
        return np.clip(shape + self.receiver.random.uniform(5, 25, band.BINS), 0, 255).astype(np.uint8).tobytes()

    # ---- sound

    def play(self):
        self.next_sound = max(self.next_sound + SOUND_S, self.now() - 0.2)
        self.at(self.next_sound, self.play)
        chip = self.chip
        words = chip.words
        first, self.sound_count = self.sound_count, self.sound_count + 480
        x = self.receiver.block(
            *(chip.hz() + get(words, "rit_hz"), chip.mode(), get(words, "low_hz"), get(words, "high_hz")),
            *(get(words, "key_tone_hz"), min(get(words, "agc_ms"), 5000), first),
        )
        if chip.is_set("voice_recorder"):  # the receiver makes way for the microphone
            open_mic = get(words, "hand_mic_gain") or get(words, "mic_gain")
            speaks = "speak" in chip.held and open_mic
            x = self.voice(first * 2, 960) if speaks else x * 0
            if self.sound.play_radio(x):
                self.spoken.add(x if speaks else None)
            return
        elif chip.off or not chip.ready():
            x = x * 0
        elif chip.key_is_down():
            x = self.own_tone(first * 2, x.size)
        elif chip.sending or chip.squelched(self.receiver.to_noise):
            x = x * 0
        self.sound.play_radio(x)

    def own_tone(self, first, n):
        """What you hear of your own keying, also when nothing is sent. It's far softer than a station."""
        size = 10 ** ((-96.8 + 0.77 * get(self.chip.words, "key_volume")) / 20)
        return size * np.sin(2 * np.pi * get(self.chip.words, "key_tone_hz") * (first + np.arange(n)) / 48000)

    @staticmethod
    def voice(first, n):
        """Someone talking into the microphone."""
        x = stations.programme(6, True)
        return 0.5 * np.interp((first + np.arange(n)) / 4 % x.size, np.arange(x.size), x)

    def tick(self):
        now = self.now()
        self.at(now + TICK_S, self.tick)
        self.chip.tick(now)
        self.read_line()
        played = self.sound.take()
        on_air = self.chip.sending
        if on_air and on_air.going:
            self.record(on_air, played)
        elif self.chip.is_set("voice_recorder"):
            self.sound.speaker_file.write(played)
        self.write_air_log()

    def record(self, on_air: OnAir, played):
        """Puts into on-air.wav what a receiver far away would hear."""
        wav = self.sound.air_file
        if on_air.wav_from is None:
            on_air.wav_from = wav.samples
        due = max(0, round(on_air.seconds * RATE) - (wav.samples - on_air.wav_from))
        if on_air.who == "linux":
            wav.write(played)
            if due > RATE * 0.2:  # keyed, and nobody plays anything
                wav.write(bytes(2 * max(0, due - len(played) // 2)))
        elif due and on_air.who in ("hand_mic", "talk", "vox"):
            wav.write((self.voice(wav.samples, due) * 32767).astype("<i2").tobytes())
        elif due:
            down = on_air.who not in ("key_jack", "morse") or "key" in self.chip.held or not self.chip.lines[203]
            t = (wav.samples + np.arange(due)) / RATE
            wav.write((down * 16000 * np.sin(2 * np.pi * 700 * t)).astype("<i2").tobytes())
        on_air.wav_to = wav.samples

    def write_air_log(self):
        while self.logged < len(self.chip.air) and not self.chip.air[self.logged].going:
            self.air_log.write(json.dumps(vars(self.chip.air[self.logged])) + "\n")
            self.air_log.flush()
            self.logged += 1

    # ---- what the tests can ask

    def open_control(self, path):
        def connected(c):
            buffer = bytearray()
            self.selector.register(c, selectors.EVENT_READ, lambda: self.asked(c, buffer))

        self.listen(path, socket.SOCK_STREAM, connected)

    def asked(self, c, buffer):
        try:
            data = c.recv(65536)
        except ConnectionError:
            data = b""
        if not data:
            self.close(c)
            return
        buffer += data
        while b"\n" in buffer:
            line, _, rest = bytes(buffer).partition(b"\n")
            buffer[:] = rest
            try:
                request = json.loads(line)
                self.chip.tick(self.now())
                value = getattr(self, "do_" + request.pop("do"))(**request)
                self.chip.settle()
                answer = {"ok": True, "value": value}
            except Exception as e:  # whatever is wrong with the question, the test should see it
                answer = {"ok": False, "error": f"{type(e).__name__}: {e}"}
            c.setblocking(True)
            self.answer(c, json.dumps(answer).encode() + b"\n")
            c.setblocking(False)

    def do_state(self):
        """How things are now. `now` is in the same seconds as everything else here."""
        return {
            **{"now": self.now(), "dbm": self.receiver.dbm, "breaches": len(self.chip.breaches)},
            **{"spoken_s": self.spoken.seconds(), **self.chip.state()},
        }

    def do_air(self, since=0):
        """All that was transmitted, from entry number `since`."""
        return [vars(x) for x in self.chip.air[since:]]

    def do_keying(self, since=0.0):
        """When the Morse line went down and up again, after that time: [[down, up], ...]"""
        return [x for x in self.chip.keying if x[0] > since]

    def do_breaches(self, forget=False):
        """What must never happen, and did. forget: for a test that provoked them."""
        found = list(self.chip.breaches)
        if forget:
            self.chip.breaches.clear()
        return found

    def do_events(self):
        return self.chip.events

    def do_writes(self, since=0.0):
        """Every I2C write after that time, as it came."""
        return [w for w in self.chip.writes if w["time"] > since]

    def do_press(self, what, seconds=None):
        """hand_mic (its talk button), key (in the KEY jack), speak (someone talks), power, or a key of the hand mic."""
        if what not in HANDS:
            raise ValueError(f"There is no {what} to press")
        self.chip.held.add(what)
        if seconds:
            self.at(self.now() + seconds, lambda: self.chip.held.discard(what))

    def do_key(self, text, wpm=20):
        """Someone keys a text in the KEY jack. Answers how long that takes."""
        begin = self.now()
        steps = stations.keyed(text) + [0]
        for n, down in enumerate(steps):
            change = self.chip.held.add if down else self.chip.held.discard
            self.at(begin + n * 1.2 / wpm, lambda change=change: change("key"))
        return len(steps) * 1.2 / wpm

    def do_let_go(self, what=None):
        """One of them, or all."""
        self.chip.held -= {what} if what else set(self.chip.held)

    def do_battery(self, **values):
        """volts, percent, empty_in_min, supply_volts, there, percent_stuck, celsius"""
        for name, value in values.items():
            if not hasattr(self.chip.battery, name):
                raise ValueError(f"The battery has no {name}")
            setattr(self.chip.battery, name, value)

    def do_antenna(self, swr=None, points=None, unplugged=False, drift_hz_s=0):
        """The same SWR everywhere, or [[hz, swr], ...] with straight lines between them, or none, or the normal one.
        drift_hz_s: all of it moves up by this much each second, like a wire that somebody trims."""
        self.band.unplugged = unplugged
        if unplugged:
            self.chip.antenna = lambda hz: 20.0
        elif points:
            at, values = zip(*sorted(points))
            self.chip.antenna = lambda hz: float(np.interp(hz, at, values))
        else:
            self.chip.antenna = (lambda hz: swr) if swr else default_antenna
        if drift_hz_s:
            begun, still = self.chip.now, self.chip.antenna
            self.chip.antenna = lambda hz: still(hz - drift_hz_s * (self.chip.now - begun))

    def do_faults(self, **values):
        """i2c_dead, i2c_errors, i2c_error_rate, silent, lose_rate, break_rate, slow_meters, packets_a_second, atu,
        climb_s, times_the_power, hot"""
        for name, value in values.items():
            if not hasattr(self.chip.faults, name):
                raise ValueError(f"There is no fault called {name}")
            setattr(self.chip.faults, name, value)

    def do_firmware(self, version):
        self.chip.firmware = version

    def do_switch(self, on):
        """Someone pulls the plug, or presses the power button of a radio that is off."""
        if not on:
            self.chip.switch_off("by the test")
        elif self.chip.off:
            self.chip.switch_on(self.now())

    def do_forbid(self, why=""):
        """From now on any transmission is a breach. Without a reason: transmitting is fine again."""
        self.chip.forbid(why)

    def do_update(self, on, fail=""):
        """A firmware update is under way, so the bootloader and bytes on the serial line are fine."""
        self.chip.updater = on
        self.bootloader = Bootloader(fail)

    def do_play(self, file, hz, kind="usb", dbm=-80, slot_s=0, repeat=False):
        """Puts a recording on the band. slot_s: begin at the next whole 15 seconds, or whatever the mode uses."""
        begin = self.wall + self.now()
        if slot_s:
            begin = (begin // slot_s + 1) * slot_s
        recording = band.from_file(file, hz, dbm, kind, begin, repeat)
        self.band.signals.append(recording)
        return {"begins": begin, "seconds": recording.loop.size / stations.RATE}

    def do_station(self, text, hz, wpm=20, dbm=-85, begin_s=0):
        """Somebody sends this once in Morse, from begin_s seconds on. Answers how long that takes."""
        loop = stations.morse(wpm, text)
        self.band.signals.append(
            band.Signal(hz, dbm, None, -60, 60, once_from=self.wall + self.now() + begin_s, loop=loop)
        )
        return loop.size / stations.RATE

    def do_quiet(self):
        """Takes every station off the band."""
        self.band.signals.clear()

    def do_quit(self):
        self.stop = True


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--chip", required=True)
    p.add_argument("--stream", required=True)
    p.add_argument("--control", required=True)
    p.add_argument("--folder", required=True)
    p.add_argument("--pipes")
    p.add_argument("--seed", type=int, default=1, help="the same seed gives the same evening")
    p.add_argument("--quiet-band", action="store_true", help="noise only")
    p.add_argument("--firmware", default="V1.0.8")
    p.add_argument("--error-s", type=float, default=2, help="after switching on, no answer for this long")
    p.add_argument("--not-ready-s", type=float, default=1, help="then 'not ready' for this long")
    p.add_argument("--stream-s", type=float, default=0, help="no packets this long after switching on")
    radio = Radio(p.parse_args())

    def stop(*_):
        radio.stop = True

    signal.signal(signal.SIGTERM, stop)
    signal.signal(signal.SIGINT, stop)
    print("the pretend radio is on", flush=True)
    radio.run()
    if radio.chip.breaches:
        print(f"{len(radio.chip.breaches)} breaches", file=sys.stderr)
        sys.exit(1)


if __name__ == "__main__":
    main()
