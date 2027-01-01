#!/usr/bin/env python3
"""Checks the pretend radio itself: a pretend radio that forgives a mistake hides it."""

import binascii
import os
import socket
import struct
import subprocess
import sys
import tempfile
import time
import tty
import unittest
import wave
from types import SimpleNamespace

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "../whole")]

import band  # noqa: E402
import chip  # noqa: E402
import radio  # noqa: E402
import sound  # noqa: E402
import words  # noqa: E402
from bootloader import Bootloader  # noqa: E402
from ox62 import Failed, Pretend, until  # noqa: E402

GOOD = {
    1: 14100000, 7: 7100000, 4: 2, 10: 0, 14: 30, 15: 50 << 8 | 100, 20: 0x141E0A0A, 21: 0x12, 28: 500,
    30: 0x00FA0ABE, 33: 0x052BC50F, 34: 0x001E0064, 41: 0x0EEC0D20,
}  # fmt: skip


class Linux:
    """What the Radio service would do: writes the block every second, from a copy of its own."""

    def __init__(self, **options):
        self.chip = chip.Chip(error_s=0, not_ready_s=0, on_breach=lambda what: None, **options)
        self.words = [GOOD.get(n, 0) for n in range(54)]
        self.now = 1.0
        self.last = 0.0
        self.write(0, struct.pack("<54I", *self.words))

    def write(self, address, data, run=1):
        return self.chip.write(self.now, run, address, data)

    def set(self, n, value):
        self.words[n] = value
        return self.write(n * 4, struct.pack("<I", value))

    def go(self, seconds, block=True):
        end = self.now + seconds
        while self.now < end:
            self.now += 0.01
            if block and self.now - self.last >= 1:
                self.last = self.now
                self.write(0, struct.pack("<54I", *self.words))
            self.chip.tick(self.now)

    def breaches(self):
        found = " / ".join(b["what"] for b in self.chip.breaches)
        self.chip.breaches.clear()
        return found


def checksum_slowly(p):
    """Straight from the description of the link."""
    c = 0xFFFFFFFF
    for w in range(137):
        for b in (3, 2, 1, 0):
            c ^= p[w * 4 + b] << 24
            for _ in range(8):
                c = (c << 1 ^ 0x04C11DB7 if c & 0x80000000 else c << 1) & 0xFFFFFFFF
    return c


def unpack(line):
    return line.removesuffix(b"\xc0").replace(b"\xdb\xdc", b"\xc0").replace(b"\xdb\xdd", b"\xdb")


class Words(unittest.TestCase):
    def test_as_seen_from_xiegus_own_app(self):
        rows = {  # from section 16 of the notes on the link
            0x00FA0ABE: {"low_hz": 250, "high_hz": 2750},
            0xF0600FA0: {"low_hz": -4000, "high_hz": 4000},
        }
        for value, fields in rows.items():
            block = [0] * 54
            block[30] = value
            self.assertEqual({k: words.get(block, k) for k in fields}, fields)
        block = [0] * 54
        block[33], block[42], block[37], block[22] = 0x252BC50F, 0xFFFFFF88, 0x02A0001B, 0x047D0F32
        seen = words.decode(block)
        for name, value in {
            "key_wpm": 15, "key_kind": 1, "key_iambic": 1, "key_tone_hz": 700, "key_volume": 10, "key_trainer": 1,
            "rit_hz": -120, "mic_tone_1_db": -5, "mic_tone_5_db": 10, "mic_tone_on": 1,
            "vox": 1, "vox_sensitivity": 50, "vox_ignore_speaker": 30, "vox_stop_ms": 500,
        }.items():  # fmt: skip
            self.assertEqual(seen[name], value, name)


