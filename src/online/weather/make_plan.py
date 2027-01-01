#!/usr/bin/env python3
# Writes plan.inc: make_plan.py plan.json > plan.inc
#
# plan.json is tools/wefax_plan/plan.json of OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1
# or later: which weather charts are sent when, as F4OLI (OlivLoze) heard them in November 2026. Only the names are
# made here, as a person reads them.
import json
import re
import sys

KINDS = {"Forecast 36-48 h": "Forecast 36 to 48 h", "Forecast 3-5 days": "Forecast 3 to 5 days"}
WHAT = [("surface-analysis-Atlantic", "Surface analysis of the Atlantic"), ("surface-analysis", "Surface analysis"),
        ("surface-forecast", "Surface forecast"), ("pressure-forecast", "Pressure forecast"),
        ("850hPa-forecast", "Forecast at 1.5 km up"), ("rain-visibility", "Rain and visibility"),
        ("sea-swell", "Sea and swell"), ("waves", "Waves"), ("surface-wind", "Wind"),
        ("upper-sigwx", "Significant weather"), ("ice-Baltic", "Ice in the Baltic Sea"),
        ("ice-Arctic", "Ice in the Arctic"), ("ice-NW-Atlantic", "Ice in the north-west Atlantic")]


def title(product):
    """NW-surface-forecast-24h-18Z: Surface forecast, 24 h from 18 UTC"""
    words = next(words for start, words in WHAT if product.split("-", 1)[1].startswith(start))
    hours = re.search(r"-(\d+(?:-\d+)?)h\b", product)
    run = re.search(r"-(\d\d)Z$", product)
    if hours:
        return f"{words}, {hours[1].replace('-', ' to ')} h from {run[1]} UTC"
    return words + (f" for {run[1]} UTC" if run else "")


def main():
    plan = json.load(open(sys.argv[1]))
    kinds = [(KINDS.get(k["name"], k["name"]), k["match"]) for k in plan["bulletin"]]
    print("// Made by make_plan.py. Don't edit.")
    print("constexpr const char* plan_kinds[] = {")
    for name, _ in kinds:
        print(f'    "{name}",')
    print("};\nconstexpr Slot plan_slots[] = {")
    for s in sorted(plan["slots"], key=lambda s: s["t"]):
        hours, minutes = map(int, s["t"].split(":"))
        kind = next((n for n, (_, starts) in enumerate(kinds) if s["prod"].startswith(tuple(starts))), -1)
        assert not s["fill"]
        print(f'    {{{hours * 60 + minutes}, {s["dur"]}, {s["hz"]}, "{s["st"]}", {kind}, "{title(s["prod"])}"}},')
    print("};")


main()
