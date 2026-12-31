#!/usr/bin/env python3
"""Makes the sounds and the waterfall pictures of the Field guide's Signals chapter (data/guide/examples and data/guide/pictures).

  python3 tools/guide/make_examples.py [--whole DIR] [name ...]

Nothing here was recorded: every signal is worked out from made-up words, with a little noise and fading, and its picture is drawn from the same
signal its sound comes from. --whole also writes the whole transmission of each digital signal as a WAV file, to try in a decoder.
It needs Python with numpy and Pillow, and the programs flac and flite (apt install flac flite)."""
import argparse
import base64
import pathlib
import subprocess
import wave

import numpy as np
from PIL import Image, ImageDraw, ImageFont

GUIDE = pathlib.Path(__file__).resolve().parents[2] / "data" / "guide"
RATE = 12000
PICTURE = 296, 128
PEAK = 10 ** (-6 / 20)     # of full scale
LOUD = -20                  # LUFS
rng = np.random.default_rng()


# ---- sound and radio

def seconds(s, rate=RATE):
    return int(round(s * rate))


def silence(s, rate=RATE):
    return np.zeros(seconds(s, rate))


def tone(freq, rate=RATE):
    """A steady tone whose frequency follows the list freq (Hz, one value a sample)."""
    return np.exp(2j * np.pi * np.cumsum(freq) / rate)


def shift(x, hz, rate=RATE):
    return x * np.exp(2j * np.pi * hz * np.arange(len(x)) / rate)


def band(x, low, high, rate=RATE, edge=60):
    """Keeps low to high Hz with soft edges; a sound without its negative half becomes a radio signal."""
    f = np.fft.fftfreq(len(x), 1 / rate)
    keep = np.clip((f - low) / edge + .5, 0, 1) * np.clip((high - f) / edge + .5, 0, 1)
    return np.fft.ifft(np.fft.fft(x) * keep)