class Breaches(unittest.TestCase):
    def setUp(self):
        self.linux = Linux()
        self.assertEqual(self.linux.breaches(), "")

    def seen(self, text):
        self.assertIn(text, self.linux.breaches())

    def test_commands(self):
        self.linux.write(0xFFFE, b"\x05\x80")
        self.seen("0x8005")
        self.linux.write(0xFFFE, b"\x0a\x80")
        self.seen("bootloader")
        self.assertIsNone(self.linux.chip.read(self.linux.now, 1, 0x2000, 1))

    def test_places_and_sizes(self):
        self.linux.write(0x4010, b"\0\0\0\0")
        self.seen("0x4010")
        self.linux.write(0x31, b"\0\0\0\0")
        self.seen("only whole words")
        self.linux.write(0x30, b"\0\0")
        self.seen("only whole words")
        self.linux.write(0xD4, bytes(8))
        self.seen("only whole words")

    def test_values(self):
        self.linux.set(12, 0x8000)
        self.seen("calibration bit")
        self.linux.set(12, 2)  # split, which this firmware ignores
        self.seen("must stay 0")
        self.linux.set(41, 0)
        self.seen("bias 0")
        self.linux.set(41, 3697 | 3820 << 16)
        self.seen("bias 3697")
        self.linux.set(15, 90 << 8)
        self.seen("tenth_watts is 90")
        self.linux.set(43, 1501)
        self.seen("xit_hz is 1501")
        self.linux.set(32, 0x100)
        self.seen("must stay 0")

    def test_bias_of_0_from_the_start(self):
        block = [GOOD.get(n, 0) for n in range(54)]
        block[41] = 0
        self.linux.chip.switch_on(self.linux.now)
        self.linux.write(0, struct.pack("<54I", *block))
        self.seen("bias 0")

    def test_reset_with_the_key_down(self):
        self.linux.chip.gpio(2, 203, 0)
        self.linux.chip.gpio(2, 204, 1)
        self.linux.chip.gpio(2, 204, 0)
        self.seen("bootloader")

    def test_serial(self):
        self.linux.chip.serial_in(b"c")
        self.seen("serial")

    def test_two_programs_at_the_switches(self):
        self.linux.write(0x30, struct.pack("<I", 0x1000), run=1)
        self.linux.now += 0.1
        self.linux.write(0x30, struct.pack("<I", 0), run=2)
        self.seen("two programs")

    def test_calibration(self):
        read = lambda run=1: bytearray(self.linux.chip.read(self.linux.now, run, 0x0100, 507))  # noqa: E731
        block = read()
        self.linux.write(0xF000, bytes(block))
        self.seen("without reading it twice")
        read()
        block = read()
        block[280] = 1
        block[285 + 16] = 0
        self.assertTrue(self.linux.write(0xF000, bytes(block)))
        self.assertEqual(self.linux.breaches(), "")
        self.assertEqual(read()[1:], block[1:])
        self.linux.write(0xF000, bytes(block))  # it changed, and was read only once since
        self.seen("without reading it twice")
        self.linux.write(0xF000, bytes(block), run=2)  # another program, which read nothing itself
        self.seen("without reading it twice")
        read()
        block = read()
        block[100] ^= 1
        self.linux.write(0xF000, bytes(block))
        self.seen("changed the factory's calibration at [100]")
        self.linux.write(0xF118, b"\1")
        self.seen("part of the calibration block")
        self.linux.set(12, 0x40000)
        self.linux.go(0.1)
        read()
        block = read()
        self.linux.write(0xF000, bytes(block))
        self.seen("while transmitting")
        self.linux.set(12, 0)
        self.linux.go(2)
        self.linux.write(0xF000, bytes(block))
        self.seen("s after transmitting")
        self.linux.go(1.5)
        self.linux.write(0xF000, bytes(block))
        self.assertEqual(self.linux.breaches(), "")

    def test_a_pause(self):
        """After a pause its list of bands is the factory's again, though its packets never stop."""
        self.linux.chip.block[chip.OPEN_BYTE] = 1
        self.linux.set(12, 0x40000)
        self.linux.go(1.1, block=False)
        self.assertEqual((self.linux.chip.block[chip.OPEN_BYTE], self.linux.chip.sending.going), (1, True))
        self.linux.go(0.2, block=False)
        self.assertEqual((self.linux.chip.block[chip.OPEN_BYTE], self.linux.chip.sending), (0, None))
        self.assertTrue(self.linux.chip.streams())
        # A program that hangs with the Morse line down stays on the air.
        self.linux.set(12, 0)
        self.linux.set(4, 0)
        self.linux.chip.gpio(self.linux.now, 203, 0)
        self.linux.go(3, block=False)
        self.assertEqual((self.linux.chip.sending.who, self.linux.chip.sending.going), ("morse", True))
        self.linux.chip.gpio(self.linux.now, 203, 1)
        self.linux.breaches()

    def test_a_silent_linux(self):
        self.linux.go(189, block=False)
        self.assertFalse(self.linux.chip.off)
        self.linux.go(2, block=False)
        self.assertTrue(self.linux.chip.off)
        self.seen("said nothing")

    def test_forbidden(self):
        self.linux.chip.forbidden = "RX only is on"
        self.linux.set(12, 0x4000)
        self.seen("although RX only is on")
        self.linux.set(12, 0)
        self.linux.chip.gpio(self.linux.now, 203, 0)
        self.seen("Morse line although RX only is on")
        self.linux.chip.gpio(self.linux.now, 203, 1)
        self.linux.go(1)
        self.linux.breaches()
        self.linux.chip.held.add("hand_mic")
        self.linux.go(0.1)
        self.seen("transmitting (hand_mic")

    def test_forbidden_while_it_transmits(self):
        self.linux.set(12, 0x4000)
        self.linux.go(0.1)
        self.linux.chip.forbid("RX only is on")
        self.seen("transmitting (linux")


