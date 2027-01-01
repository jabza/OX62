"""The pretend radio chip: what an X6200's own chip does with firmware 1.0.8, as far as that is known.

No devices and no clock in here: radio.py tells it the time and carries the bytes, so the tests can try it alone.
It obeys only what was measured or read about the real chip, and never what OX62's Radio service expects of it, so a
mistake there is caught. It is strict on purpose: what the real chip might forgive, this one calls a breach.
"""

import random
import re
import struct
from dataclasses import asdict, dataclass, field

from words import AM, BLOCK_BYTES, CW, FM, FM_RADIO, MODES, decode, get, wrong

CALIBRATION_BYTES = 507
OPEN_BYTE = 280
BIAS_BYTES = range(281, 285)
BANDS_AT = 285
BAND_BYTES = 20
FACTORY_BANDS = [  # the chip's own list of where it may transmit: kHz
    (1800, 2000), (3500, 4000), (5332, 5405), (7000, 7300), (10100, 10150), (14000, 14350),
    (18068, 18168), (21000, 21450), (24890, 24990), (28000, 29700), (50000, 54000),
]  # fmt: skip
ON_BYTES = {BANDS_AT + BAND_BYTES * n + 16 + b for n in range(11) for b in range(4)}
MAY_CHANGE = {OPEN_BYTE, *BIAS_BYTES, *ON_BYTES}

KEY_LINE, RESET_LINE, USB_LINE = 203, 204, 138
TRANSMIT_BITS = 0xC6010  # of word 12: scan, tune the ATU, Linux's sound, talk, the USB cable

SILENCE_S = 1.2  # the worst case: after a pause this long it has its own list of bands again and ends all but Morse
FORGOTTEN_BITS = 0x46000  # of word 12: the talk bit, Linux's sound and the tuner
CLIMB_S = 1.3  # how long the power takes to come up
SWITCH_OFF_S = 190  # without a word from Linux for this long, the chip switches the radio off
LEAK_WATTS = 0.1  # what still gets out with the power set to 0
TUNER_WATTS = 5.0  # the tuner's carrier has the chip's own power, not the one that was set
REST_S = 3  # no calibration block this soon after a transmission

# How full two cells are, at 6.8 V and each 0.1 V above
PERCENT = [0, 1, 1, 3, 9, 24, 42, 56, 65, 73, 80, 84, 88, 94, 98, 100]

HAND_MIC = {
    "SPCH": 0xC1, "TUNER": 0xC2, "XFC": 0xC4, "UP": 0x84, "DOWN": 0x04, "V/M": 0x81, "NW": 0x82, "F1": 0x48,
    "F2": 0x44, "1": 0xE1, "2": 0xE2, "3": 0xE4, "4": 0x61, "5": 0x62, "6": 0x64, "7": 0xA1, "8": 0xA2, "9": 0xA4,
    "dot": 0x21, "0": 0x22, "CE": 0x24, "MODE": 0xE8, "FIL": 0x68, "GENE": 0xA8, "F-INP": 0x28,
}  # fmt: skip
# The hand mic that comes with the X6200 sends other codes for some keys.
H22_MIC = {
    "0": 0x17, "3": 0x18, "4": 0x19, "5": 0x1A, "6": 0x1B, "7": 0x1C, "8": 0x1D, "9": 0x1E, "*": 0x1F, "F3": 0x13,
    "VOL+": 0x14, "VOL-": 0x15, "A/B": 0x16, "BAND+": 0x12, "BAND-": 0x11,
}  # fmt: skip


def crc_table():
    table = []
    for byte in range(256):
        c = byte << 24
        for _ in range(8):
            c = (c << 1 ^ 0x04C11DB7 if c & 0x80000000 else c << 1) & 0xFFFFFFFF
        table.append(c)
    return table


CRC = crc_table()


def checksum(packet):
    """CRC-32/MPEG-2 over the first 137 words, each word's highest byte first."""
    c = 0xFFFFFFFF
    for word in struct.unpack_from("<137I", packet):
        for byte in word.to_bytes(4, "big"):
            c = (c << 8 & 0xFFFFFFFF) ^ CRC[c >> 24 ^ byte]
    return c


