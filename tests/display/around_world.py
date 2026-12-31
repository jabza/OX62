"""What the pretend services say to what appears around the apps: the five messages of MSG and three towns."""

MESSAGES = [
    {"n": 1, "name": "CQ", "repeat": False, "wait_s": 10, "text": "CQ CQ DE {MY} {MY} K", "seconds": 3.2,
     "recorded": 1798675200},
    {"n": 2, "name": "Answer", "repeat": False, "wait_s": 10, "text": "{TO} DE {MY} {MY} K", "seconds": 0,
     "recorded": None},
    {"n": 3, "name": "Report", "repeat": True, "wait_s": 25, "text": "UR {RST} {RST} {TO} DE {MY} K", "seconds": 0,
     "recorded": None},
    {"n": 4, "name": "Thanks", "repeat": False, "wait_s": 10, "text": "TU 73 {TO} DE {MY} E E", "seconds": 0,
     "recorded": None},
    {"n": 5, "name": "Message 5", "repeat": False, "wait_s": 10, "text": "", "seconds": 0, "recorded": None}]
TOWNS = [{"name": "London", "area": "England", "cc": "GB", "country": "United Kingdom", "grid": "IO91WM", "zone": "Europe/London"},
         {"name": "Londonderry", "area": "Northern Ireland", "cc": "GB", "country": "United Kingdom", "grid": "IO64IX",
          "zone": "Europe/London"},
         {"name": "London", "area": "Ontario", "cc": "CA", "country": "Canada", "grid": "EN92JX", "zone": "America/Toronto"}]