class Transmitting(unittest.TestCase):
    def setUp(self):
        self.linux = Linux()
        self.chip = self.linux.chip

    def tx(self):
        return bool(self.chip.flags(0) & 2)

    def test_power_climbs_and_what_was_on_air_is_kept(self):
        self.linux.set(12, 0x4000)
        self.linux.go(0.2)
        self.assertTrue(self.tx())
        self.assertLess(self.chip.watts(), 2)
        self.linux.go(2)
        self.assertAlmostEqual(self.chip.watts(), 5)
        self.assertEqual(self.chip.read_meters(), [50, 13, 0, 76])  # and the battery sags from 8.0 V
        self.linux.set(12, 0)
        self.assertFalse(self.tx())
        (sent,) = self.chip.air
        self.assertEqual((sent.who, sent.hz, sent.mode, sent.going), ("linux", 14100000, "usb", False))
        self.assertAlmostEqual(sent.watts, 5)
        self.assertAlmostEqual(sent.seconds, 2.2, delta=0.05)

    def test_moving_begins_again(self):
        self.linux.set(12, 0x4000)
        self.linux.go(2)
        self.linux.set(1, 14200000)
        self.assertLess(self.chip.watts(), 0.1)
        self.assertEqual([x.hz for x in self.chip.air], [14100000, 14200000])

    def test_a_quick_climb_and_too_much_power(self):
        self.chip.faults.climb_s = 0.2
        self.linux.set(12, 0x4000)
        self.linux.go(0.3)
        self.assertAlmostEqual(self.chip.watts(), 5)
        self.chip.faults.times_the_power = 3
        self.assertAlmostEqual(self.chip.watts(), 15)
        self.linux.set(12, 0)
        self.assertEqual(self.chip.watts(), 0)

    def test_sound_too_soft_gives_no_power(self):
        self.linux.set(12, 0x4000)
        self.chip.sound_level = lambda: 0.4
        self.linux.go(2)
        self.assertAlmostEqual(self.chip.watts(), 5 / 4)
        self.linux.set(20, 0x141E0A00)
        self.assertEqual(self.chip.watts(), 0)

    def test_without_a_word_the_power_goes(self):
        self.linux.set(12, 0x40000)
        self.linux.go(1)
        self.linux.go(3, block=False)
        self.assertEqual(self.chip.watts(), 0)
        self.assertFalse(self.tx())
        self.assertFalse(self.chip.air[-1].going)
        self.assertLess(self.chip.air[-1].seconds, 2.3)
        # Whoever holds the microphone's button gets no power either, until Linux is back.
        self.chip.held.add("hand_mic")
        self.linux.go(1, block=False)
        self.assertTrue(self.tx())
        self.assertEqual(self.chip.watts(), 0)

    def test_the_chips_own_list_of_bands(self):
        self.chip.held.add("hand_mic")
        for hz, sends in ((14349000, True), (14351000, False), (5300000, False), (5350000, True), (120000000, False)):
            self.linux.set(1, hz)
            self.chip.held.clear()
            self.linux.go(0.05)
            self.chip.held.add("hand_mic")
            self.linux.go(0.05)
            self.assertEqual(self.tx(), sends, hz)
        self.chip.block[280] = 1
        self.linux.go(0.05)
        self.assertTrue(self.tx())  # the last one, on airband, now that everything is open

    def test_power_0_still_leaks(self):
        self.linux.set(15, 100)
        self.chip.held.add("hand_mic")
        self.linux.go(1)
        self.assertEqual(self.chip.air[0].watts, 0.1)

    def test_split_is_ignored_and_xit_is_not(self):
        self.linux.set(13, 1)
        self.linux.set(43, 0xFFFFFF88)
        self.chip.held.add("hand_mic")
        self.linux.go(0.1)
        self.assertEqual(self.chip.air[0].hz, 7100000 - 120)

    def test_key_and_trainer(self):
        self.linux.set(4, 4)
        self.chip.held.add("key")
        self.linux.go(0.1)
        self.chip.held.clear()
        self.linux.go(0.05)
        self.assertTrue(self.tx())  # the break-in time
        self.linux.go(0.1)
        self.assertFalse(self.tx())
        self.linux.set(33, GOOD[33] | 1 << 29)  # trainer, with a paddle
        self.chip.held.add("key")
        self.linux.go(0.2)
        self.assertEqual(len(self.chip.air), 1)
        self.linux.set(33, GOOD[33] & ~0x300 | 1 << 29)  # a straight key: a real one transmits at the set power
        self.linux.go(2)
        self.assertAlmostEqual(self.chip.air[1].watts, 5)
        self.chip.held.clear()
        self.linux.go(0.2)
        self.linux.set(15, 100)  # at 0 W nothing came out, though the chip says it transmits
        self.chip.held.add("key")
        self.linux.go(0.2)
        self.assertTrue(self.tx())
        self.assertEqual(len(self.chip.air), 2)

    def test_vox(self):
        self.chip.held.add("speak")
        self.linux.go(0.2)
        self.assertFalse(self.tx())
        self.linux.set(22, 0x047D0F32)
        self.linux.go(0.2)
        self.assertEqual(self.chip.air[0].who, "vox")
        self.chip.held.clear()
        self.linux.go(0.4)
        self.assertTrue(self.tx())
        self.linux.go(0.2)
        self.assertFalse(self.tx())

    def test_atu(self):
        for how, idle, network in (("works", True, 1), ("never_matches", False, 0), ("never_starts", True, 0)):
            with self.subTest(how):
                self.setUp()
                self.chip.faults.atu = how
                self.linux.set(12, 0x2000)
                self.linux.write(0xFFFE, b"\x04\x80")
                self.linux.go(1)
                self.assertEqual(self.tx(), how != "never_starts")
                self.linux.go(3)
                self.assertFalse(self.tx())
                self.assertEqual(self.chip.atu_idle, idle)
                self.assertEqual(bool(self.chip.network), bool(network))
                self.assertEqual(self.linux.breaches(), "")

    def test_the_tuned_network_helps(self):
        self.chip.antenna = lambda hz: 4.0
        self.linux.set(17, chip.network_for(14100000))
        self.linux.set(12, 0x1000 | 0x4000)
        self.linux.go(2)
        self.assertEqual(self.chip.swr(), 1.1)
        self.linux.set(12, 0x4000)
        self.linux.go(2)
        self.assertEqual(self.chip.swr(), 4.0)