def frame(packet):
    return packet.replace(b"\xdb", b"\xdb\xdd").replace(b"\xc0", b"\xdb\xdc") + b"\xc0"


def factory_block(seed):
    r = random.Random(seed)
    block = bytearray(r.randbytes(CALIBRATION_BYTES))
    block[0] = 10
    struct.pack_into("<BHH", block, OPEN_BYTE, 0, 3326, 3843)
    for n, (low, high) in enumerate(FACTORY_BANDS):
        struct.pack_into("<QQI", block, BANDS_AT + BAND_BYTES * n, low * 1000, high * 1000, 1)
    block[505:507] = b"d\x01"
    return block


@dataclass
class OnAir:
    """One stretch of transmitting, on one frequency, keyed by one thing."""

    number: int
    who: str  # hand_mic, vox, key_jack, morse, talk, usb, linux, atu, scan or calibration
    hz: int
    mode: str
    start: float
    seconds: float = 0
    watts: float = 0  # the most it reached
    set_watts: float = 0
    going: bool = True
    wav_from: int | None = None  # where it is in on-air.wav, in samples
    wav_to: int | None = None


@dataclass
class Faults:
    """What a test wants to go wrong."""

    i2c_dead: bool = False
    i2c_errors: int = 0  # this many transfers fail from now on
    i2c_error_rate: float = 0
    silent: bool = False  # no packets
    lose_rate: float = 0
    break_rate: float = 0
    slow_meters: bool = False  # power, SWR and voltages only change with every 12th packet
    packets_a_second: int = 28
    atu: str = "works"  # or never_starts, never_matches
    climb_s: float = CLIMB_S
    times_the_power: float = 1  # it sends this many times what it was told
    hot: bool = False  # it says that the transmitter is too hot


@dataclass
class Battery:
    volts: float = 8.0
    percent: int = 88
    empty_in_min: float = 0  # how fast it runs down; 0 = it stays as it is
    supply_volts: float = 0
    there: bool = True
    percent_stuck: bool = False
    celsius: int = 27


@dataclass
class Run:
    """One program that talks to the chip, by its process number."""

    blocks_read: list = field(default_factory=list)
    wrote_switches: float = 0


