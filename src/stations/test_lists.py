"""Makes the lists the tests use: a small world with invented stations, put through the real make_stations.py.

    python3 -I test_lists.py OUTPUT
    python3 -I test_lists.py --without-priyom       # tests that they are also made without data/stations/priyom
"""

import os
import shutil
import sqlite3
import subprocess
import sys
import tempfile

# In the form of the EiBi list: kHz;UTC;days;country;station;language;target;remarks;P;from;to
TIMETABLE = """
3413;0000-2400;;IRL;Shannon Volmet;E;Eu;s;1;;
5505;0000-2400;;IRL;Shannon Volmet;E;Eu;s;1;;
8957;0000-2400;;IRL;Shannon Volmet;E;Eu;s;1;;
4625;0000-2400;;RUS;The Buzzer;;RUS;B2;1;;
5000;0000-2400;;USA;WWV Fort Collins CO;-TS;NAm;;1;;
5000;0000-2400;;KOR;HLA Taedok;-TS;KOR;t;1;;
6070;2300-0100;Mo;D;Radio Charlie;D;Eu;;1;;
6175;0000-2400;;F;Radio Delta DIGITAL;F;Eu;;1;;
6200;1000-1100;;G;Radio Foxtrot;E;Eu;;1;2412;2612
7350;1040-1100;;ROU;Radio Bravo;RO;WEu;;1;;
9500;1000-1100;;ROU;Radio Alfa;E;FE;;1;;
9500;1100-1200;;ROU;Radio Alfa;E;FE;;1;;
11900;1000-1100;Mo-Fr;ROU;Radio Alfa;E;WEu;;1;;
11900;1000-1100;Mo-Fr;ROU;Radio Alfa;S;WEu;;1;;
11900;1000-1100;Sa,Su;ROU;Radio Alfa;D;WEu;;1;;
11900;1800-1900;;ROU;Radio Alfa;E;WEu;;1;;
9600;0000-2400;irr;USA;Radio Hotel;E;NAm;;1;;
9700;0900-1200;;AUS;Radio India;E;Oc;/NZL;1;;
9700;0900-1200;;B;Rádio Golfe;P;Eu;;1;;
1071;0000-2400;;IND;Radio Juliett;HI;SAs;;1;;
7300;1000-1100;1.Sa;F;Twice At Once;F;Eu;;1;;
7300;1000-1100;Su;F;Twice At Once;F;Eu;;1;;
7310;1000-1100;1Jan;F;Now And Then;F;Eu;;1;;
7310;1000-1100;31Dec;F;Now And Then DRM;F;Eu;;1;;
7320;0000-2400;Mo-Fr;F;All Week Long;F;Eu;;1;;
6300;0000-2400;;USA;All Day Long;S;Eu;;1;;
6300;1000-1030;;USA;Morning Guest;S;Eu;;1;;
2965;0000-2400;;IND;Kilo Volmet x05,x35;E;SAs;;91;;
2965;1300-0240;;IND;Lima Volmet x15,x45;E;SAs;;91;;
""".strip().split("\n")