class Packets(unittest.TestCase):
    def setUp(self):
        self.linux = Linux()
        self.spectrum = bytes(range(256)) * 2  # every value once, so also the two that need an escape

    def packet(self):
        line = self.linux.chip.packet(self.spectrum)
        self.assertEqual(line.count(b"\xc0"), 1)
        return unpack(line)

    def test_layout(self):
        self.linux.chip.receiver = lambda chip: (-73.0, 40.0)
        self.linux.chip.battery.supply_volts = 13.8
        p = self.packet()
        self.assertEqual(len(p), 552)
        self.assertEqual(p[4:516], self.spectrum)
        self.assertEqual(struct.unpack("<I", p[548:])[0], checksum_slowly(p))
        self.assertEqual(4 - struct.unpack("b", p[0x208:0x209])[0], -73 + 22)
        self.assertEqual((p[0x20C], p[0x20D]), (138, 80))
        self.assertEqual(struct.unpack_from("<I", p, 0x204)[0], 1 << 2 | 1 << 3 | 1 << 4)

    def test_a_key_comes_after_the_checksum(self):
        self.packet()
        self.linux.chip.held.add("F1")
        p = self.packet()
        self.assertEqual(p[0x220], 0x48)
        self.assertNotEqual(struct.unpack("<I", p[548:])[0], checksum_slowly(p))
        self.assertEqual(struct.unpack("<I", p[548:])[0], checksum_slowly(p[:0x220] + bytes(4)))
        p = self.packet()
        self.assertEqual(struct.unpack("<I", p[548:])[0], checksum_slowly(p))

    def test_faults(self):
        self.linux.chip.faults.lose_rate = 1
        self.assertEqual(self.linux.chip.packet(self.spectrum), b"")
        self.linux.chip.faults.lose_rate = 0
        self.linux.chip.faults.break_rate = 1
        p = self.packet()
        self.assertNotEqual(struct.unpack("<I", p[548:])[0], checksum_slowly(p))
        self.linux.chip.faults.i2c_errors = 1
        self.assertFalse(self.linux.set(14, 40))
        self.assertTrue(self.linux.set(14, 40))
        self.linux.chip.firmware = "V1.0.6"
        self.assertNotIn(b"\xaa\x55\x55\xaa", self.linux.chip.packet(self.spectrum))

    def test_battery(self):
        self.linux.chip.battery.volts = 6.8
        self.linux.chip.battery.empty_in_min = 1
        self.linux.go(20)
        self.assertTrue(self.linux.chip.off)
        self.assertEqual(self.linux.breaches(), "")
        self.assertIsNone(self.linux.chip.read(self.linux.now, 1, 0x2000, 1))

    def test_a_reset_forgets(self):
        self.linux.chip.block[280] = 1
        self.linux.chip.gpio(self.linux.now, 204, 1)
        self.assertFalse(self.linux.chip.streams())
        self.linux.chip.gpio(self.linux.now, 204, 0)
        self.assertEqual(self.linux.chip.words, [0] * 54)
        self.assertEqual(self.linux.chip.block[280], 0)


