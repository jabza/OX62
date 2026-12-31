#!/usr/bin/env python3
"""make_stations.py on a made-up timetable: what the tests of the Stations service can't see, as their list is a winter
one.

    python3 -I -B tools/stations/make_stations_test.py [-v]
"""
import os
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True
import make_stations  # noqa: E402


class Schedule(unittest.TestCase):
    def starts(self, season, *stations):
        """When they start, by name"""
        fillers = ["%d;0200-0300;;AUS;Filler;E;Oc;;1;;" % (17000 + n) for n in range(1000)]
        with tempfile.TemporaryDirectory() as folder:
            path, special = os.path.join(folder, "sked-%s.csv" % season), os.path.join(folder, "special.csv")
            open(special, "w").close()
            with open(path, "w", encoding="latin-1") as f:
                f.write("\n".join([*stations, *fillers]) + "\n")
            return [(l.name, l.start, l.stop) for l in make_stations.schedule(path, special)[0] if l.name != "Filler"]

    def test_british_coastguard(self):
        # 08:10 by the clock in Belfast, and 07:10 in Stornoway, which the list has in UTC already
        belfast = "1883;0810-0825;;G;Belfast Coastguard;E;WEu;ti;1;;"
        self.assertEqual(self.starts("b27", belfast), [("Belfast Coastguard", 490, 505)])
        self.assertEqual(self.starts("a27", belfast), [("Belfast Coastguard", 430, 445)])
        self.assertEqual(self.starts("a27", "1743;0610-0625;;G;Stornoway Coastguard Wx;E;WEu;st;2;;"),
                         [("Stornoway Coastguard Wx", 370, 385)])
        # Should the list have it right one day, it isn't put right twice.
        self.assertEqual(self.starts("a27", belfast.replace("0810-0825", "0710-0725")), [("Belfast Coastguard", 430, 445)])

    def test_number_stations(self):
        """What Priyom's pages say, read on 31 December 2026: S11a's schedule 48 is on Mondays at 09:15 and on Fridays at
        10:40, and HM01 has been off the air since 2024. They have no VC05, and no M12 on Thursday and Saturday."""
        folder = os.path.join(HERE, "..", "..", "data", "stations")
        fillers = ["%d;0200-0300;;AUS;Filler;E;Oc;;1;;" % (17000 + n) for n in range(1000)]
        with tempfile.TemporaryDirectory() as inputs:
            path = os.path.join(inputs, "sked-b26.csv")
            with open(path, "w", encoding="latin-1") as f:
                f.write("\n".join(["6252;0915-0925;Mo,Fr;POL;S11a Cherta;R;;;1;;", *fillers]) + "\n")
            rows, special = make_stations.schedule(path, os.path.join(folder, "priyom", "number_stations.csv"),
                                                   os.path.join(folder, "special_stations.csv"))
        when = {(l.hz, l.start, l.days) for l in rows if l.name.startswith("S11a")}
        monday, friday = 1 << make_stations.DAY_NAMES.index("Mo"), 1 << make_stations.DAY_NAMES.index("Fr")
        self.assertEqual(when, {(6252000, 9 * 60 + 15, monday), (6252000, 10 * 60 + 40, friday),
                                (6480000, 10 * 60 + 40, friday), (6814000, 10 * 60 + 40, friday)})
        words = {s[2]: s[4] for s in special}
        self.assertIn("Off the air", words["HM01 numbers (Cuba)"])
        self.assertTrue(all(not l.sure for l in rows if l.name.startswith("HM01")))
        self.assertFalse([name for name in words if name.startswith(("M12", "VC05"))])
        with open(os.path.join(folder, "special_stations.csv"), encoding="utf-8") as f:
            self.assertNotIn("priyom.org", f.read().lower())


if __name__ == "__main__":
    unittest.main()
