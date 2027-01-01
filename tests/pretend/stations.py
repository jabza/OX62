"""What the stations on the pretend band send. Each function makes a loop of a few seconds: complex samples round the
station's own frequency, 12000 a second, with a full carrier at 1. Everybody's callsign is N0CALL.
"""

import functools

import numpy as np

RATE = 12000
FM_RATE = 384000
CALLING = "CQ CQ DE N0CALL N0CALL K"
MORSE = {
    "A": ".-", "B": "-...", "C": "-.-.", "D": "-..", "E": ".", "F": "..-.", "G": "--.", "H": "....", "I": "..",
    "J": ".---", "K": "-.-", "L": ".-..", "M": "--", "N": "-.", "O": "---", "P": ".--.", "Q": "--.-", "R": ".-.",
    "S": "...", "T": "-", "U": "..-", "V": "...-", "W": ".--", "X": "-..-", "Y": "-.--", "Z": "--..",
    "0": "-----", "1": ".----", "2": "..---", "3": "...--", "4": "....-", "5": ".....", "6": "-....", "7": "--...",
    "8": "---..", "9": "----.", "/": "-..-.", "=": "-...-", "?": "..--..", ".": ".-.-.-", ",": "--..--",
}  # fmt: skip


def smooth(x, samples):
    """A running average, round the end of the loop."""
    samples = max(1, int(samples))
    total = np.cumsum(np.concatenate([x[-samples:], x]))
    return (total[samples:] - total[:-samples]) / samples


def band_noise(r, n, low, high, rate=RATE):
    """Real noise between two frequencies, 1 rms."""
    f = np.fft.rfftfreq(n, 1 / rate)
    x = np.fft.irfft(r.normal(size=(f.size, 2)) @ [1, 1j] * ((f >= low) & (f <= high)), n)
    return x / np.sqrt(np.mean(x**2))


def analytic(x, low=0, high=RATE / 2):
    """A real sound as one sideband, only its frequencies between low and high."""
    f = np.fft.fftfreq(x.size, 1 / RATE)
    return np.fft.ifft(np.fft.fft(x) * 2 * ((f > low) & (f < high)))


def speech(r, seconds, pauses=True):
    """Not words, but it looks and sounds like someone talking: a pitch that wanders, vowels, hisses and gaps."""
    n = int(seconds * RATE)
    t = np.arange(n) / RATE
    pitch = r.uniform(95, 190) * (1 + 0.12 * smooth(r.normal(size=n), RATE * 0.25) * np.sqrt(RATE * 0.25))
    phase = 2 * np.pi * np.cumsum(pitch) / RATE
    voiced = sum(np.sin(k * phase) / k**0.6 for k in range(1, 24))
    out = np.zeros(n)
    at = 0.0
    while at < seconds:
        long = r.uniform(0.09, 0.28)
        i, j = int(at * RATE), min(n, int((at + long) * RATE))
        shape = np.sin(np.pi * np.arange(j - i) / max(1, j - i)) ** 0.6
        if r.random() < 0.75:
            spectrum = np.fft.rfft(voiced[i:j])
            f = np.fft.rfftfreq(j - i, 1 / RATE)
            formants = zip((r.uniform(300, 800), r.uniform(900, 2100), 2600), (90, 130, 200), (1, 0.6, 0.35))
            tone = sum(level / (1 + ((f - at_hz) / width) ** 2) for at_hz, width, level in formants)
            syllable = np.fft.irfft(spectrum * tone, j - i)
        else:
            syllable = 0.35 * band_noise(r, max(j - i, 64), 1600, 3400)[: j - i]
        out[i:j] += shape * syllable * r.uniform(0.5, 1) / (np.abs(syllable).max() + 1e-9)
        at += long + (r.uniform(0.25, 0.8) if r.random() < 0.13 else r.uniform(0.0, 0.05))
    if pauses:  # somebody else's turn, whom you don't hear
        quiet = smooth(((t / seconds * 2 + r.random()) % 1 > 0.62).astype(float), RATE * 0.02)
        out *= 1 - quiet
    return out / np.abs(out).max()


