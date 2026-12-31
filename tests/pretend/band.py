"""The pretend band: which stations are where on an evening, and what a receiver makes of them.

Everything follows from the seed and the time, so the same seed gives the same evening. Levels are true ones, in dBm at
the antenna. One and the same signal makes the spectrum, the S-meter and the sound, so they always agree.
"""

import math
import queue
import threading
import wave
from dataclasses import dataclass, field
from functools import partial

import numpy as np

import stations
from stations import FM_RATE, RATE
from words import AM, CW, FM, FM_RADIO

BINS = 512
SOUND_RATE = 24000  # inside the receiver; the sound that comes out has twice that
OUT_RATE = 48000
TAPS = 1025


@dataclass
class Signal:
    hz: float
    dbm: float
    make: object  # makes its loop, when it's first needed
    low: float = -4500  # how far it reaches on both sides
    high: float = 4500
    rate: int = RATE
    begins: float = 0  # seconds into the loop, so that two stations with one voice don't speak together
    fade_db: float = 0
    fade_s: float = 9
    once_from: float = None  # a file that plays once: when it began
    birdie: bool = False  # made in the radio itself: it's there without an antenna too
    loop: np.ndarray = field(default=None, repr=False)

    def samples(self, first, n):
        """n samples from sample number `first`, counted from 1970."""
        if self.once_from is not None:
            i = first - int(self.once_from * self.rate)
            out = np.zeros(n, np.complex64)
            a, b = max(0, -i), min(n, self.loop.size - i)
            if a < b:
                out[a:b] = self.loop[i + a : i + b]
            return out
        i = (first + int(self.begins * self.rate)) % self.loop.size
        if i + n <= self.loop.size:
            return self.loop[i : i + n]
        return np.take(self.loop, np.arange(i, i + n), mode="wrap")

    def size(self, t):
        """How strong it is now, as an amplitude: 1 is 0 dBm."""
        fade = self.fade_db * (math.sin(t / self.fade_s + self.hz) + math.sin(t / self.fade_s / 2.7 + self.begins)) / 2
        return 10 ** ((self.dbm + fade) / 20)


def quiet_noise(hz):
    """What a rural antenna picks up with nothing on air, in dBm for each Hz of width, and the receiver's own noise."""
    outside = -174 + 67.2 - 27.7 * math.log10(max(hz, 1e5) / 1e6)
    return 10 * math.log10(10 ** (min(outside, -108) / 10) + 10 ** (-148 / 10))


