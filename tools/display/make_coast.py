#!/usr/bin/env python3
"""Makes src/display/coast_near.cpp, the coasts for a map that is zoomed in: make_coast.py ne_50m_land.geojson

The file is Natural Earth's land at 1:50 million, which is in the public domain:
https://github.com/nvkelso/natural-earth-vector, geojson/ne_50m_land.geojson
Read it with python3 -I, as it comes from outside.
"""

import json
import pathlib
import sys

FINEST = 0.05  # degrees, about 5 km: less than one dot at the closest zoom
target = pathlib.Path(__file__).resolve().parents[2] / "src/display/coast_near.cpp"


def thinned(points):
    """Without the points that are closer than FINEST to the line between those that stay (Douglas and Peucker)."""
    keep, todo = {0, len(points) - 1}, [(0, len(points) - 1)]
    while todo:
        a, b = todo.pop()
        (ax, ay), (bx, by) = points[a], points[b]
        dx, dy = bx - ax, by - ay
        length = dx * dx + dy * dy
        worst, at = FINEST * FINEST, None
        for i in range(a + 1, b):
            x, y = points[i][0] - ax, points[i][1] - ay
            along = min(max((x * dx + y * dy) / length, 0), 1) if length else 0
            off = (x - along * dx) ** 2 + (y - along * dy) ** 2
            if off > worst:
                worst, at = off, i
        if at:
            keep.add(at)
            todo += [(a, at), (at, b)]
    return [points[i] for i in sorted(keep)]


def main():
    rings = []
    for feature in json.load(open(sys.argv[1]))["features"]:
        shape = feature["geometry"]
        for polygon in [shape["coordinates"]] if shape["type"] == "Polygon" else shape["coordinates"]:
            for ring in polygon:
                points = [(round(lon * 100), round(lat * 100)) for lon, lat in thinned([tuple(p[:2]) for p in ring])]
                if len(set(points)) > 2:
                    rings.append(points[:-1])  # the first one comes again at the end
    points, starts = [], [0]
    for ring in rings:
        points += ring
        starts.append(len(points))
    assert starts[-1] < 65536

    def lines(words):
        out = "   "
        for word in words:
            if len(out) + len(word) > 108:
                yield out + "\n"
                out = "   "
            out += " " + word
        yield out + "\n"

    with open(target, "w") as file:
        file.write("// The coasts of the world, for a map that is zoomed in. Made by tools/display/make_coast.py from\n"
                   "// Natural Earth's land at 1:50 million (public domain).\n// clang-format off\n"
                   '#include "coast.hpp"\n\nnamespace ox {\nconst int16_t coast_near[][2] = {\n')
        file.writelines(lines(f"{{{lon},{lat}}}," for lon, lat in points))
        file.write("};\nconst uint16_t coast_near_rings[] = {\n")
        file.writelines(lines(f"{start}," for start in starts))
        file.write("};\nconst int coast_near_ring_count = " + str(len(rings)) + ";\n}  // namespace ox\n")
    print(len(rings), "outlines,", len(points), "points,", round((len(points) * 4 + len(starts) * 2) / 1000), "kB")


if __name__ == "__main__":
    main()
