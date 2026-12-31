"""What the services say in the tests and the pictures of the main screen."""

QSO = [
    {"time": 1798676010, "yours": False, "text": "DL0CALL DE OK0CALL OK0CALL OK0CALL K", "sure": 36,
     "calls": [[0, 7], [11, 7], [19, 7], [27, 7]]},
    {"time": 1798676050, "yours": False,
     "text": "OK0CALL DE DL0CALL GE TNX FER CALL UR RST 599 599 NAME HANS QTH BERLIN HW? OK0CALL DE DL0C", "sure": 86,
     "calls": [[0, 7], [11, 7], [75, 7]]}]
ANSWER = {"time": 1798676120, "yours": True, "text": "DL0CALL DE N0CALL UR 5NN", "sure": 24, "calls": [[0, 7], [11, 6]]}
READING = {"on": True, "live": True, "lines": QSO, "wpm": 18, "hz": 600, "off_hz": 0, "quality": 0.9}

NAMES = [{"hz": 14_060_000, "name": "QRP calling", "kind": "calling"},
         {"hz": 14_070_000, "name": "PSK31", "kind": "digital"},
         {"hz": 14_074_000, "name": "FT8", "kind": "digital"},
         {"hz": 14_076_000, "name": "PA0CALL", "kind": "activity"},
         {"hz": 14_100_000, "name": "IBP beacons", "kind": "memory"},
         {"hz": 14_112_300, "name": "Birdie", "kind": "birdie"},
         {"hz": 14_118_000, "name": "OK0CALL", "kind": "activity"},
         {"hz": 14_125_000, "name": "Sunday net", "kind": "memory"},
         {"hz": 14_133_000, "name": "A station with a very long name indeed", "kind": "utility"},
         {"hz": 14_145_500, "name": "DX window", "kind": "calling"}]

MESSAGES = [
    {"n": 1, "name": "CQ", "repeat": True, "wait_s": 10, "text": "CQ CQ DE {MY} {MY} K", "seconds": 8.2, "recorded": 1798675200},
    {"n": 2, "name": "Answer", "repeat": False, "wait_s": 10, "text": "{TO} DE {MY} {MY} K", "seconds": 0, "recorded": None},
    {"n": 3, "name": "Report", "repeat": False, "wait_s": 10, "text": "UR {RST} {RST} {TO} DE {MY} K", "seconds": 5, "recorded": 1},
    {"n": 4, "name": "73", "repeat": False, "wait_s": 10, "text": "TU 73 {TO} DE {MY} E E", "seconds": 3.6, "recorded": 1},
    {"n": 5, "name": "My own", "repeat": False, "wait_s": 10, "text": "", "seconds": 0, "recorded": None}]