def music(r, seconds):
    n = int(seconds * RATE)
    out = np.zeros(n)
    beat, root = int(RATE * 0.5), 220.0
    for k, i in enumerate(range(0, n, beat)):
        root = 220 * 2 ** (r.choice([0, 5, 7, 3]) / 12) if k % 4 == 0 else root
        t = np.arange(min(beat, n - i)) / RATE
        for step in (0, 4, 7, r.choice([12, 14, 16, 19])):
            tone = root * 2 ** (step / 12)
            out[i : i + t.size] += np.exp(-3 * t) * (np.sin(2 * np.pi * tone * t) + 0.4 * np.sin(4 * np.pi * tone * t))
        drum = np.exp(-18 * t) * r.normal(size=t.size) * 0.8
        out[i : i + t.size] += drum
    return out / np.abs(out).max()


@functools.cache
def voice(seed, lower):
    """One sideband, 20 s with a pause for the other station."""
    x = analytic(speech(np.random.default_rng(seed), 20), 250, 2800)
    x /= np.abs(x).max()
    return (np.conj(x) if lower else x).astype(np.complex64)


@functools.cache
def programme(seed, talk):
    """What a broadcast station plays, 20 s."""
    r = np.random.default_rng(seed)
    x = speech(r, 20, pauses=False) if talk else music(r, 20)
    x = analytic(x, 60, 4300).real
    return x / np.abs(x).max()


@functools.cache
def broadcast(seed, talk):
    """A steady carrier with both sidebands."""
    return (1 + 0.75 * programme(seed, talk)).astype(np.complex64)


@functools.cache
def fm_broadcast(seed):
    """FM radio, as wide as it is on air: 4 s at 384000 a second."""
    x = programme(seed, False)[: 4 * RATE]
    wide = np.interp(np.arange(4 * FM_RATE) / FM_RATE, np.arange(x.size) / RATE, x)
    t = np.arange(wide.size) / FM_RATE
    pilot = 0.1 * np.sin(2 * np.pi * 19000 * t) + 0.25 * wide * np.sin(2 * np.pi * 38000 * t)
    shift = 75000 * (0.8 * wide + pilot)
    return np.exp(2j * np.pi * np.cumsum(shift) / FM_RATE).astype(np.complex64)


def keyed(text):
    """The key for each dot's length: 1 is down."""
    steps = []
    for word in text.split():
        for letter in word:
            for sign in MORSE.get(letter, ""):
                steps += [1] * (1 if sign == "." else 3) + [0]
            steps += [0, 0]
        steps += [0] * 4
    return steps


@functools.cache
def morse(wpm, text=CALLING):
    dot = 1.2 / wpm
    steps = keyed(text) + [0] * int(4 / dot)  # listens for an answer
    down = np.repeat(np.array(steps, float), int(dot * RATE))
    return smooth(down, RATE * 0.005).astype(np.complex64)


def tones(steps, seconds_each, spacing, base):
    """One tone after another, without a jump in between."""
    f = np.repeat(base + spacing * np.asarray(steps, float), round(seconds_each * RATE))
    return np.exp(2j * np.pi * np.cumsum(f) / RATE)


SYNC8 = [3, 1, 4, 0, 6, 5, 2]
SYNC4 = [[0, 1, 3, 2], [1, 0, 2, 3], [2, 3, 1, 0], [3, 2, 0, 1]]


def crowd(r, how_many, one, slot_s, begin_s, slots, places):
    """Stations that take turns in slots: each sends in every second one, some only now and then."""
    out = np.zeros(int(slot_s * slots * RATE), np.complex128)
    for at_hz in r.choice(places, how_many, replace=False):
        turn = r.integers(2)
        level = 10 ** (r.uniform(-32, 0) / 20)
        for slot in range(turn, slots, 2):
            if r.random() < 0.8:
                x = one(r, at_hz) * level
                i = int((slot * slot_s + begin_s + r.normal(0, 0.1)) * RATE)
                out[i : i + x.size] += x
    return out.astype(np.complex64)


@functools.cache
def ft8(seed, how_many):
    """The FT8 crowd on one band, one minute. The tones are right, the messages are not: it's here to be looked at."""

    def one(r, hz):
        data = r.integers(8, size=58).tolist()
        return tones(SYNC8 + data[:29] + SYNC8 + data[29:] + SYNC8, 0.16, 6.25, hz)

    return crowd(np.random.default_rng(seed), how_many, one, 15, 0.5, 4, np.arange(250, 2850, 55))


