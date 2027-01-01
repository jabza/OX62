#!/bin/bash
# What can put a signal on the air is in one file, and only Start leads there: borders_test.sh SOURCE_FOLDER
set -u
wrong=0

# Prints the lines that are where they must not be.
look() { # SOURCE_FOLDER
    cd "$1/src/antenna" || exit 1
    # Only Carrier asks Radio for anything but to look.
    grep -nE '\.(send|listen|change)\( *"|"Radio", *Door::|\{"(why|sound)", "' --include=*.cpp --include=*.hpp -r . |
        grep -vE '^\./(carrier\.cpp|tests/)|(service_|settings_)\.(send|listen|change)\('
    # Carrier is moved only by Sweeping, and Sweeping begins only in Antenna's start().
    grep -nE 'carrier_\.(begin|go)\(' --include=*.cpp --include=*.hpp -r . | grep -vE '^\./sweeping\.cpp'
    grep -nE 'sweeping_\.start\(|[^_.]start\(a, c\)' --include=*.cpp -r . | sed -n '3,$p'
    # No door for receiving, as MCP gets through that one.
    grep -nE 'service_\.listen\(' --include=*.cpp -r .
}

found=$(look "$1")
[ -z "$found" ] || { echo "This belongs somewhere else:" && echo "$found" && wrong=1; }

# The same with one of each planted, so that a pattern that finds nothing any more is noticed.
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
mkdir -p "$dir/src/antenna"
cat >"$dir/src/antenna/a.cpp" <<'END'
    radio_.send("start", how);
    radio_.listen("borrow", how);
    Client(bus, "Radio").call("Radio", Door::send);
    carrier_.go(hz, true);
    service_.listen("start", [] {});
    sweeping_.start(plan(), whom);
    sweeping_.start(plan(), whom);
    sweeping_.start(plan(), whom);
    settings_.change("keep", all);
    service_.send("stop", [] {});
END
planted=$(look "$dir")
[ "$(echo "$planted" | wc -l)" = 6 ] || { echo "Of the 6 that were planted this was found:" && echo "$planted" && wrong=1; }
exit $wrong