def evening(seed):
    """All the stations, from long wave to airband."""
    r = np.random.default_rng(seed)
    out = []

    def add(hz, dbm, make, low=-4500, high=4500, fade=6.0, **more):
        out.append(
            Signal(hz, dbm, make, low, high, begins=r.uniform(0, 100), fade_db=fade, fade_s=r.uniform(4, 14), **more)
        )

    def slots(hz, dbm, make):  # these keep to the clock, so they all begin their loop at the same moment
        out.append(Signal(hz, dbm, make, 150, 2900, fade_db=3))

    def voices(khz_from, khz_to, how_many, lower, dbm_from, dbm_to):
        for khz in r.choice(np.arange(khz_from, khz_to, 3), how_many, replace=False):
            hz = khz * 1000 + r.choice([0, 0, 0, 500, -1000])
            low, high = (-2900, -200) if lower else (200, 2900)
            add(hz, r.uniform(dbm_from, dbm_to), partial(stations.voice, int(r.integers(7)), lower), low, high)

    def morse(khz_from, khz_to, how_many, dbm_from, dbm_to):
        for hz in r.choice(np.arange(khz_from * 1000, khz_to * 1000, 170), how_many, replace=False):
            wpm = int(r.choice([16, 20, 25, 30]))
            text = str(r.choice([stations.CALLING, "R 599 599 TU 73", "N0CALL UR 579 579 OP TEST K"]))
            add(hz, r.uniform(dbm_from, dbm_to), partial(stations.morse, wpm, text), -60, 60)

    def broadcasts(khz, share, dbm_from, dbm_to, fade):
        for f in khz:
            if r.random() < share:
                make = partial(stations.broadcast, int(r.integers(4)), bool(r.random() < 0.6))
                add(int(f) * 1000, r.uniform(dbm_from, dbm_to), make, fade=fade)

    broadcasts(range(153, 280, 9), 0.5, -65, -45, 1)
    broadcasts(range(531, 1603, 9), 0.75, -75, -35, 5)
    for khz_from, khz_to, share, strongest in (
        (3900, 4000, 0.4, -60), (5900, 6200, 0.65, -45), (7205, 7450, 0.7, -42), (9400, 9900, 0.6, -45),
        (11600, 12100, 0.45, -55), (13570, 13870, 0.3, -65), (15100, 15800, 0.2, -75), (17480, 17900, 0.1, -85),
    ):  # fmt: skip
        broadcasts(range(khz_from, khz_to, 5), share, strongest - 35, strongest, 9)

    morse(1810, 1836, 5, -95, -75)
    voices(1845, 1990, 7, True, -90, -70)
    morse(3502, 3558, 12, -100, -70)
    voices(3605, 3800, 24, True, -88, -55)
    voices(5354, 5366, 1, False, -85, -80)
    morse(7001, 7038, 16, -105, -70)
    voices(7055, 7198, 22, True, -92, -55)
    morse(10101, 10129, 10, -110, -80)
    morse(14002, 14060, 16, -112, -78)
    voices(14127, 14348, 24, False, -103, -68)
    morse(18070, 18093, 4, -112, -95)
    voices(18120, 18166, 4, False, -108, -90)
    morse(21003, 21040, 4, -115, -95)
    voices(21190, 21400, 5, False, -112, -92)
    voices(28350, 28600, 3, False, -115, -100)
    voices(27555, 27700, 2, False, -108, -95)

    crowds = (
        (1840, 12, -78), (3573, 22, -70), (5357, 10, -80), (7074, 30, -68), (10136, 18, -80), (14074, 34, -76),
        (18100, 10, -90), (21074, 9, -96), (24915, 4, -104), (28074, 5, -104), (50313, 3, -106),
    )  # fmt: skip
    for khz, how_many, dbm in crowds:
        slots(khz * 1000, dbm, partial(stations.ft8, khz, how_many))
    for khz, how_many, dbm in ((3575, 5, -85), (7047, 8, -82), (14080, 11, -84), (21140, 3, -102)):
        slots(khz * 1000, dbm, partial(stations.ft4, khz, how_many))
    for hz, how_many, dbm in ((3568600, 5, -100), (7038600, 9, -98), (10138700, 9, -102), (14095600, 8, -104)):
        slots(hz, dbm, partial(stations.wspr, hz, how_many))

    for khz in (7040, 14070, 14071):
        add(khz * 1000, r.uniform(-100, -85), partial(stations.psk31, khz), 950, 1050)
    for khz in (7043, 14083, 14086, 14089):
        add(khz * 1000, r.uniform(-95, -75), partial(stations.shift_keying, khz, 45.45, 170), -200, 200)
    add(14230000, -82, partial(stations.picture, 1, 0.45, 1200, 2300), 1100, 2400)
    for hz in (3855000, 7880000, 13882500):  # weather charts, black and white 400 Hz to each side
        add(hz, -72, partial(stations.picture, hz, 0.5, -400, 400), -600, 600)
    for hz in (4583000, 10100800):  # weather teletype
        add(hz, -68, partial(stations.shift_keying, hz, 50, 450), -400, 400)
    for hz in (490000, 518000):  # ship warnings
        add(hz, -66, partial(stations.shift_keying, hz, 100, 170), -200, 200, fade=1)
    for hz in (5720000, 6535000, 8942000, 10081000, 11384000):  # aircraft
        add(hz, r.uniform(-92, -78), partial(stations.bursts, hz, 2.4, 9), 100, 2900)
    for khz, dbm in ((4996, -72), (5000, -88), (9996, -70), (10000, -80), (14996, -86), (15000, -92)):
        add(khz * 1000, dbm, stations.time_signal, -1100, 1100)
    add(6970000, -78, partial(stations.radar, 1), -4500, 4500)
    add(14243000, -92, partial(stations.radar, 2), -4500, 4500)
    add(14100000, -95, partial(stations.morse, 22, "N0CALL"), -60, 60)

    for khz in np.arange(87700, 107950, 100)[r.permutation(203)[:46]]:
        out.append(Signal(khz * 1000, r.uniform(-90, -45), partial(stations.fm_broadcast, int(r.integers(2))), -100e3, 100e3,
                          rate=FM_RATE, begins=r.uniform(0, 4)))  # fmt: skip
    for channel in r.choice(np.arange(118000, 136975, 25), 70, replace=False):
        add(channel * 1000, r.uniform(-105, -70), partial(stations.airband, int(r.integers(6))), fade=2)
    for hz in (127525000, 121180000):  # weather at an airport, all day long
        add(hz, -84, partial(stations.broadcast, 5, True), fade=1)

    for hz in (1536000, 4800000, 7680000, 12000000, 18432000, 24000000, 48000000, 96000000, 120000000):
        out.append(Signal(hz, r.uniform(-112, -98), stations.carrier, -10, 10, birdie=True))
    return out