@functools.cache
def ft4(seed, how_many):
    def one(r, hz):
        data = [r.integers(4, size=29).tolist() for _ in range(3)]
        steps = SYNC4[0] + data[0] + SYNC4[1] + data[1] + SYNC4[2] + data[2] + SYNC4[3]
        return tones(steps, 0.048, 20.833, hz)

    return crowd(np.random.default_rng(seed), how_many, one, 7.5, 0.5, 8, np.arange(300, 2700, 95))


@functools.cache
def wspr(seed, how_many):
    """Two minutes at a time, 1.5 Hz apart."""

    def one(r, hz):
        return tones(r.integers(4, size=162), 8192 / 12000, 1.4648, hz)

    return crowd(np.random.default_rng(seed), how_many, one, 120, 1, 2, np.arange(1405, 1595, 9))


@functools.cache
def psk31(seed):
    turns = np.random.default_rng(seed).integers(2, size=310) * 2 - 1
    signs = np.repeat(np.cumprod(turns).astype(float), RATE // 31)
    return (smooth(signs, RATE / 45) * np.exp(2j * np.pi * 1000 * np.arange(signs.size) / RATE)).astype(np.complex64)


@functools.cache
def shift_keying(seed, baud, shift_hz):
    """RTTY, weather teletype and NavTex all look like this."""
    bits = np.random.default_rng(seed).integers(2, size=int(baud * 10)) * 2 - 1
    f = smooth(np.repeat(bits * shift_hz / 2.0, round(RATE / baud)), RATE / baud / 4)
    return np.exp(2j * np.pi * np.cumsum(f) / RATE).astype(np.complex64)


@functools.cache
def picture(seed, line_s, low_hz, high_hz):
    """A weather chart or SSTV: one line after another, black to white as low to high."""
    r = np.random.default_rng(seed)
    n = int(line_s * RATE)
    lines = []
    shape = np.zeros(n)
    for _ in range(int(30 / line_s)):
        shape = np.clip(shape + smooth(r.normal(size=n), n / 40) * 3, 0, 1)
        line = shape.copy()
        line[: n // 25] = 0
        lines.append(line)
    f = low_hz + (high_hz - low_hz) * np.concatenate(lines)
    return np.exp(2j * np.pi * np.cumsum(f) / RATE).astype(np.complex64)


@functools.cache
def bursts(seed, seconds, every_s):
    """Aircraft on HF: short, wide packets."""
    r = np.random.default_rng(seed)
    n = int(seconds * RATE)
    signs = np.repeat(np.exp(2j * np.pi * r.integers(8, size=n // 7 + 1) / 8), 7)[:n]
    out = np.zeros(int(every_s * 3 * RATE), np.complex128)
    for k in range(3):
        i = int((k * every_s + r.uniform(0, every_s - seconds)) * RATE)
        out[i : i + n] = signs * r.uniform(0.3, 1)
    out *= np.exp(2j * np.pi * 1440 * np.arange(out.size) / RATE)
    return out.astype(np.complex64)


@functools.cache
def time_signal():
    """A carrier that ticks each second, and a longer tick each minute."""
    t = np.arange(60 * RATE) / RATE
    tick = np.where(t % 1 < 0.1, np.sin(2 * np.pi * 1000 * t), 0) + np.where(t < 0.5, 0.3, 0)
    return (1 + 0.8 * tick).astype(np.complex64)


@functools.cache
def carrier():
    return np.ones(RATE, np.complex64)


@functools.cache
def radar(seed):
    """The over-the-horizon buzz you find somewhere every evening."""
    r = np.random.default_rng(seed)
    n = 10 * RATE
    t = np.arange(n) / RATE
    sweep = np.exp(2j * np.pi * np.cumsum(9000 * ((t * 25) % 1 - 0.5)) / RATE)
    on = smooth((np.repeat(r.random(10), RATE) > 0.4).astype(float), 200)
    return (sweep * on).astype(np.complex64)


@functools.cache
def airband(seed):
    """A pilot now and then: a carrier with speech, then nothing for a while."""
    r = np.random.default_rng(seed)
    x = speech(r, 24, pauses=False)
    on = np.zeros(x.size)
    at = r.uniform(0, 4)
    while at < 20:
        long = r.uniform(1.5, 4)
        on[int(at * RATE) : int((at + long) * RATE)] = 1
        at += long + r.uniform(0.7, 7)
    return (smooth(on, 60) * (1 + 0.8 * x)).astype(np.complex64)