def resample(x, old, new):
    n = int(len(x) * new / old)
    f = np.fft.rfft(x)
    k = min(len(f), n // 2 + 1)
    out = np.zeros(n // 2 + 1, complex)
    out[:k] = f[:k]
    return np.fft.irfft(out, n) * new / old


def fading(n, hz=.15, depth=.35, rate=RATE):
    """A slow, random swell around 1."""
    m = int(n / rate * hz * 4) + 8
    points = np.interp(np.arange(0, m, .1), np.arange(m), rng.standard_normal(m))
    soft = np.convolve(points, np.hanning(21) / np.hanning(21).sum(), "same")[10:]
    return np.exp(depth * np.interp(np.arange(n) * hz * 40 / rate, np.arange(len(soft)), soft))


def hiss(n, rate=RATE):
    """Noise of power 1 in 2500 Hz, as a radio signal."""
    return (rng.standard_normal(n) + 1j * rng.standard_normal(n)) * np.sqrt(rate / 2500 / 2)


def level(db):
    return 10 ** (db / 20)


def on_air(parts, length, rate=RATE):
    """Adds signals (start in seconds, samples, dB over the noise in 2500 Hz) to noise."""
    air = hiss(seconds(length, rate), rate)
    for start, x, db in parts:
        at = seconds(start, rate)
        x = x[:len(air) - at]
        air[at:at + len(x)] += x * level(db) * fading(len(x), rate=rate)
    return air


def speech(text, voice="rms", rate=RATE):
    """A sentence from the free speech program flite, as a voice transmitter would send it: 300 to 2700 Hz, evened out."""
    got = subprocess.run(["flite", "-voice", voice, "-t", text, "-o", "/dev/stdout"], stdout=subprocess.PIPE, check=True).stdout
    raw = np.frombuffer(got[44:len(got) // 2 * 2], "<i2").astype(float)
    spoken = np.abs(raw) > 300
    x = resample(raw[np.argmax(spoken):len(raw) - np.argmax(spoken[::-1])], 16000, rate)
    x = 2 * band(x, 300, 2700, rate)
    loud = np.sqrt(np.convolve(np.abs(x) ** 2, np.ones(rate // 10) / (rate // 10), "same"))
    x = x / (loud + .25 * loud.max())
    return x / np.sqrt(np.mean(np.abs(x) ** 2))


# ---- files

def loudness(x):
    """How loud a sound is to the ear, in LUFS, worked out as ITU-R BS.1770 says. ffmpeg's ebur128 says the same."""
    z = np.exp(-2j * np.pi * np.fft.rfftfreq(len(x), 1 / RATE) / 48000)
    head = (1.53512485958697 - 2.69169618940638 * z + 1.19839281085285 * z ** 2) / (1 - 1.69065929318241 * z + .73248077421585 * z ** 2)
    low = (1 - z) ** 2 / (1 - 1.99004745483398 * z + .99007225036621 * z ** 2)
    power = np.fft.irfft(np.fft.rfft(x) * head * low, len(x)) ** 2
    blocks = np.lib.stride_tricks.sliding_window_view(power, seconds(.4))[::seconds(.1)].mean(axis=1)
    blocks = blocks[blocks > 10 ** ((-70 + .691) / 10)]
    return -.691 + 10 * np.log10(blocks[blocks > blocks.mean() / 10].mean())


def limit(x):
    """Turns the sound down for a moment wherever it would go over PEAK."""
    n = seconds(.005)
    gain = np.minimum(1, PEAK / np.maximum(np.abs(x), PEAK))
    gain = np.lib.stride_tricks.sliding_window_view(np.pad(gain, n, constant_values=1), n).min(axis=1)
    return x * np.convolve(gain, np.ones(n) / n, "valid")[:len(x)]


def save_sound(name, x):
    """All examples are equally loud, so nobody has to reach for the volume knob from one page to the next."""
    x = np.real(x)
    x = x - x.mean()
    ramp = np.minimum(1, np.minimum(np.arange(len(x)), np.arange(len(x))[::-1]) / (RATE * .02))
    x = x * ramp
    for _ in range(10):
        x = limit(x * level(LOUD - loudness(x)))
    # 12 bits are plenty for a sound with noise in it, and make the file a third smaller
    pcm = (x * 2048).astype("<i2") * 16
    subprocess.run(["flac", "--silent", "--force", "--best", "--no-padding", "--no-seektable", "--force-raw-format", "--endian=little", "--sign=signed",
                    "--channels=1", "--bps=16", f"--sample-rate={RATE}", "-o", GUIDE / "examples" / f"{name}.flac", "-"], input=pcm.tobytes(), check=True)


def save_wave(folder, name, x):
    x = np.real(x)
    with wave.open(str(folder / f"{name}.wav"), "wb") as f:
        f.setparams((1, 2, RATE, 0, "NONE", ""))
        f.writeframes(np.round(x / np.abs(x).max() * PEAK * 32767).astype("<i2").tobytes())


def save_picture(name, x, low, high, rate=RATE, window=None, top=60):
    """The waterfall: time runs up with the newest line on top, low to high Hz runs across; the usual noise is dark grey, top dB above it is white."""
    width, height = PICTURE
    window = seconds(window or width / (high - low), rate)
    size = 4 * 2 ** int(np.ceil(np.log2(window)))
    bins = np.fft.fftfreq(size, 1 / rate)
    order = np.argsort(bins)
    edges = np.linspace(low, high, width + 1)
    rows = []
    step = len(x) / height
    looks = max(1, int(np.ceil(step / window * 1.5)))
    for row in range(height):
        power = np.zeros(size)
        for look in range(looks):
            at = int((row + (look + .5) / looks) * step - window / 2)
            piece = x[max(0, at):max(0, at) + window]
            power += np.abs(np.fft.fft(piece * np.hanning(len(piece)), size)) ** 2
        total = np.concatenate([[0], np.cumsum(power[order])])
        columns = np.interp(edges, np.append(bins[order], rate / 2), total)
        rows.append(np.diff(columns))
    db = 10 * np.log10(np.array(rows[::-1]) + 1e-9)
    grey = .10 + (db - np.percentile(db, 30)) / top
    Image.fromarray(np.uint8(np.clip(grey, 0, 1) * 255)).save(GUIDE / "pictures" / f"{name}.png", optimize=True)


# ---- FT8

FT8_PARITY = base64.b64decode(  # the (174,91) code's 83 rows of 91 bits, from the FT8 protocol
    "gynOEb8x6vUJ8n/Ow4TJxLhLJmqSYmdwmWQL7J3xkEKG9w2foLwsZpbpn2P7EJ/aT+4EGV/QNHg6DvmZgjcQ59q4epFKbYq/jygNvT+Gp2sCp9evmuy2nYZGH+IHmOQx"
    "Du0niErpDuuTgR0BxNu1ysYywuBECjCv5lyE0h8MUGSRj+MFb64vUZdkcegwKgch4BsSuf95lwGVBoP19o9l2anKhWPkyWiv2cXGISG0T/QtjiibHQwN/3OUFNGhs0sc"
    "JwK2kQYMbZFzMSkuXKaicDT3oHWZUibDp4k3m/0o5fMN61ypnEcjnQ2X08hOCUAyM26iMuysQ3aePQJ2xLXMfruC4bfa4kR+Ge+h/e91J1fagnQj7kC2dfdW61/1fDL4"
    "kJlujq4olTStQDkvA7FptK9vdGI6VSnrgQw7CzSbCOuhoT2zOQvWcYzs6nCIznRO8FmIQCXBv+DoUXDcDWlwSaHZugvCxmFumfYfsZpKWijuF8qcMkhC14U+jKYTku/R"
    "LCFImY65t34tc4rspSIjeRj38iuBpgwKIMP7LOhavpsMcuBvv70OkD5QWCpy40FF/zXzPI8afqZu6FBPgTCiP0pIZUcjpnZEEBFYGBlvlc3XASER+GO+l/e8VJ1fauP7"
    "xtjB3KfsKB4wLX9T1mZbvd5OzNSEmnAWrGU/ZezckHYyiaELfJz7Ua2Y+glH2KtxAMvDucUACrI4/DgVA5DwBYlcK45JI/LdUeLVN/oNaqFIFM3o6rvSuE6GK0o1OJ/6"
    "SpPbIQhhcsMcRlwVHsA6zvNKQYF+4CEz2y6w/TgYqGS1OCsG3AANpPlctH95M3weeh39lnYtXw2GOXA/337hgjDFg8zMV9SwlAzZZf21+T6kzIJO7I3JavEfMX0zEzTv"
    "bO3R33IGLNqwTa2acBasZT5t7NyQNzWo1dq+4P5QFWv4uWSHHeCJYcxbX08KeKbUEhVFw25TmamLi1B61GfURB33cORQY5OeItKM9aCW0ITuDj+KuVMOO5xgLsk1tuuP"
    "hCjA0nCWaredSynubmlQnlcrApDQWukUcbrRdW4zgIM8GnDKnI6sV6GY62owsD9KupOjbaI7pCS5WWEzz5yUxteXj2YYv31cz/1yw2GoH32VKkImiHiPiDQkPAfk9m7A"
    "Ufu1Nk+40snXMNW7+XDXjhShk6BUugapTRDMCnqwV8yLjTZMTs4+Hp3GKuuomHuziy8BhtRmQ66WJMiddb1olyjPo+hZgjMhXWUv7tV1pYAA")
LETTERS = " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"


def bits(value, count):
    return [value >> i & 1 for i in range(count - 1, -1, -1)]


def ft8_call(word):
    """A callsign as a 28 bit number."""
    if word == "CQ":
        return 2
    word = (word if word[2].isdigit() else " " + word).ljust(6)
    n = LETTERS.index(word[0])
    for letter, alphabet in zip(word[1:], (LETTERS[1:], LETTERS[1:11], *[" " + LETTERS[11:]] * 3)):
        n = n * len(alphabet) + alphabet.index(letter)
    return 2063592 + 2 ** 22 + n


def ft8_symbols(message):
    """79 numbers from 0 to 7 for "to from what", where what is a grid square, a report or a goodbye."""
    to, sender, what = message.split()
    heard = what[0] == "R" and what[1] in "+-"
    if what in ("RRR", "RR73", "73"):
        last = 32400 + 2 + ("RRR", "RR73", "73").index(what)
    elif heard or what[0] in "+-":
        last = 32400 + 35 + int(what.lstrip("R"))
    else:
        last = ((ord(what[0]) - 65) * 18 + ord(what[1]) - 65) * 100 + int(what[2:])
    payload = bits(ft8_call(to), 28) + [0] + bits(ft8_call(sender), 28) + [0, int(heard)] + bits(last, 15) + bits(1, 3)
    crc = 0
    for bit in payload + [0] * 19:
        crc = crc << 1 | bit
        crc ^= 0x6757 if crc & 0x4000 else 0
    word = np.array(payload + bits(crc, 14))
    parity = np.unpackbits(np.frombuffer(FT8_PARITY, np.uint8))[:83 * 91].reshape(83, 91)
    code = np.concatenate([word, parity @ word % 2]).reshape(58, 3) @ [4, 2, 1]
    data = [(0, 1, 3, 2, 5, 6, 4, 7)[k] for k in code]
    sync = [3, 1, 4, 0, 6, 5, 2]
    return sync + data[:29] + sync + data[29:] + sync


def ft8(message, freq):
    """12.64 s: eight tones 6.25 Hz apart that glide into each other."""
    n = RATE * 4 // 25
    steps = np.repeat(ft8_symbols(message), n).astype(float)
    t = np.arange(-1.5 * n, 1.5 * n) / n
    pulse = np.exp(-(t * 2 * np.pi) ** 2 * 2 / np.log(2))
    glide = np.convolve(np.pad(steps, len(pulse), "edge"), pulse / pulse.sum(), "same")[len(pulse):-len(pulse)]
    x = tone(freq + glide * RATE / n)
    ramp = np.minimum(1, np.minimum(np.arange(len(x)), np.arange(len(x))[::-1]) / (n / 8))
    return x * ramp


def make_ft8():
    turns = [["CQ Q0ABC IO91", "Q9XYZ Q5AA JO22", "Q3DEF Q8LMN -07", "CQ Q1GH KP20", "Q6RST Q2UV R-12", "Q4WX Q7JKL RR73",
              "Q0MNO Q9PQ 73", "CQ Q5ZZ FN31", "Q3FF Q0HI -18", "CQ Q6TT RE68"],
             ["Q0ABC Q3TT QF56", "Q5AA Q9XYZ +02", "Q8LMN Q3DEF R-03", "Q1GH Q6BC PM95", "Q2UV Q6RST RRR", "CQ Q7JKL JN58",
              "Q5ZZ Q4EE GG66", "Q0HI Q3FF R-14", "CQ Q1WW LO85"],
             ["Q3TT Q0ABC -15", "Q9XYZ Q5AA R-09", "Q3DEF Q8LMN RR73", "Q6BC Q1GH -01", "Q6RST Q2UV 73", "Q7JKL Q0KK IM76",
              "CQ Q9PQ OL32", "Q4EE Q5ZZ -11", "Q3FF Q0HI RR73"]]
    places = [[388, 655, 930, 1190, 1502, 1780, 2205, 2640, 2390, 260],
              [520, 655, 1085, 1190, 1655, 1960, 2480, 2300, 2790],
              [388, 780, 930, 1330, 1502, 1960, 2205, 2640, 2390]]
    loud = [[13, 2, 8, -6, 15, 4, -9, 7, -12, -10], [2, 11, -8, 6, -2, 14, -5, -12, -9], [14, 0, 8, 5, 15, -8, 3, 6, -11]]
    parts = []
    for turn in range(3):
        for message, freq, db in zip(turns[turn], places[turn], loud[turn]):
            parts.append((15 * turn + .5 + rng.uniform(0, .5), ft8(message, freq), db))
    air = band(on_air(parts, 45), 200, 3000)
    save_picture("ft8", air, 200, 3000)
    return air[:15 * RATE], air


# ---- Morse

MORSE = dict(zip("ACDEKLNQ0", (".-", "-.-.", "-..", ".", "-.-", ".-..", "-.", "--.-", "-----")))


def morse(text, words_a_minute):
    dot = 1.2 / words_a_minute
    on = []
    for word in text.split():
        for letter in word:
            for mark in MORSE[letter]:
                on += [1] * (3 if mark == "-" else 1) + [0]
            on += [0, 0]
        on += [0] * 4
    key = np.repeat(np.array(on, float), seconds(dot))
    soft = np.hanning(seconds(.012))
    return np.convolve(key, soft / soft.sum(), "same")


def make_morse():
    key = morse("CQ CQ DE N0CALL K", 15)
    air = on_air([(.4, shift(key, 600), 22)], len(key) / RATE + .4)
    # the first three seconds: the letters C and Q, read from the bottom up
    save_picture("morse", air[:seconds(3.2)], 0, 1200, window=.05)
    air = band(air, 350, 850)
    return air, air


# ---- voice, AM and FM

def make_voice():
    words = speech("Good evening from London.")
    pause = silence(.7)
    turn = np.concatenate([words, pause])
    air = on_air([(.4, np.tile(turn, 4), 24)], .4 + 4 * len(turn) / RATE)
    save_picture("voice", air, -1500, 4500, window=.06)
    cut = np.array([0, 1, 2, 3, 4]) * len(turn) + seconds(.4)
    cut[0] = 0
    # the dial is right, 250 Hz too low, 250 Hz too high, and then at the voice's other edge with the other side band
    sound = [band(shift(air[a:b], off), 250, 2900).real for a, b, off in zip(cut, cut[1:], (0, 250, -250))]
    sound.append(band(shift(air[cut[3]:cut[4]], -3000), -2900, -100).real)
    return np.concatenate(sound), None


def make_am():
    rate = 24000
    words = speech("This is a made up radio station.", "slt", rate).real
    tune = []
    for note, beats in ((67, 1), (72, 1), (76, 1), (74, 1), (71, 1), (67, 1), (69, 2), (74, 1), (77, 1), (76, 1), (72, 1), (74, 1), (72, 3)):
        t = np.arange(seconds(.42 * beats, rate)) / rate
        f = 440 * 2 ** ((note - 69) / 12)
        tune.append(sum(np.sin(2 * np.pi * f * k * t) / k ** 1.5 for k in range(1, 7)) * np.minimum(1, t * 80) * np.exp(-t * 3))
    tune = np.concatenate(tune)
    programme = silence(12.6, rate)
    programme[seconds(.8, rate):][:len(tune)] += tune / np.abs(tune).max() * .75
    programme[seconds(8.6, rate):][:len(words)] += words / np.abs(words).max() * .8
    air = on_air([(0, (1 + programme) * np.exp(.7j), 34)], 12.6, rate)
    save_picture("am", air, -6000, 6000, rate, window=.09, top=75)
    heard = np.abs(band(air, -4500, 4500, rate))
    heard = resample(heard - heard.mean(), rate, RATE)
    return heard, None


def make_fm():
    rate = 48000
    words = speech("When I talk, the hiss goes away. When I stop, it comes back.", "slt", rate).real
    start, end = 2.5, 3.2 + len(words) / rate + .5
    voice = np.zeros(seconds(end - start, rate))
    voice[seconds(.7, rate):][:len(words)] = words / np.abs(words).max()
    air = on_air([(start, tone(2800 * voice, rate), 32)], end + 2.5, rate)
    save_picture("fm", air, -10000, 10000, rate, window=.06)
    heard = band(air, -6000, 6000, rate, 500)
    heard = band(np.angle(heard[1:] * np.conj(heard[:-1])), 200, 3400, rate).real
    # In a real radio the hiss is far louder than the voice. Here it is turned down, or people would turn the example down and miss the voice
    at = np.arange(len(heard)) / rate
    quiet = np.clip(np.maximum(start - at, at - end) / .01 + .5, 0, 1)
    return resample(heard * level(-26 * quiet), rate, RATE), None


# ---- typed text

RTTY = "\0E\nA SIU\rDRJNFCKTZLWHYPQOBG\1MXV\2", "\0003\n- '87\r$4\a,!:(5\")2#6019?&\1./;\2"


def rtty(text, centre=1500):
    """Radio teletype as hams send it: 45.45 baud, two tones 170 Hz apart, five bits a letter between a start and a stop."""
    codes, figures = [31, 31], False
    for letter in text:
        if letter not in " \n" and (letter in RTTY[0]) == figures:
            figures = not figures
            codes.append(27 if figures else 31)
        codes.append(RTTY[figures].index(letter))
        figures = figures and letter != " "
    marks = [(1, 12)] + [pair for code in codes for pair in [(0, 1)] + [(code >> k & 1, 1) for k in range(5)] + [(1, 1.5)]]
    ends = np.cumsum([length for _, length in marks]) / 45.45
    bit = np.searchsorted(ends, np.arange(int(ends[-1] * RATE)) / RATE, "right")
    high = np.array([mark for mark, _ in marks] + [1])[bit]
    return tone(centre - 85 + 170 * high)


def make_rtty():
    x = rtty("CQ CQ DE N0CALL N0CALL N0CALL K\nCQ CQ DE N0CALL N0CALL K")
    air = band(on_air([(.6, x, 18)], len(x) / RATE + 1), 200, 2800)
    save_picture("rtty", air[:seconds(12.5)], 900, 2100, window=.09)
    return air[:seconds(12.5)], air


PSK = dict(zip(" .0123456789ACDELMNOQXYZabcdefghijklmnopqrstuvwxyz", """1 1010111 10110111 10111101 11101101 11111111 101110111 101011011 101101011 110101101 110101011
110110111 1111101 10101101 10110101 1110111 11010111 10111011 11011101 10101011 111011101 101110101 101111011 1010101101 1011 1011111 101111 101101 11 111101 1011011 101011
1101 111101011 10111111 11011 111011 1111 111 111111 110111111 10101 10111 101 110111 1111011 1101011 11011111 1011101 111010101""".split()))


def psk31(text, freq):
    """31.25 bits a second: a zero turns the tone's phase half way round, and the letters used most have the fewest bits."""
    stream = "0" * 40 + "".join(PSK[letter] + "00" for letter in text) + "1" * 30
    phase = np.cumprod([1] + [1 if bit == "1" else -1 for bit in stream] + [1])
    t = np.arange((len(phase) - 1) * RATE * 4 // 125) / (RATE * 4 / 125)
    k, part = t.astype(int), t % 1
    blend = .5 + .5 * np.cos(np.pi * part)
    return shift(phase[k] * blend + phase[k + 1] * (1 - blend), freq)


def make_psk31():
    a = psk31("CQ CQ de N0CALL N0CALL N0CALL pse k", 1000)
    b = psk31("the weather here is fine and the antenna is a wire in the garden ok", 1190)
    c = psk31("thanks for the report and good evening", 770)
    air = band(on_air([(.5, a, 15), (0, b, 3), (3, c, -4)], 14.5), 200, 2800)
    save_picture("psk31", air, 600, 1400, window=.3)
    return air, air


SITOR = {letter: code for letter, code in zip(RTTY[0], "YBYBYBB YBBYBYB YYBBYBB BBBYYYB YYBBBYB BBYBYYB BYBBYYB YBBBYYB YYYBBBB BBYYBYB BYBYBYB BBBYBYY BYYBBYB BBYBBYY BYBBBYY YBBBBYY "
         "YYBYBBB BBYYYBB BYBYYBB BBBYYBY BYYBYBB BBYBYBY BYBBYBY YBBBYBY BYYYBBB YBYYBBB BYBYBBY YBBYBBY BYYBBBY YBYBBBY YYBBBBY YBYBBYB".split())}


def navtex(text, centre=1000):
    """SITOR B, as NavTex uses it: 100 baud, two tones 170 Hz apart, seven bits a letter with four high ones; each letter comes again 280 ms later."""
    codes, figures = [SITOR["\2"]], False
    for letter in text.replace("\n", "\r\n"):
        if letter not in " \r\n" and (letter in RTTY[0]) == figures:
            figures = not figures
            codes.append(SITOR["\1" if figures else "\2"])
        codes.append(SITOR[RTTY[0][RTTY[figures].index(letter)]])
    first, second = "BBBBYYY", "YBBYYBB"
    ahead = [second] * 10 + codes + [first] * 2
    behind = [first] * 12 + codes
    stream = "".join(a + b for a, b in zip(ahead, behind))
    high = np.repeat([letter == "B" for letter in stream], RATE // 100)
    soft = np.hanning(50)
    glide = np.convolve(np.pad(high.astype(float), 50, "edge"), soft / soft.sum(), "same")[50:-50]
    return tone(centre - 85 + 170 * glide)


def make_navtex():
    x = navtex("ZCZC XZ01\nMADE UP MESSAGE FOR THE FIELD GUIDE\nWIND WEST 5. SEA CALM. RAIN\nNNNN")
    air = band(on_air([(.3, x, 20)], .6 + len(x) / RATE), 200, 2800)
    save_picture("navtex", air, 400, 1600, window=.09)
    return air, air


# ---- pictures sent as sound

def sstv(image):
    """Martin 1: 256 lines of 320 dots, green, blue, red; dark is 1500 Hz and bright 2300 Hz, with a short 1200 Hz tone before each line."""
    code = 44
    marks = [int(b) for b in f"{code:07b}"[::-1]] + [bin(code).count("1") % 2]
    head = [(1900, 300), (1200, 10), (1900, 300), (1200, 30)] + [(1100 if b else 1300, 30) for b in marks] + [(1200, 30)]
    freq, length = [list(part) for part in zip(*head)]
    for line in np.asarray(image.convert("RGB"), float):
        freq += [1200, 1500]
        length += [4.862, .572]
        for colour in (1, 2, 0):
            freq += list(1500 + line[:, colour] * 800 / 255) + [1500]
            length += [.4576] * 320 + [.572]
    ends = np.cumsum(length) / 1000
    return tone(np.array(freq + [1500])[np.searchsorted(ends, np.arange(int(ends[-1] * RATE)) / RATE, "right")])


def postcard():
    """A made-up picture: evening hills, a sun and the station's name."""
    im = Image.new("RGB", (320, 256))
    pen = ImageDraw.Draw(im)
    for y in range(256):
        pen.line([(0, y), (320, y)], (min(255, 40 + y), 90 + y // 3, 200 - y // 2))
    pen.ellipse([200, 70, 256, 126], (255, 240, 120))
    for height, colour, bend in ((150, (60, 110, 90), 90), (185, (30, 80, 50), 60), (215, (15, 45, 25), 130)):
        pen.polygon([(0, 256)] + [(x, height - 22 * np.sin(x / bend + height)) for x in range(321)] + [(320, 256)], colour)
    pen.rectangle([0, 0, 320, 34], (20, 20, 60))
    pen.text((10, 4), "CQ DE N0CALL", (255, 255, 255), ImageFont.load_default(24))
    return im


def make_sstv():
    x = sstv(postcard())
    air = band(on_air([(.4, x, 24)], len(x) / RATE + 1), 200, 2900)
    first = air[:seconds(14.5)]
    save_picture("sstv", first, 1000, 2500, window=.04)
    return first, air


def chart(width):
    """A made-up weather chart: two coasts, rings of equal pressure, a high and a low."""
    im = Image.new("L", (width, 460), 255)
    pen = ImageDraw.Draw(im)
    big = ImageFont.load_default(48)
    pen.rectangle([6, 6, width - 7, 453], outline=0, width=4)
    pen.text((40, 24), "MADE UP CHART FOR THE FIELD GUIDE", 0, big)
    for middle, rings, letter in (((520, 260), 4, "L"), ((1280, 250), 3, "H")):
        for ring in range(1, rings + 1):
            around = np.linspace(0, 2 * np.pi, 200)
            far = ring * 62 * (1 + .12 * np.sin(2 * around + ring / 3) + .06 * np.sin(3 * around))
            pen.line([(middle[0] + 1.5 * r * np.cos(a), middle[1] + .55 * r * np.sin(a)) for a, r in zip(around, far)], 0, 4)
        pen.text(middle, letter, 0, ImageFont.load_default(72), anchor="mm")
    for edge, side in ((250, -1), (1600, 1)):
        walk = np.convolve(np.cumsum(rng.standard_normal(500)) * 5, np.ones(9) / 9, "same")
        pen.line([(edge + w + side * y / 4, y) for y, w in enumerate(walk[:460])], 0, 7)
    return im


def fax(image):
    """120 lines a minute at 576: start tone 5 s, phasing 30 s, the chart, stop tone 5 s; white is 2300 Hz and black 1500 Hz."""
    line = RATE // 2
    phasing = np.where(np.arange(line) < line * .95, 0, 1)
    dots = np.asarray(image, float) / 255
    lines = dots[:, np.arange(line) * dots.shape[1] // line].reshape(-1)
    wave_of = lambda hz: (np.arange(5 * RATE) * hz * 2 // RATE + 1) % 2
    return tone(1500 + 800 * np.concatenate([wave_of(300), np.tile(phasing, 60), lines, wave_of(450), np.zeros(5 * RATE)]))


def make_weather_fax():
    x = fax(chart(1810))
    air = band(on_air([(3, x, 24)], len(x) / RATE + 3), 200, 2900)
    # the example starts in the chart, 15 lines after its beginning
    piece = air[seconds(3 + 35 + 7.5):][:seconds(14)]
    save_picture("weather-fax", piece, 1200, 2600, window=.05)
    return piece, air


# ---- quiet and strong ones

WSPR_SYNC = bits(0x302389780940b34686aa4b1a8824ecd1c14c06b18, 162)


def wspr(message, freq):
    """Callsign, grid square and power in 162 tones, 110.6 s; the four tones are only 1.46 Hz apart."""
    call, grid, power = message.split()
    call = (call if call[2].isdigit() else " " + call).ljust(6)
    who = 0
    for letter, alphabet in zip(call, (LETTERS[1:] + " ", LETTERS[1:], LETTERS[1:11], *[LETTERS[11:] + " "] * 3)):
        who = who * len(alphabet) + alphabet.index(letter)
    where = (179 - 10 * (ord(grid[0]) - 65) - int(grid[2])) * 180 + 10 * (ord(grid[1]) - 65) + int(grid[3])
    state, code = 0, []
    for bit in bits(who, 28) + bits(where * 128 + int(power) + 64, 22) + [0] * 31:
        state = (state << 1 | bit) & 0xFFFFFFFF
        code += [bin(state & 0xF2D05351).count("1") % 2, bin(state & 0xE4613C47).count("1") % 2]
    places = [k for k in (int(f"{i:08b}"[::-1], 2) for i in range(256)) if k < 162]
    data = np.zeros(162, int)
    data[places] = code
    x = tone(freq + np.repeat(2 * data + WSPR_SYNC, 8192) * RATE / 8192)
    return x


def make_wspr():
    parts = []
    for message, freq, db in (("Q0ABC IO91 23", 1423, 2), ("Q5XYZ JO22 30", 1441, -8), ("Q9PQR KP20 37", 1458, -14), ("Q3DEF JN58 23", 1476, -3), ("Q7GH FN31 37", 1493, -11),
                              ("Q1KLM IM76 20", 1511, -17), ("Q8TU QF56 37", 1530, -6), ("Q2VWX PM95 33", 1549, -15), ("Q6RS EM12 27", 1571, -10)):
        parts.append((1 + rng.uniform(0, .6), wspr(message, freq - 2.2), db))
    air = band(on_air(parts, 120), 200, 2800)
    save_picture("wspr", air, 1400, 1600, window=1.4, top=55)
    return air[seconds(20):][:seconds(12)], air


def olivia(text, centre=1500):
    """Olivia 8/250: eight tones 31.25 Hz apart; 64 tones in a row carry three letters, each letter spread over all of them."""
    n = RATE * 4 // 125
    scramble = 0xE257E6D0291574EC
    walsh = np.array([[1 - 2 * (bin(row & ~k).count("1") % 2) for k in range(64)] for row in range(64)])
    pulse = .5 - .5 * np.cos(2 * np.pi * np.arange(2 * n) / (2 * n))
    text = text.ljust(-(-len(text) // 3) * 3)
    symbols = []
    for block in range(0, len(text), 3):
        data = np.zeros(64, int)
        for row, letter in enumerate(text[block:block + 3]):
            line = walsh[ord(letter) % 64] * (1 if ord(letter) < 64 else -1)
            line = line * [-1 if scramble >> (k + 13 * row) % 64 & 1 else 1 for k in range(64)]
            for k in np.flatnonzero(line < 0):
                data[k] |= 1 << (row + k) % 3
        symbols += list(data ^ data >> 1)
    x = np.zeros((len(symbols) + 1) * n, complex)
    phase = 0
    t = (np.arange(2 * n) - n) / RATE
    for k, symbol in enumerate(symbols):
        freq = centre + (symbol - 3.5) * 31.25
        x[k * n:(k + 2) * n] += pulse * np.exp(1j * (phase + 2 * np.pi * freq * t))
        phase += 2 * np.pi * freq * n / RATE + rng.choice([-1, 1]) * np.pi / 2
    return x


def make_olivia():
    x = olivia("CQ CQ DE N0CALL N0CALL N0CALL PSE K")
    air = band(on_air([(.4, x, 10)], len(x) / RATE + .8), 200, 2800)
    piece = air[:seconds(14.8)]
    save_picture("olivia", piece, 1050, 1950, window=.06)
    return piece, air


# ---- HFDL

HFDL_START = "0101101110111100011101000101011100000011110110011000100100111001111100100000100011010101001101101001010000101100001100101111111"
HFDL_SPEED = "0111011011110100010110010111110001000000110011011000111001110101110000100110000010101011010010010100111100100011010100001111111"
HFDL_CHECK = "000100110101111"


def hfdl(station, slot):
    """The short message a ground station sends at the start of each 32 s, 300 bits a second, as 1800 half turns a second of a 1440 Hz tone."""
    text = bytearray([0x28, 0x80 | station, slot & 255, slot >> 8] + [0] * 60)
    crc = 0xFFFF
    for bit in (byte >> k & 1 for byte in text for k in range(8)):
        crc = (crc ^ bit) >> 1 ^ (0x8408 if (crc ^ bit) & 1 else 0)
    text += (crc ^ 0xFFFF).to_bytes(2, "little")
    size = 72 * 30
    data = [byte >> k & 1 for byte in text for k in range(8)]
    state, code = 0, []
    for bit in (data + [0] * size)[:size // 4]:
        state = (state << 1 | bit) & 127
        code += [bin(state & 0x6D).count("1") % 2] * 2 + [bin(state & 0x4F).count("1") % 2] * 2
    # the 40 row table that spreads the bits out in time
    wide = size // 40
    row, column, put = 0, 0, []
    for _ in range(size):
        put.append(row * wide + column)
        row = (row + 1) % 40
        column = (column + (row == 0) - 17) % wide
    take = [(9 * k % 40) * wide + k // 40 for k in range(size)]
    table = np.zeros(size, int)
    table[take] = code
    register, mask = 0b100110101001011, []
    while len(mask) < size:
        if len(mask) % 120 == 0:
            register = 0b100110101001011
        bit = (register ^ register >> 14) & 1
        register = (register << 1 | bit) & 0x7FFF
        mask.append(bit)
    chips = table[put] ^ mask
    start, speed, check = ([int(c) for c in word] for word in (HFDL_START, HFDL_SPEED, HFDL_CHECK))
    flips = [0] * 448 + start * 2 + [speed[(72 + k) % 127] for k in range(142)] + check * 9
    for k in range(0, size, 30):
        flips += list(chips[k:k + 30]) + check
    spikes = np.zeros(len(flips) * 20)
    spikes[::20] = 1 - 2 * np.array(flips)
    t = np.arange(-160, 161) / 20 + 1e-7
    beta = .31
    pulse = (np.sin(np.pi * t * (1 - beta)) + 4 * beta * t * np.cos(np.pi * t * (1 + beta))) / (np.pi * t * (1 - (4 * beta * t) ** 2))
    return shift(np.convolve(spikes, pulse)[::3], 1440)


def make_hfdl():
    parts = [(at, hfdl(station, slot), db) for at, station, slot, db in ((.5, 7, 100, 20), (3.2, 3, 101, 7), (6.3, 7, 102, 18), (9.8, 5, 103, 13), (12.4, 7, 104, 20))]
    air = band(on_air(parts, 15), 200, 2900)
    save_picture("hfdl", air, 200, 2900, window=.05)
    return air, air


# ---- wide noises and steady lines

def make_wide_noises():
    rate = 48000
    length = 14
    t = np.arange(seconds(length, rate)) / rate
    # a radar behind the horizon: 50 sweeps a second, each 20 kHz wide, heard by two ways through the sky
    sweep = np.exp(2j * np.pi * (-10000 * (t % .02) + 500000 * (t % .02) ** 2))
    late = np.roll(sweep, seconds(.0011, rate))
    radar = sweep * fading(len(t), .3, .25, rate) + .6 * late * fading(len(t), .2, .5, rate)
    on = np.clip(np.minimum(t - 2.5, 12.6 - t) * 200, 0, 1)
    parts = [(0, radar * on, 27), (0, tone(np.full(len(t), -17500.), rate), 14), (0, tone(np.full(len(t), 16200.), rate), 9)]
    air = on_air(parts, length, rate)
    save_picture("wide-noises", air, -24000, 24000, rate, window=.02)
    # the dial is in the middle of the radar, on upper side band
    return resample(band(shift(air, 2000, rate), 250, 2900, rate).real, rate, RATE), None


def make_steady_lines():
    length = 14
    t = np.arange(seconds(length)) / RATE
    wander = 1900 + 170 * np.interp(t, np.linspace(0, length, 9), [0, .5, .3, .9, .6, 1.4, 1.1, 1.8, 1.5])
    supply = tone(wander + 45 * np.sin(2 * np.pi * 100 * t) + 25 * np.convolve(rng.standard_normal(len(t)), np.ones(40) / 6, "same"))
    air = band(on_air([(0, supply, 13)], length) + level(12) * tone(np.full(len(t), 800.)), 200, 2900)
    save_picture("steady-lines", air, 200, 2900, window=.1)
    return air, None


MAKERS = {name[5:].replace("_", "-"): make for name, make in list(globals().items()) if name.startswith("make_")}


def main():
    global rng
    ask = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ask.add_argument("--whole", type=pathlib.Path, metavar="DIR", help="also write the whole transmissions there")
    ask.add_argument("names", nargs="*", metavar="name", help=", ".join(MAKERS))
    args = ask.parse_args()
    for folder in ("examples", "pictures"):
        (GUIDE / folder).mkdir(parents=True, exist_ok=True)
    for name in args.names or MAKERS:
        rng = np.random.default_rng(sum(map(ord, name)))
        sound, whole = MAKERS[name]()
        save_sound(name, sound)
        if args.whole and whole is not None:
            save_wave(args.whole, name, whole)
        print(f"{name}: {len(sound) / RATE:.1f} s, {(GUIDE / 'examples' / (name + '.flac')).stat().st_size / 1000:.0f} kB")


if __name__ == "__main__":
    main()