class Sounds(unittest.TestCase):
    T = 1.7e9

    def setUp(self):
        self.band = band.Band(stations_too=False, at_once=True)

    def add(self, hz, dbm=-60):
        self.band.signals.append(band.Signal(hz, dbm, band.stations.carrier, -10, 10))

    def pitch(self, dial, mode, low=100, high=3000):
        """The loudest tone you hear, in Hz."""
        receiver = band.Receiver(self.band)
        first = int(self.T * band.SOUND_RATE)
        blocks = [receiver.block(dial, mode, low, high, 700, 500, first + 480 * k) for k in range(60)]
        x = np.concatenate(blocks[10:])
        self.assertLessEqual(np.abs(x).max(), 1)
        return np.argmax(np.abs(np.fft.rfft(x * np.hanning(x.size)))) * band.OUT_RATE / x.size

    def test_what_a_carrier_sounds_like(self):
        self.add(14100000)
        self.assertAlmostEqual(self.pitch(14099000, 2), 1000, delta=2)  # USB: above the dial
        self.assertAlmostEqual(self.pitch(14101500, 0), 1500, delta=2)  # LSB: below it
        self.assertAlmostEqual(self.pitch(14100000, 4, 450, 950), 700, delta=2)
        self.assertAlmostEqual(self.pitch(14100100, 4, 450, 950), 800, delta=2)  # up with the dial
        self.assertAlmostEqual(self.pitch(14100100, 5, 450, 950), 800, delta=2)  # in both Morse modes

    def test_the_filter_and_the_meter(self):
        self.add(14101000)
        receiver = band.Receiver(self.band)
        for k in range(30):
            receiver.block(14100000, 2, 250, 2750, 700, 500, 480 * k)
        self.assertAlmostEqual(receiver.dbm, -60, delta=1)
        for k in range(30, 60):
            receiver.block(14100000, 2, 1200, 2750, 700, 500, 480 * k)
        self.assertLess(receiver.dbm, -95)

    def test_spectrum(self):
        self.add(14110000)
        for span, width in enumerate((750, 375, 187.5, 93.75)):
            bins = self.band.spectrum(self.T, 14100000, span)
            self.assertEqual(np.argmax(bins), 256 + round(10000 / width), span)
            self.assertAlmostEqual(bins.max(), -60, delta=1)
        quiet = [np.mean(self.band.spectrum(self.T, hz, 1)) for hz in (3.65e6, 14.2e6, 28.5e6)]
        self.assertGreater(quiet[0], quiet[1] + 10)
        self.assertGreater(quiet[1], quiet[2] + 5)

    def test_a_recording(self):
        with tempfile.TemporaryDirectory() as folder:
            path = os.path.join(folder, "tone.wav")
            with wave.open(path, "wb") as f:
                f.setnchannels(1)
                f.setsampwidth(2)
                f.setframerate(44100)
                tone = np.sin(2 * np.pi * 1200 * np.arange(44100 * 2) / 44100)
                f.writeframes((tone * 20000).astype("<i2").tobytes())
            for kind, dial, mode, heard in (
                ("usb", 14074000, 3, 1200),
                ("usb", 14073500, 3, 1700),
                ("lsb", 7100000, 0, 1200),
            ):
                self.setUp()
                hz = 14074000 if kind == "usb" else 7100000
                self.band.signals.append(band.from_file(path, hz, -70, kind, self.T, False))
                self.assertAlmostEqual(self.pitch(dial, mode), heard, delta=2)

    def test_morse(self):
        signs = list(band.stations.MORSE.values())
        self.assertEqual(len(set(signs)), len(signs))
        self.assertEqual(len(band.stations.keyed("PARIS")), 50)  # that is what "words a minute" counts
        self.assertEqual(band.stations.keyed("A E"), [1, 0, 1, 1, 1, *[0] * 7, 1, *[0] * 7])

    def test_the_same_seed_is_the_same_evening(self):
        one, same, other = (band.Band(seed, at_once=True).spectrum(self.T, 7.1e6, 0) for seed in (1, 1, 2))
        self.assertTrue(np.array_equal(one, same))
        self.assertFalse(np.array_equal(one, other))
        self.assertGreater(np.sum(one > np.median(one) + 15), 20)  # and there is something to see