# Enough to pass for a whole list: ten times a day each, at night
FILLERS = ["%d;0%d%d0-0%d%d5;;AUS;Filler %03d;E;Oc;;1;;" % (17500 + n, 2 + t // 6, t % 6, 2 + t // 6, t % 6, n)
           for n in range(100) for t in range(10)]

CALLSIGNS = """
United States:            05:  08:  NA:   37.60:    91.87:     5.0:  K:
    AA,K,N,W,=F0TEST;
France:                   14:  27:  EU:   46.00:    -2.00:    -1.0:  F:
    F,TM,=3D22;
England:                  14:  27:  EU:   52.77:     1.47:     0.0:  G:
    G,M,=N0CALL/LH;
Germany:                  14:  28:  EU:   51.00:   -10.00:    -1.0:  DL:
    DA,DL;
Sov Mil Order of Malta:   15:  28:  EU:   41.90:   -12.43:    -1.0:  1A:
    1A;
Italy:                    15:  28:  EU:   42.82:   -12.58:    -1.0:  I:
    I;
Sicily:                   15:  28:  EU:   37.50:   -14.00:    -1.0:  *IT9:
    IT9;
"""

LOCAL = """
# kHz;latitude;longitude;kW;height in m;name;aerial
93500;40.7;-74.0;5;200;WAAA New York
93500;40.7;-75.6;5;200;WBBB Allentown
1010;40.7;-74.1;50;;WDAY Newark;D
1010;40.8;-73.9;10;;WNIT Bronx
"""

COUNTRIES = {"GB": "United Kingdom", "US": "United States", "DE": "Germany", "FR": "France", "RO": "Romania", "RU": "Russia",
             "IE": "Ireland", "NZ": "New Zealand", "KR": "South Korea", "BR": "Brazil", "IN": "India", "AU": "Australia",
             "IT": "Italy", "FJ": "Fiji", "NL": "The Netherlands", "CA": "Canada", "JP": "Japan"}

# name, other names, latitude, longitude, country, area, people, zone, capital
TOWNS = [
    ("London", "Londres,Londen", 51.51, -0.13, "GB", "ENG", 8961989, "Europe/London", True),
    ("Londonderry", "", 54.99, -7.31, "GB", "NIR", 85016, "Europe/London", False),
    ("Dartford", "", 51.45, 0.21, "GB", "ENG", 51240, "Europe/London", False),
    ("London", "", 42.98, -81.23, "CA", "08", 422324, "America/Toronto", False),
    ("Köln", "Cologne,Keulen", 50.93, 6.95, "DE", "07", 1024621, "Europe/Berlin", False),
    ("Aachen", "", 50.77, 6.08, "DE", "07", 265208, "Europe/Berlin", False),
    ("Maastricht", "", 50.85, 5.69, "NL", "05", 122378, "Europe/Amsterdam", False),
    ("Berlin", "", 52.52, 13.41, "DE", "16", 3426354, "Europe/Berlin", True),
    ("Paris", "", 48.85, 2.35, "FR", "11", 2138551, "Europe/Paris", True),
    ("Bucharest", "", 44.43, 26.11, "RO", "10", 1877155, "Europe/Bucharest", True),
    ("Moscow", "", 55.75, 37.62, "RU", "48", 10381222, "Europe/Moscow", True),
    ("Dublin", "", 53.33, -6.25, "IE", "L", 1024027, "Europe/Dublin", True),
    ("Somosomo", "", -16.77, -179.97, "FJ", "03", 1000, "Pacific/Fiji", False),
    ("Suva", "", -18.14, 178.44, "FJ", "01", 77366, "Pacific/Fiji", True),
    ("Wellington", "", -41.29, 174.78, "NZ", "G2", 381900, "Pacific/Auckland", True),
    ("Seoul", "", 37.57, 126.98, "KR", "11", 10349312, "Asia/Seoul", True),
    ("Brasília", "", -15.78, -47.93, "BR", "07", 2207718, "America/Sao_Paulo", True),
    ("New Delhi", "", 28.64, 77.22, "IN", "07", 317797, "Asia/Kolkata", True),
    ("Canberra", "", -35.28, 149.13, "AU", "01", 367752, "Australia/Sydney", True),
    ("Rome", "", 41.89, 12.51, "IT", "07", 2318895, "Europe/Rome", True),
    ("Tokyo", "", 35.69, 139.69, "JP", "40", 8336599, "Asia/Tokyo", True),
    ("Washington", "", 38.9, -77.04, "US", "DC", 601723, "America/New_York", True),
    ("New York City", "", 40.71, -74.01, "US", "NY", 8804190, "America/New_York", False),
]


def write(folder, name, text):
    with open(os.path.join(folder, name), "w", encoding="utf-8") as f:
        f.write(text)
    os.utime(os.path.join(folder, name), (1798675200, 1798675200))      # made on 31 December 2026


def make(output, root):
    inputs = os.path.join(output, "inputs")
    os.makedirs(inputs, exist_ok=True)
    head = "kHz:75;Time(UTC):93;Days:59;ITU:49;Station:201;Lng:49;Target:62;Remarks:135;P:35;Start:60;Stop:60;"
    with open(os.path.join(inputs, "sked-b26.csv"), "w", encoding="latin-1") as f:
        f.write("\n".join([head, *TIMETABLE, *FILLERS]) + "\n")
    os.utime(f.name, (1798675200, 1798675200))
    write(inputs, "cty.dat", CALLSIGNS.lstrip())
    write(inputs, "local_us.csv", LOCAL.lstrip())
    write(inputs, "countryInfo.txt", "".join("%s\t\t\t\t%s\n" % c for c in COUNTRIES.items()))
    write(inputs, "admin1CodesASCII.txt", "GB.ENG\tEngland\nGB.NIR\tNorthern Ireland\nCA.08\tOntario\nUS.NY\tNew York\n")
    write(inputs, "cities500.txt", "".join(
        "\t".join([str(n), name, name, other, str(lat), str(lon), "P", "PPLC" if capital else "PPL", cc, "", area, "", "", "",
                   str(people), "", "", zone, ""]) + "\n"
        for n, (name, other, lat, lon, cc, area, people, zone, capital) in enumerate(TOWNS)))
    subprocess.run([sys.executable, "-I", os.path.join(root, "tools/stations/make_stations.py"), inputs, output], check=True)


def special(folder):
    """The special stations' names, by kind"""
    db = sqlite3.connect(os.path.join(folder, "stations.db"))
    kinds = {}
    for kind, name in db.execute("SELECT kind, name FROM special"):
        kinds.setdefault(kind, set()).add(name)
    db.close()
    return kinds


def without_priyom(root):
    """Whoever sells OX62 leaves that folder out, and all else has to stay."""
    with tempfile.TemporaryDirectory() as folder:
        for part in ("tools/stations", "data/stations"):
            shutil.copytree(os.path.join(root, part), os.path.join(folder, part))
        make(os.path.join(folder, "with"), folder)
        shutil.rmtree(os.path.join(folder, "data/stations/priyom"))
        make(os.path.join(folder, "without"), folder)
        all_of_them, rest = special(os.path.join(folder, "with")), special(os.path.join(folder, "without"))
    assert len(all_of_them.pop("numbers")) >= 8
    assert "numbers" not in rest, rest["numbers"]
    all_of_them["military"] -= {"UM04 Bulgarian Morse", "FGKT patriotic songs"}
    assert rest == all_of_them, (rest, all_of_them)


ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../..")
if sys.argv[1] == "--without-priyom":
    without_priyom(ROOT)
else:
    make(sys.argv[1], ROOT)