class Chip:
    def __init__(self, seed=1, firmware="V1.0.8", error_s=2.0, not_ready_s=1.0, stream_s=0.0, on_breach=print):
        self.seed = seed
        self.random = random.Random(seed)
        self.firmware = firmware
        self.start_times = (error_s, not_ready_s, stream_s)
        self.on_breach = on_breach
        self.now = 0.0
        self.faults = Faults()
        self.battery = Battery()
        self.held = set()  # what a test's hand holds: hand_mic, key, speak, power, or a key's name
        self.forbidden = ""  # why nothing may transmit now, when a test has said so
        self.antenna = lambda hz: 1.3  # its SWR at a frequency
        self.receiver = lambda chip: (-120.0, 0.0)  # what the receiver hears: dBm, and dB over the noise
        self.sound_level = lambda: 1.0  # how loud Linux's sound for the transmitter is, 0 to 1
        self.breaches = []
        self.air = []
        self.events = []
        self.writes = []
        self.updater = False  # a test says when a firmware update is under way
        self.bootloader = False
        self.off = True
        self.keep_reset = False
        self.lines = {KEY_LINE: 1, RESET_LINE: 0, USB_LINE: 0}
        self.keying = []  # when the Morse line went down and up, as [down, up]
        self.runs = {}
        self.last_i2c = None
        self.switch_on(0.0)

    # ---- switching on and off

    def switch_on(self, now):
        self.now = now
        self.off = False
        self.bootloader = False
        self.i2c_gone = False
        self.booted = now
        self.words = [0] * 54
        self.block = factory_block(self.seed)
        self.last_block = None
        self.network = 0
        self.tuning = None  # when the ATU was asked to tune
        self.atu_idle = True
        self.sending = None
        self.moved = now
        self.forgotten = False
        self.last_sent = -1000.0
        self.vox_until = 0.0
        self.key_until = 0.0
        self.key_who = "key_jack"
        self.off_at = None
        self.packets = 0
        self.last_key = 0
        self.runs = {}
        self.last_i2c = None
        self.note("switched on")

    def switch_off(self, why):
        if self.off:
            return
        self.end_sending()
        self.off = True
        self.note("switched off: " + why)

    def note(self, what):
        self.events.append({"time": self.now, "what": what})

    def breach(self, what):
        self.breaches.append({"time": self.now, "what": what})
        self.on_breach(what)

    def forbid(self, why):
        self.forbidden = why
        if why and self.sending and self.sending.going:  # it counts too when it began before
            self.breach(f"transmitting ({self.sending.who}, {self.sending.hz} Hz) although {why}")

    def ready(self):
        error_s, not_ready_s, _ = self.start_times
        return self.now - self.booted >= error_s + not_ready_s

    # ---- I2C: each of these answers None when the chip doesn't

    def answers(self):
        if self.off or self.keep_reset or self.bootloader or self.i2c_gone or self.faults.i2c_dead:
            return False
        return self.now - self.booted >= self.start_times[0]

    def heard(self):
        self.last_i2c = self.now
        self.forgotten = False

    def unlucky(self):
        if self.faults.i2c_errors > 0:
            self.faults.i2c_errors -= 1
            return True
        return self.random.random() < self.faults.i2c_error_rate

    def read(self, now, run, address, count):
        self.tick(now)
        if not self.answers() or self.unlucky() or not 0 < count <= 1024:
            return None
        self.heard()
        if address == 0x2000:
            return bytes([self.ready()]) + bytes(count - 1)
        if not self.ready():
            return None
        if address == 0x0000:
            return self.versions()[:count].ljust(count, b"\0")
        if address == 0x0100:
            self.block[0] = 100 if self.block[0] == 10 else 10  # it changes by itself on a real one too
            if count >= CALIBRATION_BYTES:
                self.run(run).blocks_read = [*self.run(run).blocks_read[-1:], bytes(self.block[1:])]
            return bytes(self.block)[:count].ljust(count, b"\0")
        if address in (0x3000, 0x3040):
            return bytes(count)
        return None

    def versions(self):
        text = bytearray(129)
        for at, value in ((0x01, "V1.0"), (0x21, "V1.3"), (0x41, self.firmware), (0x61, "Aug 19 2026")):
            text[at : at + 32] = value.encode()[:31].ljust(32, b"\0")
        return bytes(text)

    def run(self, number):
        return self.runs.setdefault(number, Run())

    def write(self, now, run, address, data):
        self.tick(now)
        if address == 0xFFFE and len(data) == 2 and struct.unpack("<H", data)[0] == 0x800A:
            return self.start_bootloader()
        if not self.answers() or not self.ready():
            return False
        self.heard()
        self.writes.append({"time": now, "address": address, "data": data.hex()})
        del self.writes[:-20000]
        cut = self.unlucky()
        if address < BLOCK_BYTES:
            self.write_words(run, address, data, cut)
        elif cut:
            pass
        elif address == 0xFFFE:
            self.command(data)
        elif 0xF000 <= address <= 0xF1FA:
            self.write_calibration(run, address, data)
        elif 0x4000 <= address <= 0x41FF:
            self.breach(f"wrote to 0x{address:04X}, which must never be touched")
        else:
            self.breach(f"wrote to 0x{address:04X}, where nothing is known to be")
        self.settle()
        return not cut

    def write_words(self, run, address, data, cut):
        if address % 4 or len(data) % 4 or not data or address + len(data) > BLOCK_BYTES:
            self.breach(f"wrote {len(data)} bytes to 0x{address:04X}: only whole words, inside the 54, are allowed")
            return
        new = struct.unpack(f"<{len(data) // 4}I", data)
        if cut:  # a transfer that broke off may still have changed something
            new = new[: self.random.randrange(len(new) + 1)]
        elif len(data) == BLOCK_BYTES:
            self.last_block = self.now
        for n, value in enumerate(new, address // 4):
            if n == 12:
                self.one_writer(run)
            if value != self.words[n]:
                old, self.words[n] = self.words[n], value
                self.word_changed(n, old)
            elif n == 41 and value == 0 and not cut:
                self.word_changed(n, value)  # 0 is what it starts with, so it isn't a change, but it is wrong

    def one_writer(self, run):
        for other, seen in self.runs.items():
            if other != run and self.now - seen.wrote_switches < 0.5 and seen.wrote_switches:
                self.breach("two programs write word 12, the switches, at the same time")
        self.run(run).wrote_switches = self.now

    def word_changed(self, n, old):
        for what in wrong(self.words, n):
            self.breach(f"word {n}: {what}")
        if n in (1, 7, 13, 43):
            self.moved = self.now
        if n == 12:
            self.switches_changed(old)
        if n == 17:
            self.network = self.words[17]
        if n == 41:
            driver, final = get(self.words, "bias_driver"), get(self.words, "bias_final")
            if not (3024 <= driver <= 3696 and 3438 <= final <= 4095):
                self.breach(f"transistor bias {driver} and {final}: outside what is safe")
            struct.pack_into("<HH", self.block, BIAS_BYTES[0], driver, final)

    def switches_changed(self, old):
        if self.is_set("calibrate"):
            self.breach("set the calibration bit, 0x8000 in word 12")
        if self.forbidden and (keying := self.words[12] & ~old & TRANSMIT_BITS):
            self.breach(f"set transmit bit 0x{keying:X} although {self.forbidden}")
        if not self.is_set("atu_tune"):
            self.tuning = None
            self.atu_idle = True
        if self.is_set("power_off"):
            self.off_at = self.now + 1

    def command(self, data):
        command = struct.unpack("<H", data)[0] if len(data) == 2 else None
        if command == 0x8004:
            if self.is_set("atu_tune"):
                self.tuning = self.now
            else:
                self.breach("told the ATU to tune before setting its bit in word 12")
        elif command == 0x8005:
            self.breach("command 0x8005: this writes the factory's calibration over for good")
        elif command == 0x8009:
            self.off_at = self.now + 2
            self.note("told to switch off")
        elif command not in (0x8002, 0x8003):
            self.breach(f"unknown command {data.hex()}")

    def write_calibration(self, run, address, data):
        if address != 0xF000 or len(data) != CALIBRATION_BYTES:
            self.breach("wrote part of the calibration block: only all of it at once is safe")
            return
        if self.sending or self.tuning is not None:
            self.breach("wrote the calibration block while transmitting")
        elif self.now - self.last_sent < REST_S:
            self.breach(f"wrote the calibration block {self.now - self.last_sent:.1f} s after transmitting")
        reads = self.run(run).blocks_read
        if len(reads) < 2 or reads[-1] != reads[-2]:
            self.breach("wrote the calibration block without reading it twice, both the same, first")
        changed = [i for i in range(1, CALIBRATION_BYTES) if data[i] != self.block[i] and i not in MAY_CHANGE]
        if changed:
            self.breach(f"changed the factory's calibration at {changed[:5]}")
        if data[OPEN_BYTE] > 1 or any(on > 1 for _, _, on in bands_of(data)):
            self.breach("a transmit band is neither on nor off in the calibration block")
        self.block[:] = data
        if self.words[41]:
            struct.pack_into("<I", self.block, BIAS_BYTES[0], self.words[41])
        self.note(f"transmit bands: open {data[OPEN_BYTE]}, on {[on for _, _, on in bands_of(data)]}")

    def gpio(self, now, line, level):
        self.tick(now)
        old, self.lines[line] = self.lines.get(line), level
        if line == KEY_LINE and level != old:
            if level:
                self.keying[-1][1] = now
            else:
                self.keying.append([now, None])
                del self.keying[:-1000]
        if line == RESET_LINE and level and not old:
            self.end_sending()
            self.keep_reset = True
        elif line == RESET_LINE and old and not level:
            if self.lines[KEY_LINE] == 0:
                self.breach("reset the chip with the Morse line down: it stays in its bootloader")
            self.keep_reset = False
            self.note("reset")
            if not self.off:
                self.switch_on(now)
        elif line == KEY_LINE and not level and self.forbidden:
            self.breach(f"pressed the Morse line although {self.forbidden}")
        self.settle()

    def serial_in(self, data):
        if not self.updater:
            self.breach(f"wrote {len(data)} bytes to the chip's serial line outside a firmware update")

    def start_bootloader(self):
        if not self.updater:
            self.breach("command 0x800A, which starts the bootloader, outside a firmware update")
        if not self.off and not self.bootloader:
            self.end_sending()
            self.bootloader = True
            self.note("bootloader")
        return False  # it restarts before it can answer

    def new_firmware(self, now, version):
        """After an update it streams again, but its I2C stays dead, and minutes later it switches the radio off."""
        self.switch_on(now)
        self.firmware = version
        self.i2c_gone = True
        self.booted = now + 10
        self.off_at = now + SWITCH_OFF_S + 10

    # ---- transmitting

    def is_set(self, name):
        return bool(get(self.words, name))

    def vfo(self):
        return "b" if self.is_set("use_b") else "a"

    def hz(self):
        return get(self.words, "hz_" + self.vfo())

    def mode(self):
        return min(get(self.words, "mode_" + self.vfo()), FM_RADIO)

    def allowed(self, hz):
        return self.block[OPEN_BYTE] == 1 or any(on and low <= hz <= high for low, high, on in bands_of(self.block))

    def key_is_down(self):
        """In a Morse mode, whether or not anything is sent."""
        return self.mode() in CW and ("key" in self.held or self.lines[KEY_LINE] == 0)

    def who_keys(self):
        """What wants to transmit now, the one that wins first."""
        speaking = "speak" in self.held
        if self.is_set("vox") and get(self.words, "vox_sensitivity") and speaking:
            self.vox_until = self.now + get(self.words, "vox_stop_ms") / 1000
        # The trainer only holds with a paddle: with a straight key a real chip transmits all the same.
        trainer = self.is_set("key_trainer") and get(self.words, "key_kind") != 0
        line_down = self.lines[KEY_LINE] == 0
        key_down = ("key" in self.held or line_down) and not trainer
        if key_down:
            self.key_who = "morse" if line_down else "key_jack"
            self.key_until = self.now + get(self.words, "break_in_ms") / 1000
        asked = {
            "calibration": self.is_set("calibrate"),
            "hand_mic": "hand_mic" in self.held,
            "talk": self.is_set("send_talk"),
            "usb": self.is_set("send_usb"),
            "linux": self.is_set("send_linux") and self.mode() not in CW,
            self.key_who: key_down or self.now < self.key_until,
            "vox": self.now < self.vox_until and self.is_set("vox") and self.mode() not in CW,
            "scan": self.is_set("scan"),
        }
        return next((who for who, on in asked.items() if on), None)

    def tuner_keys(self):
        """The ATU's own carrier: on within half a second, for two seconds."""
        if self.tuning is None or self.faults.atu == "never_starts" or not self.allowed(self.hz()):
            return False
        since = self.now - self.tuning
        if since < 0.4:
            return False
        if since < 2.4:
            self.atu_idle = False
            return True
        self.tuning = None
        if self.faults.atu == "works":
            self.network = network_for(self.hz())
            self.atu_idle = True
        return False

    def settle(self):
        """Brings what is on the air in line with what is keyed."""
        if self.off or self.keep_reset or self.bootloader or not self.ready():
            self.end_sending()
            return
        who = "atu" if self.tuner_keys() else self.who_keys()
        hz = self.hz()
        if who not in ("atu", "scan"):
            hz += get(self.words, "xit_hz")
            if self.mode() == FM_RADIO:
                who = None
        if self.is_set("voice_recorder"):
            who = None
        # Only looked at when it begins: gdyuldin's firmware lets a transmission go on when the dial leaves the band.
        if not who or not self.sending and not self.allowed(hz):
            self.end_sending()
            return
        if self.sending and (self.sending.who, self.sending.hz) == (who, hz) and self.sending.going:
            self.measure()
            return
        if not self.sending:
            self.keyed = self.now
            self.moved = self.now
        self.close_entry()
        self.sending = OnAir(len(self.air), who, hz, MODES[self.mode()], self.now, set_watts=self.set_watts())
        if not self.radiates():
            self.sending.going = False
            return
        self.air.append(self.sending)
        if self.forbidden:
            self.breach(f"transmitting ({who}, {hz} Hz) although {self.forbidden}")

    def measure(self):
        if not self.radiates():
            self.close_entry()
            self.note("a transmission lost its power")
            return
        self.sending.seconds = self.now - self.sending.start
        self.sending.watts = max(self.sending.watts, self.watts())

    def close_entry(self):
        if self.sending and self.sending.going:
            self.sending.seconds = self.now - self.sending.start
            self.sending.going = False

    def end_sending(self):
        if self.sending:
            self.close_entry()
            self.last_sent = self.now
            self.sending = None

    def radiates(self):
        """The transmit flag can be on with nothing on the air: without the block, when nobody talks to it, and when
        practising at 0 W. But the Morse line keys it whatever happens."""
        if self.last_block is None or self.unheard() and self.sending.who not in ("key_jack", "morse"):
            return False
        practising = self.is_set("key_trainer") and self.sending.who in ("key_jack", "morse")
        return self.set_watts() > 0 or not practising

    def set_watts(self):
        most = 80 if self.battery.supply_volts >= 9 else 50
        return min(get(self.words, "tenth_watts"), most) / 10

    def watts(self):
        """What goes out now."""
        if not self.sending or not self.radiates():
            return 0.0
        if self.sending.who in ("atu", "scan"):
            return TUNER_WATTS if self.sending.who == "atu" else self.set_watts()
        power = self.set_watts()
        mode = self.mode()
        if mode in AM:
            power /= 5
        if self.sending.who == "linux" and mode < FM and mode not in AM:
            power *= min(1.0, self.sound_level() * get(self.words, "line_in") / 10 / 0.8) ** 2
        power *= self.faults.times_the_power
        return max(power * self.climb(), LEAK_WATTS if self.set_watts() == 0 else 0.0)

    def climb(self):
        return min(1.0, (self.now - max(self.moved, self.keyed)) / self.faults.climb_s)

    def swr(self):
        hz = self.sending.hz
        if self.sending.who == "scan":
            return 1.0
        if self.is_set("atu") and self.network == network_for(hz) or self.sending.who == "atu" and self.atu_idle:
            return 1.1
        # It reads too low while the power still climbs.
        return 1 + (self.antenna(hz) - 1) * self.climb()

    # ---- time

    def tick(self, now):
        passed, self.now = max(0.0, now - self.now), max(now, self.now)
        if self.off:
            return
        self.run_down(passed)
        if self.off_at is not None and now >= self.off_at:
            self.switch_off("I2C is dead after the update" if self.i2c_gone else "Linux asked for it")
        elif self.last_i2c is not None and now - self.last_i2c > SWITCH_OFF_S:
            self.switch_off("not a word from Linux")
            self.breach(f"Linux said nothing to the chip for {SWITCH_OFF_S} s, so it switched the radio off")
        else:
            if self.unheard() and not self.forgotten:
                self.forget()
            self.settle()

    def unheard(self):
        """Nothing has reached it for a while. Its packets go on as if nothing was the matter."""
        return self.last_i2c is not None and self.now - self.last_i2c > SILENCE_S

    def forget(self):
        self.forgotten = True
        self.words[12] &= ~FORGOTTEN_BITS
        self.tuning = None
        self.block = factory_block(self.seed)
        self.note("nothing reached it, so it has its own list of bands again")

    def run_down(self, passed):
        b = self.battery
        if b.empty_in_min and not b.supply_volts:
            b.volts -= passed / 60 * (8.4 - 6.5) / b.empty_in_min
        if not b.percent_stuck:
            at = min(max(round((b.volts - 6.8) * 10), 0), len(PERCENT) - 1)
            b.percent = PERCENT[at]
        if b.there and b.volts <= 6.5 and not b.supply_volts:
            self.switch_off("the battery is empty")

    # ---- the stream

    def streams(self):
        _, _, stream_s = self.start_times
        if self.off or self.keep_reset or self.bootloader or self.faults.silent:
            return False
        return self.ready() and self.now - self.booted >= stream_s

    def packets_a_second(self):
        """A chip that was given no settings yet is slower."""
        return self.faults.packets_a_second if self.last_block is not None else 18

    def packet(self, spectrum):
        """The next packet as it goes down the wire, from 512 bytes of spectrum. Empty when it got lost."""
        self.packets += 1
        if self.packets % 12 == 1 or not self.faults.slow_meters:
            self.meters = self.read_meters()
        signal, to_noise = self.receiver(self)
        head = struct.pack("<4s512sI", b"\xaa\x55\x55\xaa", spectrum, self.flags(to_noise))
        watts, swr, supply, battery = self.meters
        gain = self.front_gain() - 0.6 * (100 - get(self.words, "rf_gain")) + 22
        head += struct.pack(
            "<bBBBBBbbIHb9x",
            max(-128, min(127, round(4 - (signal + gain)))),
            *(watts, swr, 0, supply, battery),
            *(self.battery.percent, self.battery.celsius, self.network, 0, -128),
        )
        key = next((HAND_MIC.get(k) or H22_MIC.get(k) for k in self.held if k in HAND_MIC or k in H22_MIC), 0)
        packet = head + struct.pack("<I", key)
        # The chip changes the key after it made the checksum, so the first packet of each press has the old one's.
        packet += struct.pack("<I", checksum(head + struct.pack("<I", self.last_key)))
        self.last_key = key
        if self.random.random() < self.faults.lose_rate:
            return b""
        if self.random.random() < self.faults.break_rate:
            at = self.random.randrange(len(packet))
            packet = packet[:at] + bytes([packet[at] ^ 0x10]) + packet[at + 1 :]
        version = [int(n) for n in re.findall(r"\d+", self.firmware)]
        if version < [1, 0, 7]:  # it packs the stream another way, which nobody can read
            return self.random.randbytes(300)
        return frame(packet)

    def read_meters(self):
        watts = self.watts()
        b = self.battery
        volts = b.volts - 0.4 * watts / 5 if b.there else 0
        swr = self.swr() if watts > 0 else 0
        return [max(0, min(255, round(v * 10))) for v in (watts, swr, b.supply_volts, volts)]

    def front_gain(self):
        """What PRE and ATT do to everything that comes in, in dB. On battery the attenuator is far stronger."""
        gain = 16.0 if self.is_set("pre_" + self.vfo()) else 0.0
        if self.is_set("att_" + self.vfo()):
            on_battery = 59 if self.hz() < 2.75e6 else 34 if self.hz() < 5e6 else 28
            gain -= 16 if self.battery.supply_volts >= 9 else on_battery
        return gain

    def squelched(self, to_noise):
        level = get(self.words, "squelch_fm" if self.mode() in (FM, FM_RADIO) else "squelch")
        return self.is_set("squelch_on") and to_noise < level * 0.2

    def flags(self, to_noise):
        b = self.battery
        plugged = b.supply_volts > 0
        fm = self.mode() in (FM, FM_RADIO)
        closed = self.squelched(to_noise) and not self.sending
        bits = {
            1: bool(self.sending),
            2: self.atu_idle,
            3: plugged,
            4: plugged,  # on whenever it's plugged in, even with charging turned off
            5: not b.there,
            6: b.celsius > 60,
            7: self.faults.hot,
            11: "power" in self.held,
            12: closed and not fm,
            13: closed and fm,
            14: plugged and b.supply_volts < 11,
            15: self.off_at is not None,
            16: b.celsius < 0,
        }
        return sum(1 << bit for bit, on in bits.items() if on)

    # ---- for the tests

    def state(self):
        return {
            "off": self.off,
            "bootloader": self.bootloader,
            "ready": self.ready() and not self.off,
            "settings": decode(self.words),
            "sending": asdict(self.sending) if self.sending else None,
            "watts": round(self.watts(), 2),
            "open": self.block[OPEN_BYTE],
            "bands_on": [on for _, _, on in bands_of(self.block)],
            "lines": {str(line): level for line, level in self.lines.items()},
            "battery": asdict(self.battery),
            "held": sorted(self.held),
            "network": self.network,
            "firmware": self.firmware,
            "blocks_seen": self.last_block is not None,
        }


def bands_of(block):
    return [struct.unpack_from("<QQI", block, BANDS_AT + BAND_BYTES * n) for n in range(11)]


def network_for(hz):
    """The coil and capacitors that make the pretend antenna fit at this frequency."""
    step = hz // 50000
    return step * 7 % 64 | step * 13 % 64 << 8 | (step & 1) << 16