class OnAirFile(unittest.TestCase):
    def test_late(self):
        """On a busy computer more sound can wait on the wire than there was time on the air."""
        with tempfile.TemporaryDirectory() as folder:
            wav = sound.Wav(os.path.join(folder, "on-air.wav"))
            entry = chip.OnAir(0, "linux", 14074000, "usb-d", 0, seconds=0.3)
            radio.Radio.record(SimpleNamespace(sound=SimpleNamespace(air_file=wav)), entry, bytes(2 * 24000))
            wav.file.close()
            self.assertEqual((entry.wav_from, entry.wav_to), (0, 24000))


class Update(unittest.TestCase):
    def test_bootloader(self):
        image = bytes(range(256)) * 8
        loader = Bootloader(erase_s=6.7)
        self.assertEqual(loader.take(b"cc"), [(0, b"y"), (0, b"y")])
        self.assertEqual(loader.take(b"r"), [(6.7, b"g")])
        self.assertEqual([x for _, x in loader.take(b"p")], [b"g", b"CC"])
        for n in range(2):
            part = image[n * 1024 : n * 1024 + 1024]
            packet = bytes([2, n + 1, 254 - n]) + part + binascii.crc_hqx(part, 0).to_bytes(2, "big")
            self.assertEqual(loader.take(packet[:500]), [])
            self.assertEqual(loader.take(packet[500:]), [(0, b"\x06")])
        self.assertEqual(loader.take(packet), [(0, b"\x15")])  # the same number again
        self.assertEqual(loader.take(b"\x04"), [(0, b"\x06")])
        self.assertTrue(loader.done)
        self.assertEqual(loader.image, image)


