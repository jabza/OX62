"""The chip's bootloader, for trying the firmware update. The answers are Xiegu's own, as OpenX6X00's updater
(tools/base_update/test/sim.py, LGPL 2.1 or later) knows them.
"""

import binascii

FAILURES = ("", "dead", "no_erase", "no_start", "bad_packet", "cancel", "no_end")


class Bootloader:
    def __init__(self, fail="", erase_s=1.5):
        self.fail = fail
        self.erase_s = erase_s
        self.buffer = b""
        self.receiving = False
        self.image = bytearray()
        self.number = 1
        self.done = False

    def take(self, data):
        """Bytes from the serial line in, answers out: (seconds to wait, bytes)."""
        if self.fail == "dead":
            return []
        self.buffer += data
        out = []
        while self.buffer:
            if not self.receiving:
                out += self.command(self.buffer[:1])
                self.buffer = self.buffer[1:]
            elif self.buffer[:1] == b"\x04":
                self.buffer = self.buffer[1:]
                if self.fail != "no_end":
                    out.append((0, b"\x06"))
                    self.done = True
            elif len(self.buffer) >= 1029:
                out.append((0, self.packet(self.buffer[:1029])))
                self.buffer = self.buffer[1029:]
            else:
                break
        return out

    def command(self, c):
        if c == b"c":
            return [(0, b"y")]
        if c == b"r" and self.fail != "no_erase":
            return [(self.erase_s, b"g")]
        if c == b"p":
            self.receiving = self.fail != "no_start"
            return [(0, b"g"), (0.2, b"CC")] if self.receiving else [(0, b"g")]
        return []

    def packet(self, p):
        if self.fail == "bad_packet" and self.number == 100:
            return b"\x15"
        if self.fail == "cancel" and self.number == 50:
            return b"\x18"
        head = bytes([2, self.number & 0xFF, ~self.number & 0xFF])
        if p[:3] != head or binascii.crc_hqx(p[3:1027], 0).to_bytes(2, "big") != p[1027:]:
            return b"\x15"
        self.image += p[3:1027]
        self.number += 1
        return b"\x06"