def from_file(path, hz, dbm, kind, begin, repeat):
    """A recording on the air: what a receiver tuned to hz in that mode gave, put back round hz."""
    with wave.open(path, "rb") as f:
        width, channels, rate, n = f.getsampwidth(), f.getnchannels(), f.getframerate(), f.getnframes()
        raw = f.readframes(n)
    if width not in (1, 2, 4):
        raise ValueError("Only WAV files with 8, 16 or 32 bits work here")
    x = np.frombuffer(raw, {1: np.uint8, 2: "<i2", 4: "<i4"}[width]).astype(float)
    x = (x - 128 if width == 1 else x)[: x.size // channels * channels].reshape(-1, channels).mean(axis=1)
    x /= np.abs(x).max() or 1
    # One sideband at 12000 a second, straight from the whole file's spectrum.
    size = round(x.size * RATE / rate)
    keep = min(x.size, size) // 2
    spectrum = np.zeros(size, np.complex128)
    spectrum[1:keep] = np.fft.fft(x)[1:keep] * 2 * size / x.size
    one_side = np.fft.ifft(spectrum)
    loop = {
        "usb": lambda: one_side,
        "lsb": lambda: np.conj(one_side),
        "am": lambda: 1 + 0.8 * one_side.real,
        "fm": lambda: np.exp(2j * np.pi * np.cumsum(2500 * one_side.real) / RATE),
    }[kind]().astype(np.complex64)
    low, high = {"usb": (0, 5900), "lsb": (-5900, 0)}.get(kind, (-5900, 5900))
    return Signal(
        hz, dbm, None, low, high, once_from=None if repeat else begin, begins=-begin if repeat else 0, loop=loop
    )


class Band:
    def __init__(self, seed=1, stations_too=True, at_once=False):
        """at_once: make each loop where it's first needed. Otherwise a second thread does it a bit later."""
        self.seed = seed
        self.signals = evening(seed) if stations_too else []
        self.unplugged = False
        self.at_once = at_once
        self.asked = set()
        self.to_make = queue.SimpleQueue()
        if not at_once:
            threading.Thread(target=self.make_loops, daemon=True).start()

    def make_loops(self):
        while True:
            signal = self.to_make.get()
            signal.loop = signal.make()

    def near(self, low, high, rate=RATE):
        """The stations that reach between two frequencies."""
        for s in list(self.signals):
            if s.rate != rate or s.hz + s.high < low or s.hz + s.low > high or self.unplugged and not s.birdie:
                continue
            if s.loop is None:
                if self.at_once:
                    s.loop = s.make()
                elif id(s) not in self.asked:
                    self.asked.add(id(s))
                    self.to_make.put(s)
            if s.loop is not None:
                yield s

    def noise(self, hz, t):
        """In dBm for each Hz. On the low bands lightning, far away, makes it jump now and then."""
        if self.unplugged:
            return -148.0
        r = np.random.default_rng((self.seed, int(t * 7)))
        crash = r.random() < 0.13 and hz < 8e6 and r.uniform(4, 16) * (1 - hz / 8e6)
        return quiet_noise(hz) + crash

    def spectrum(self, t, centre, span, seconds=1 / 28):
        """What the chip's 512 bins show: dBm in each, over 384 kHz >> span."""
        width = 384000 / (1 << span) / BINS
        power = np.zeros(BINS)
        edge = BINS / 2 * width
        for rate in (RATE, FM_RATE):
            size = round(rate / width)
            rows = max(1, int(seconds * rate / size))
            near = list(self.near(centre - edge, centre + edge, rate))
            if not near:
                continue
            x = np.stack([s.samples(int(t * rate), rows * size) * s.size(t) for s in near]).reshape(-1, rows, size)
            place = np.array([(s.hz - centre) / width for s in near])
            whole = np.floor(place + 0.5).astype(int)
            turn = np.exp(2j * np.pi * (place - whole)[:, None] * np.arange(size) / size)
            window = np.hanning(size + 1)[:-1]
            lines = np.fft.fft(x * (turn * window / window.sum())[:, None, :], axis=2)
            seen = np.mean(lines.real**2 + lines.imag**2, axis=1)
            at = whole[:, None] + BINS // 2 + np.fft.fftfreq(size, 1 / size).astype(int)
            inside = (at >= 0) & (at < BINS)
            np.add.at(power, at[inside], seen[inside])
        r = np.random.default_rng((self.seed, int(t * 1000)))
        averaged = max(1, seconds * width) * 0.7
        hum = 0.8 * np.sin((centre + (np.arange(BINS) - BINS / 2) * width) / 41000.0)
        floor = 10 ** ((self.noise(centre, t) + hum) / 10) * width
        power += floor * r.gamma(averaged, 1 / averaged, BINS)
        return 10 * np.log10(power + 1e-20)


def low_pass(taps, cutoff, rate):
    n = np.arange(taps) - (taps - 1) / 2
    h = np.sinc(2 * cutoff / rate * n) * np.blackman(taps)
    return h / h.sum()


class Receiver:
    """What you hear: one block of sound after the other, for wherever the chip is tuned."""

    def __init__(self, band, seed=1):
        self.band = band
        self.random = np.random.default_rng(seed)
        self.dbm = -140.0  # what the S-meter sees, in the filter
        self.to_noise = 0.0
        self.before = np.zeros(TAPS - 1, np.complex128)
        self.last = 0j
        self.level = 1e-6
        self.carrier = 0.0
        self.up = low_pass(47, 5800, SOUND_RATE) * 2
        self.up_out = low_pass(47, 11000, OUT_RATE) * 2
        self.out_before = np.zeros(46)
        self.filter = None

    def passband(self, mode, low, high, tone):
        """The filter's edges round the dial. Morse: the tone goes up as the dial goes up, in both of its modes."""
        if mode in (0, 1):
            return -high, -low
        if mode in CW:
            return tone - high, tone - low
        return low, high

    def filtered(self, x, low, high):
        if self.filter is None or self.filter[0] != (low, high, x.size):
            size = 1 << math.ceil(math.log2(x.size + TAPS))
            n = np.arange(TAPS) - (TAPS - 1) / 2
            h = low_pass(TAPS, max(high - low, 20) / 2, SOUND_RATE) * np.exp(1j * np.pi * (low + high) * n / SOUND_RATE)
            self.filter = ((low, high, x.size), np.fft.fft(h, size), size)
        _, h, size = self.filter
        whole = np.concatenate([self.before, x])
        self.before = whole[-(TAPS - 1) :]
        return np.fft.ifft(np.fft.fft(whole, size) * h)[TAPS - 1 : TAPS - 1 + x.size]

    def mixed(self, dial, first, n):
        """Everything within 12 kHz of the dial, round it. `first` counts at SOUND_RATE and is even."""
        t = first / SOUND_RATE
        x = np.zeros(n, np.complex128)
        pad = self.up.size // 2 // 2 + 1
        for s in self.band.near(dial - 11000, dial + 11000):
            part = s.samples(first // 2 - pad, n // 2 + 2 * pad)
            wide = np.zeros(part.size * 2, np.complex128)
            wide[::2] = part
            wide = np.convolve(wide, self.up, "same")[2 * pad : 2 * pad + n]
            begin = (s.hz - dial) * (first % (SOUND_RATE * 1000)) / SOUND_RATE % 1.0
            turn = np.exp(2j * np.pi * (begin + (s.hz - dial) * np.arange(n) / SOUND_RATE))
            x += wide * turn * s.size(t)
        level = math.sqrt(10 ** (self.band.noise(dial, t) / 10) * SOUND_RATE / 2)
        return x + level * (self.random.standard_normal(n) + 1j * self.random.standard_normal(n))

    def block(self, dial, mode, low, high, tone, agc_ms, first, n=480):
        """The next 2n samples at 48000, -1 to 1."""
        x = self.mixed(dial, first, n)
        low, high = self.passband(mode, low, high, tone)
        heard = self.filtered(x, low, high)
        noise = self.band.noise(dial, first / SOUND_RATE) + 10 * math.log10(max(high - low, 20))
        self.dbm += 0.3 * (10 * math.log10(np.mean(np.abs(heard) ** 2) + 1e-20) - self.dbm)
        self.to_noise = self.dbm - noise
        if mode == FM_RADIO:
            return self.fm_radio(dial, high, first, n)
        if mode == FM:
            turned = heard * np.conj(np.concatenate([[self.last], heard[:-1]]))
            sound = np.angle(turned) * SOUND_RATE / (2 * np.pi) / 5000 * 0.5
            self.last = heard[-1]
        else:
            sound = self.agc(self.detect(heard, mode, tone, first), agc_ms)
        return self.doubled(np.clip(sound, -1, 1))

    def detect(self, x, mode, tone, first):
        if mode in AM:
            size = np.abs(x)
            before, self.carrier = self.carrier, self.carrier + 0.2 * (size.mean() - self.carrier)
            return size - np.linspace(before, self.carrier, x.size)
        if mode in CW:
            phase = tone * (np.arange(x.size) + first % SOUND_RATE) / SOUND_RATE
            return (np.conj(x) * np.exp(2j * np.pi * phase)).real
        return x.real

    def agc(self, x, ms):
        before = self.level
        falls = math.exp(-x.size / SOUND_RATE / (ms / 1000)) if ms else 1
        self.level = max(np.abs(x).max(), before * falls, 1e-9)
        return 0.5 * x / np.linspace(max(before, self.level * 0.5), self.level, x.size)

    def doubled(self, x):
        wide = np.zeros(x.size * 2)
        wide[::2] = x
        whole = np.concatenate([self.out_before, wide])
        self.out_before = whole[-46:]
        return np.convolve(whole, self.up_out, "valid")

    def fm_radio(self, dial, high, first, n):
        """FM radio is far wider than the rest of this receiver, so it plays the station's own programme."""
        near = [s for s in self.band.near(dial - 100e3, dial + 100e3, FM_RATE) if abs(s.hz - dial) < 75e3]
        t = first / SOUND_RATE
        noise = self.band.noise(dial, t) + 10 * math.log10(200e3)
        best = max(near, key=lambda s: s.dbm - abs(s.hz - dial) / 2500, default=None)
        self.dbm = best.dbm - abs(best.hz - dial) / 2500 if best else noise
        self.to_noise = self.dbm - noise
        clean = 1 / (1 + 10 ** (-(self.to_noise - 6) / 6))
        sound = (1 - clean) * 0.25 * self.random.standard_normal(2 * n)
        if best:
            programme = stations.programme(best.make.args[0], False)[: 4 * RATE]
            at = (first * 2 / OUT_RATE + best.begins) % 4 * RATE + np.arange(2 * n) * RATE / OUT_RATE
            sound += clean * 0.5 * np.interp(at % programme.size, np.arange(programme.size), programme)
        return np.clip(sound, -1, 1)
