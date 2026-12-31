#!/usr/bin/env python3
"""Works out the table FORECAST in draw_bands.py: which ham band brings stations from 300, 1500 and 5000 km, by hour.

It runs ITURHFProp, the ITU's own program for Recommendation P.533 (github.com/ITU-R-Study-Group-3/ITU-R-HF), for London,
New York, Tokyo and Sydney, in January and July, with Sydney's seasons turned round. The senders have 100 W and simple
antennas, in four directions. The middle of all the answers counts: 10 dB over the noise in 2.5 kHz is enough for a voice,
-12 dB for Morse and digital signals.

  python3 tools/guide/forecast_bands.py /path/to/ITURHFProp /path/to/P533/Data/
"""
import math
import os
import statistics
import subprocess
import sys
import tempfile

BANDS = {"160m": 2.0, "80m": 3.6, "60m": 5.36, "40m": 7.1, "30m": 10.12, "20m": 14.1, "17m": 18.1, "15m": 21.1, "12m": 24.93}
PLACES = {"London": (51.5, 0, 0), "New York": (40.7, -74, -5), "Tokyo": (35.7, 139.7, 9), "Sydney": (-33.9, 151.2, 10)}
FAR = (5000, 1500, 300)
VOICE, DIGITAL = 10, -12


def away(lat, lon, bearing, km):
    lat, lon, bearing, d = math.radians(lat), math.radians(lon), math.radians(bearing), km / 6371
    a = math.asin(math.sin(lat) * math.cos(d) + math.cos(lat) * math.sin(d) * math.cos(bearing))
    b = lon + math.atan2(math.sin(bearing) * math.sin(d) * math.cos(lat), math.cos(d) - math.sin(lat) * math.sin(a))
    return math.degrees(a), (math.degrees(b) + 540) % 360 - 180


def ask(program, data, folder, place, km, bearing, month, spots):
    """The signal over the noise in dB: {(MHz, local hour): dB}"""
    lat, lon, zone = PLACES[place]
    from_lat, from_lon = away(lat, lon, bearing, km)
    lines = f"""PathName "x"
PathTXName "a"
Path.L_tx.lat {from_lat}
Path.L_tx.lng {from_lon}
TXAntFilePath "ISOTROPIC"
TXGOS 0.0
PathRXName "b"
Path.L_rx.lat {lat}
Path.L_rx.lng {lon}
RXAntFilePath "ISOTROPIC"
RXGOS 0.0
AntennaOrientation "TX2RX"
TXBearing 0.0
RXBearing 0.0
Path.year 2026
Path.month {month}
Path.hour {",".join(str(h) for h in range(1, 25))}
Path.SSN {spots}
Path.frequency {",".join(str(f) for f in BANDS.values())}
Path.txpower -10.00
Path.BW 2500.0
Path.SNRr {VOICE}
Path.Relr 50
Path.ManMadeNoise "RURAL"
Path.Modulation "ANALOG"
Path.SorL "SHORTPATH"
RptFilePath "{folder}/"
RptFileFormat "RPT_E | RPT_SNR | RPT_BCR | RPT_OPMUF"
""" + "".join(f"{c}.lat {lat}\n{c}.lng {lon}\n" for c in ("LL", "LR", "UL", "UR")) + f'DataFilePath "{data}"\n'
    into, out = os.path.join(folder, "in"), os.path.join(folder, "out")
    with open(into, "w") as f:
        f.write(lines)
    subprocess.run([program, into, out], capture_output=True, timeout=300,
                   env=dict(os.environ, LD_LIBRARY_PATH=os.path.dirname(program)))
    found = {}
    for line in open(out):
        x = line.strip().split(",")
        if len(x) == 7 and x[0].strip().isdigit():
            found[round(float(x[2]), 2), (int(x[1]) + zone) % 24] = float(x[5])
    return found


def main(program, data):
    program, data = os.path.abspath(program), os.path.join(os.path.abspath(data), "")
    with tempfile.TemporaryDirectory() as folder:
        for spots, summer in ((60, False), (60, True), (10, False), (150, False)):
            all_of = {}
            for km in FAR:
                for place in PLACES:
                    month = 7 if summer != (place == "Sydney") else 1
                    for bearing in (90,) if km < 1000 else (0, 90, 180, 270):
                        for (mhz, hour), db in ask(program, data, folder, place, km, bearing, month, spots).items():
                            all_of.setdefault((mhz, km, hour), []).append(db)
            print(f"{spots} sunspots, {'summer' if summer else 'winter'}")
            for band, mhz in BANDS.items():
                rows = []
                for km in FAR:
                    middle = [statistics.median(all_of.get((mhz, km, hour), [-99])) for hour in range(24)]
                    rows.append("".join("#" if m >= VOICE else "+" if m >= DIGITAL else "." for m in middle))
                print(f"  {band:5}", rows)


if __name__ == "__main__":
    main(*sys.argv[1:3])
