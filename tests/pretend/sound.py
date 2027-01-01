"""The pretend radio's sound card: the two wires between Linux and the radio chip.

It takes the place of the real card in the radio's own PipeWire (card.conf in this folder), with a pipe behind each
wire: ox62.radio gives what this writes, and what reaches ox62.card is read here.
"""

import fcntl
import os
import struct

import numpy as np

RATE = 48000
KEEP_S = 600  # of the card's and the speaker's sound, so that a radio left running doesn't fill the disk


class Wav:
    """A file that is right at any moment, also when nobody closes it."""

    def __init__(self, path, most_s=None):
        self.file = open(path, "wb")
        self.samples = 0
        self.most = most_s * RATE if most_s else None
        self.file.write(struct.pack("<4sI4s4sIHHIIHH4sI", b"RIFF", 36, b"WAVE", b"fmt ", 16, 1, 1, RATE, RATE * 2, 2, 16,
                                    b"data", 0))  # fmt: skip
        self.file.flush()

    def write(self, data):
        if self.most is not None:
            data = data[: max(0, self.most - self.samples) * 2]
        if not data:
            return
        self.file.write(data)
        self.samples += len(data) // 2
        for at, value in ((4, 36 + self.samples * 2), (40, self.samples * 2)):
            self.file.seek(at)
            self.file.write(struct.pack("<I", value))
        self.file.seek(0, os.SEEK_END)
        self.file.flush()


class Sound:
    """Without a folder of pipes there is no PipeWire: everything works, but nobody plays or hears anything."""

    def __init__(self, pipes, folder):
        def open_pipe(name, size):
            if not pipes:
                return None
            fd = os.open(os.path.join(pipes, name), os.O_RDWR | os.O_NONBLOCK)
            fcntl.fcntl(fd, fcntl.F_SETPIPE_SZ, size)
            return fd

        self.radio = open_pipe("radio", 16384)  # small, so that what you hear is less than 0.1 s old
        self.card = open_pipe("card", 1 << 20)
        self.card_file = Wav(os.path.join(folder, "card.wav"), KEEP_S)
        self.speaker_file = Wav(os.path.join(folder, "speaker.wav"), KEEP_S)
        self.air_file = Wav(os.path.join(folder, "on-air.wav"))
        self.level = 0.0  # how loud Linux plays, 0 to 1

    def play_radio(self, x):
        if self.radio is not None:
            both = np.repeat((np.clip(x, -1, 1) * 32767).astype("<i2"), 2)  # left and right are the same
            try:
                return os.write(self.radio, both.tobytes()) == both.nbytes
            except BlockingIOError:
                pass  # nobody listens, or not fast enough
        return False

    def take(self):
        """What Linux played on its wire since the last time."""
        data = b""
        while self.card is not None:
            try:
                data += os.read(self.card, 1 << 16)
            except BlockingIOError:
                break
        self.level *= 0.8
        if not data:
            return b""
        x = np.frombuffer(data[: len(data) // 4 * 4], "<i2").reshape(-1, 2).mean(axis=1).astype("<i2")
        self.level = max(self.level, np.abs(x.astype(int)).max() / 32768)
        self.card_file.write(x.tobytes())
        return x.tobytes()
