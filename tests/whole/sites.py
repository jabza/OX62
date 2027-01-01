#!/usr/bin/env python3
"""The sites that ox62-online asks, all played by this one program, for a test of everything together:

    tests/whole/sites.py COMMAND [ARGUMENT]...

runs the command with OX62_ONLINE_TEST_PORT, which ox62-online in a build with tests asks instead of the real ones, and
OX62_ASKED, the file with every question: one line of JSON for each. It ends with the command.
"""

import datetime
import http.server
import json
import os
import re
import subprocess
import sys
import tempfile
import threading
import time
import urllib.parse

LOGINS = {"qrz": "0000-KEY-1111", "eqsl": "hunter2 eqsl", "clublog": "token-of-mine"}


def stamp(ago=0.0, form="%Y-%m-%dT%H:%M:%SZ"):
    return time.strftime(form, time.gmtime(time.time() - ago))


def adif(text):
    """The contacts in a text of ADIF, each with its fields in small letters."""
    contacts, at, fields = [], 0, {}
    while m := re.compile(r"<([a-z0-9_]+)(?::(\d+)(?::\w)?)?>", re.IGNORECASE).search(text, at):
        name, size = m[1].lower(), int(m[2] or 0)
        at = m.end() + size
        if name == "eoh":
            fields = {}
        elif name == "eor":
            contacts.append(fields)
            fields = {}
        else:
            fields[name] = text[m.end() : at]
    return contacts


# ---- what each site says: (path, headers, body) gives (status, text)


def hamqth(path, _, __):
    spot = lambda call, khz, mode, ago: {
        "spotter": "1Q5XYZ", "dxcall": call, "freq": khz, "band": "20M", "mode": mode, "comment": "", "dxcc": 230,
        "time": stamp(ago), "country": "Somewhere", "continent": "EU", "lotw": False, "eqsl": True,
    }
    if path.startswith("/api/v2/rbn"):
        heard = [{"dxcall": f"1Q{n}ABC", "band": "20M", "mode": "CW", "freq": 14010 + n, "age": 60 * n,
                  "skimmers": [{"call": "1Q5XYZ", "snr": 12}]} for n in range(9)]  # fmt: skip
        return 200, json.dumps({"spots": heard})
    return 200, json.dumps({"spots": [spot("1Q1ABC", 14025.0, "CW", 60), spot("1Q2ABC", 7155.0, "SSB", 400)]})


def spothole(*_):
    hill = {
        "activity": "SOTA",
        "id": "G/LD-001",
        "name": "A hill",
        "ref_type": None,
        "latitude": 54.45,
        "longitude": -3.2,
    }
    return 200, json.dumps([{
        "dx_call": "1Q3ABC/P", "dx_continent": "EU", "de_call": "1Q5XYZ", "de_continent": "EU", "mode": "SSB",
        "mode_type": "PHONE", "freq": 14285000.0, "band": "20m", "comment": "tnx", "qrt": False,
        "activities": ["SOTA"], "time": time.time() - 90, "activity_refs": [hill], "source": "SOTA",
    }])  # fmt: skip