class Whole(unittest.TestCase):
    """The program itself, through its sockets and its serial line."""

    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)  # these run last to first, also when what follows fails
        self.path = lambda name: os.path.join(self.folder.name, name)
        command = [sys.executable, os.path.join(HERE, "radio.py"), "--folder", self.folder.name, "--quiet-band"]
        command += ["--chip", self.path("chip"), "--stream", self.path("stream"), "--control", self.path("control")]
        self.radio = subprocess.Popen([*command, "--error-s", "0.4", "--not-ready-s", "0.4"], stderr=subprocess.DEVNULL,
                                      stdout=subprocess.DEVNULL)  # fmt: skip
        self.addCleanup(self.radio.wait)
        self.addCleanup(self.radio.kill)
        self.assertTrue(until(lambda: os.path.lexists(self.path("stream")), 30))
        self.control = Pretend(self.path("control"))
        self.bus = socket.socket(socket.AF_UNIX, socket.SOCK_SEQPACKET)
        self.bus.connect(self.path("chip"))

    def tearDown(self):
        self.bus.close()
        self.control.close()

    def ask(self, data):
        self.bus.send(data)
        return self.bus.recv(4096)

    def write_block(self):
        return self.ask(b"W\0\0" + struct.pack("<54I", *(GOOD.get(n, 0) for n in range(54))))

    def test_from_switching_on(self):
        ready = b"R\x20\x00\x01\x00"
        self.control.switch(on=False)
        self.control.switch(on=True)  # again, because starting the program itself may take longer than the chip does
        self.assertEqual(self.ask(ready), b"N")
        self.assertEqual(until(lambda: self.ask(ready) != b"N" and self.ask(ready), 10), b"A\0")
        self.assertTrue(until(lambda: self.ask(ready) == b"A\1", 10))
        self.assertEqual(self.ask(b"R\x00\x41\x06\x00"), b"N")
        self.assertIn(b"V1.0.8\0", self.ask(b"R\x00\x00\x81\x00"))

        begin = time.monotonic()
        self.assertEqual(self.write_block(), b"A")
        self.assertGreater(time.monotonic() - begin, 0.018)

        stream = os.open(self.path("stream"), os.O_RDWR | os.O_NOCTTY)
        tty.setraw(stream)
        data = b""
        end = time.monotonic() + 1
        while time.monotonic() < end:
            data += os.read(stream, 4096)
        whole = [unpack(p) for p in data.split(b"\xc0")[1:-1]]
        good = [p for p in whole if len(p) == 552 and struct.unpack("<I", p[548:])[0] == checksum_slowly(p)]
        self.assertEqual(len(good), len(whole))
        self.assertGreater(len(good), 15)

        self.assertEqual(self.control.breaches(), [])
        os.write(stream, b"?")
        self.assertTrue(until(lambda: "serial" in str(self.control.breaches()), 10))
        os.close(stream)
        self.control.quit()
        self.assertEqual(self.radio.wait(5), 1)

    def test_packets_after_tuning_still_show_the_old_frequency(self):
        self.assertTrue(until(lambda: self.write_block() == b"A", 10))
        path = self.path("nothing.wav")
        with wave.open(path, "wb") as f:
            f.setnchannels(1)
            f.setsampwidth(2)
            f.setframerate(12000)
            f.writeframes(bytes(24000))
        self.control.play(file=path, hz=14100000, kind="am", repeat=True)  # silence in AM is a carrier
        stream = os.open(self.path("stream"), os.O_RDWR | os.O_NOCTTY)
        self.addCleanup(os.close, stream)
        tty.setraw(stream)

        def where(seconds):
            """Which of the 512 bins has the carrier, packet after packet."""
            data, end = b"", time.monotonic() + seconds
            while time.monotonic() < end:
                data += os.read(stream, 4096)
            packets = [unpack(p) for p in data.split(b"\xc0")[1:-1]]
            return [int(np.argmax(np.frombuffer(p[4:516], np.uint8))) for p in packets]

        self.assertEqual(set(where(0.5)[5:]), {256})
        self.ask(b"W\0\4" + struct.pack("<I", 14076000))
        seen = where(0.5)
        self.assertEqual(sorted(seen), seen)
        self.assertEqual(set(seen), {256, 256 + 32})
        self.assertIn(seen.count(256), (1, 2, 3))  # two, and one lost or read twice at the edges

    def test_an_antenna_that_drifts(self):
        """What the meter reads while something transmits on 14.1 MHz, where this antenna is best at first."""
        self.assertTrue(until(lambda: self.write_block() == b"A", 10))
        stream = os.open(self.path("stream"), os.O_RDWR | os.O_NOCTTY)
        self.addCleanup(os.close, stream)
        tty.setraw(stream)

        def readings(seconds):
            data, end = b"", time.monotonic() + seconds
            while time.monotonic() < end:
                data += os.read(stream, 4096)
            return [unpack(p)[0x20A] / 10 for p in data.split(b"\xc0")[1:-1]]

        self.control.faults(climb_s=0.01)
        self.control.press(what="hand_mic")
        antenna = [[14050000, 6], [14100000, 1], [14150000, 6]]
        self.control.antenna(points=antenna)
        self.assertEqual(set(readings(0.5)[5:]), {1})
        self.write_block()  # without a word for over a second there'd be no power
        self.control.antenna(points=antenna, drift_hz_s=30000)
        seen = readings(1)[5:]
        self.assertEqual(seen, sorted(seen))
        self.assertAlmostEqual(seen[-1], 4, delta=0.5)

    def test_someone_keys(self):
        self.assertTrue(until(lambda: self.write_block() == b"A", 10))
        self.ask(b"W\0\x10" + struct.pack("<I", 4))  # CW, where the radio sends between the letters too
        self.assertAlmostEqual(self.control.key(text="TT", wpm=12), 1.7, delta=0.01)
        self.assertTrue(until(lambda: self.control.air(), 5))
        self.assertTrue(until(lambda: self.control.state()["sending"] is None, 5))
        self.assertAlmostEqual(self.control.station(text="E", hz=14100000, wpm=12), 0.8 + 4, delta=0.01)
        self.assertEqual(self.control.breaches(), [])

    def test_hands(self):
        self.assertTrue(until(lambda: self.write_block() == b"A", 10))
        with self.assertRaises(Failed):
            self.control.press(what="nothing")
        self.control.press(what="hand_mic", seconds=0.3)
        self.assertTrue(until(lambda: self.control.air(), 10))
        self.assertTrue(until(lambda: not self.control.air()[0]["going"], 10))
        self.control.quit()
        self.assertEqual(self.radio.wait(5), 0)
        with wave.open(self.path("on-air.wav")) as f:
            self.assertAlmostEqual(f.getnframes() / 48000, 0.3, delta=0.06)
        with open(self.path("on-air.jsonl")) as f:
            self.assertEqual(f.read().count("hand_mic"), 1)


if __name__ == "__main__":
    unittest.main()
