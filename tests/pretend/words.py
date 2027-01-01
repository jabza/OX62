"""The 54 settings of the radio chip: where each one sits, and what it may be."""

BLOCK_BYTES = 216
MODES = ["lsb", "lsb-d", "usb", "usb-d", "cw", "cw-r", "am", "sam", "fm", "wfm"]
CW = (4, 5)
AM = (6, 7)
FM = 8
FM_RADIO = 9

# name: (word, lowest bit, bits, lowest value, highest value). A lowest value under 0 means it is signed.
FIELDS = {
    "hz_a": (1, 0, 32, 0, 2**32 - 1),
    "att_a": (2, 0, 32, 0, 1),
    "pre_a": (3, 0, 32, 0, 1),
    "mode_a": (4, 0, 32, 0, 9),
    "agc_a": (5, 0, 32, 0, 3),
    "hz_b": (7, 0, 32, 0, 2**32 - 1),
    "att_b": (8, 0, 32, 0, 1),
    "pre_b": (9, 0, 32, 0, 1),
    "mode_b": (10, 0, 32, 0, 9),
    "agc_b": (11, 0, 32, 0, 3),
    "voice_recorder": (12, 3, 1, 0, 1),
    "scan": (12, 4, 1, 0, 1),
    "tune_flag": (12, 5, 1, 0, 1),
    "atu": (12, 12, 1, 0, 1),
    "atu_tune": (12, 13, 1, 0, 1),
    "send_linux": (12, 14, 1, 0, 1),
    "calibrate": (12, 15, 1, 0, 1),
    "power_off": (12, 16, 1, 0, 1),
    "send_talk": (12, 18, 1, 0, 1),
    "send_usb": (12, 19, 1, 0, 1),
    "mirrored": (12, 23, 1, 0, 1),
    "use_b": (13, 0, 8, 0, 1),
    "volume": (14, 0, 8, 0, 100),
    "rf_gain": (15, 0, 8, 0, 100),
    "tenth_watts": (15, 8, 8, 0, 80),
    "network": (17, 0, 17, 0, 2**17 - 1),
    "line_in": (20, 0, 8, 0, 36),
    "line_out": (20, 8, 8, 0, 36),
    "mic_gain": (20, 16, 8, 0, 50),
    "hand_mic_gain": (20, 24, 8, 0, 50),
    "mic": (21, 0, 2, 0, 2),
    "charging": (21, 4, 1, 0, 1),
    "phones": (21, 5, 1, 0, 1),
    "squelch": (21, 8, 8, 0, 100),
    "squelch_fm": (21, 16, 8, 0, 100),
    "squelch_on": (21, 24, 1, 0, 1),
    "vox_sensitivity": (22, 0, 7, 0, 100),
    "vox_ignore_speaker": (22, 7, 7, 0, 100),
    "vox_stop_ms": (22, 14, 12, 0, 2000),
    "vox": (22, 26, 1, 0, 1),
    "nr_strength": (23, 0, 8, 0, 60),
    "nb_width": (23, 8, 8, 0, 100),
    "nb_strength": (23, 16, 8, 0, 100),
    "nr": (23, 24, 1, 0, 1),
    "nb": (23, 25, 1, 0, 1),
    "notch_hz": (24, 0, 12, 0, 3000),
    "notch_width_hz": (24, 12, 12, 0, 100),
    "notch": (24, 24, 2, 0, 2),
    "compression": (25, 0, 4, 0, 3),
    "compression_on": (25, 4, 1, 0, 1),
    "agc_knee_db": (27, 0, 8, -100, 0),
    "agc_slope_db": (27, 8, 4, 0, 10),
    "agc_hang": (27, 12, 1, 0, 1),
    "agc_ms": (28, 0, 32, 0, 10000),
    "monitor": (29, 0, 8, 0, 100),
    "span": (29, 8, 4, 0, 3),
    "high_hz": (30, 0, 16, -32768, 32767),
    "low_hz": (30, 16, 16, -32768, 32767),
    "word_32": (32, 0, 8, 0, 255),
    "key_wpm": (33, 0, 8, 5, 50),
    "key_kind": (33, 8, 2, 0, 2),
    "key_iambic": (33, 10, 2, 0, 1),
    "key_tone_hz": (33, 12, 11, 400, 1200),
    "key_volume": (33, 23, 6, 0, 63),
    "key_trainer": (33, 29, 1, 0, 1),
    "break_in_ms": (34, 0, 16, 0, 1000),
    "dash_tenths": (34, 16, 16, 25, 45),
    "bias_driver": (41, 0, 16, 0, 65535),
    "bias_final": (41, 16, 16, 0, 65535),
    "rit_hz": (42, 0, 32, -1500, 1500),
    "xit_hz": (43, 0, 32, -1500, 1500),
}
for word, name in ((35, "tone"), (36, "fm_tone"), (37, "mic_tone")):
    for n in range(5):
        FIELDS[f"{name}_{n + 1}_db"] = (word, 5 * n, 5, -10, 10)
    FIELDS[f"{name}_on"] = (word, 25, 1, 0, 1)


def get(words, name):
    word, shift, bits, low, _ = FIELDS[name]
    value = words[word] >> shift & (1 << bits) - 1
    return value - (1 << bits) if low < 0 and value >> (bits - 1) else value


def decode(words):
    return {name: get(words, name) for name in FIELDS}


def wrong(words, n):
    """What is wrong with word n: values out of range, and bits that have no known use or that must stay 0."""
    known = 0
    found = []
    for name, (word, shift, bits, low, high) in FIELDS.items():
        if word != n:
            continue
        known |= (1 << bits) - 1 << shift
        value = get(words, name)
        if not low <= value <= high:
            found.append(f"{name} is {value}, not {low} to {high}")
    if spare := words[n] & ~known & 0xFFFFFFFF:
        found.append(f"bits 0x{spare:X} must stay 0")
    return found