def noaa(path, *_):
    if "solar-cycle" in path:
        now = datetime.datetime.now(datetime.UTC).date()
        months = [(now.year + (now.month - 7 + m) // 12, (now.month - 7 + m) % 12 + 1) for m in range(36)]
        return 200, json.dumps(
            [{"time-tag": f"{y}-{m:02}", "predicted_ssn": 80 - n} for n, (y, m) in enumerate(months)]
        )
    if "flux" in path:
        return 200, json.dumps([{"flux": 140, "time_tag": stamp(7200, "%Y-%m-%dT%H:%M:%S")}])
    if "k-index" in path:
        return 200, json.dumps([{"time_tag": stamp(7200, "%Y-%m-%dT%H:00:00"), "Kp": 2.33, "a_running": 9}])
    return 200, json.dumps([{"time_tag": stamp(60), "max_time": stamp(3600), "max_class": "C4.1", "current_class": "C1.0"}])


def open_meteo(*_):
    days = [(datetime.datetime.now(datetime.UTC).date() + datetime.timedelta(days=n)).isoformat() for n in range(6)]
    now = {"time": stamp(0, "%Y-%m-%dT%H:%M"), "interval": 900, "weather_code": 51, "is_day": 1, "temperature_2m": 4.5,
           "apparent_temperature": 0.8, "relative_humidity_2m": 83, "cloud_cover": 100, "precipitation": 0.1,
           "pressure_msl": 987.4, "wind_speed_10m": 12.6, "wind_gusts_10m": 25.9, "wind_direction_10m": 118,
           "uv_index": 0.0, "visibility": 14620.0}  # fmt: skip
    daily = {"time": days, "sunrise": [d + "T08:05" for d in days], "sunset": [d + "T16:01" for d in days]}
    for name, value in {"weather_code": 63, "temperature_2m_max": 5.1, "temperature_2m_min": 1.2, "precipitation_sum": 2.0,
                        "precipitation_probability_max": 80, "wind_speed_10m_max": 20.0, "wind_gusts_10m_max": 41.0,
                        "wind_direction_10m_dominant": 250, "uv_index_max": 0.5}.items():  # fmt: skip
        daily[name] = [value] * 6
    return 200, json.dumps(
        {"latitude": 51.5, "longitude": 0.0, "utc_offset_seconds": 0, "current": now, "daily": daily}
    )


def adsb_lol(*_):
    one = {"hex": "abc123", "flight": "XYZ123  ", "r": "1Q-ABC", "t": "A20N", "desc": "AIRBUS A-320neo", "alt_baro": 10300,
           "gs": 302.4, "track": 135.2, "baro_rate": -896, "squawk": "2037", "emergency": "none", "lat": 51.6,
           "lon": -0.2, "seen_pos": 1.2, "seen": 0.3}  # fmt: skip
    return 200, json.dumps({"ac": [one], "msg": "No error", "now": 1000 * time.time(), "total": 1})


def qrz(_, __, body):
    f = dict(urllib.parse.parse_qsl(body))
    if f["KEY"] != LOGINS["qrz"]:
        return 200, "STATUS=AUTH&RESULT=AUTH&REASON=invalid api key"
    if f["ACTION"] == "STATUS":
        return 200, "RESULT=OK&COUNT=1&DATA=BOOKID%3A1"
    if f["ACTION"] == "FETCH":
        return 200, "RESULT=FAIL&COUNT=0&REASON=no log entries found"
    return 200, "RESULT=OK&LOGID=1&COUNT=1" if len(adif(f["ADIF"])) == 1 else "RESULT=FAIL&REASON=bad ADIF"


def eqsl(path, _, body):
    if "DownloadInBox" in path:
        return 200, "<html>You have no log entries</html>"
    if f"\r\n\r\n{LOGINS['eqsl']}\r\n" not in body:
        return 200, "<html>Error: No match on eQSL_User/eQSL_Pswd</html>"
    n = len(adif(body))
    return 200, f"<HTML><BODY>\r\nResult: {n} out of {n} records added<BR>\r\n</BODY></HTML>"


def clublog(path, headers, body):
    if headers.get("Authorization") != f"Bearer {LOGINS['clublog']}":
        return 401, '{"error": {"code": "unauthorized", "message": "No such token"}}'
    if path.endswith("/me/usage"):
        return 200, '{"requests": 3}'
    if "/matches" in path:
        return 200, '{"matches": [], "next_cursor": null}'
    if path.endswith("/qsos/query"):
        return 200, '{"qsos": []}'
    return 200, json.dumps({"results": [{"status": "created", "qsoid": 7} for _ in json.loads(body)["qsos"]]})


SITES = {f.__name__: f for f in (hamqth, spothole, noaa, open_meteo, adsb_lol, qrz, eqsl, clublog)}


class Answers(http.server.BaseHTTPRequestHandler):
    def answer(self):
        site, _, path = self.path[1:].partition("/")
        body = self.rfile.read(int(self.headers.get("Content-Length", 0))).decode(errors="replace")
        say = SITES.get(site)
        status, text = say("/" + path, self.headers, body) if say else (404, "")
        with self.server.writing:
            entry = {"time": time.time(), "site": site, "path": "/" + path, "body": body, "status": status}
            self.server.asked.write(json.dumps({**entry, "agent": self.headers.get("User-Agent")}) + "\n")
            self.server.asked.flush()
        raw = text.encode()
        self.send_response(status)
        self.send_header("Content-Length", str(len(raw)))
        self.end_headers()
        self.wfile.write(raw)

    do_GET = do_POST = answer

    def log_message(self, *_):
        pass


def main():
    with tempfile.NamedTemporaryFile("w", suffix=".jsonl") as asked:
        server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Answers)
        server.asked, server.writing = asked, threading.Lock()
        threading.Thread(target=server.serve_forever, daemon=True).start()
        around = {"OX62_ONLINE_TEST_PORT": str(server.server_port), "OX62_ASKED": asked.name}
        sys.exit(subprocess.call(sys.argv[1:], env={**os.environ, **around}))


if __name__ == "__main__":
    main()
