#!/bin/sh
# Whatever hangs, the radio is off within 20 seconds. The services stop one after another, so none of them may take
# long: the longest row is System, Display, Sound, Radio, Settings.
# And every one of them says who goes first when memory runs out.
# Usage: units_test.sh SRC
set -eu
bad=0 units=0
for unit in "$1"/*/ox62-*.service; do
    units=$((units + 1))
    seconds=$(sed -n 's/^TimeoutStopSec=\([0-9]*\)$/\1/p' "$unit")
    most=3
    [ "${unit##*/}" = ox62-system.service ] && most=5
    if [ -z "$seconds" ] || [ "$seconds" -gt "$most" ]; then
        echo "${unit##*/}: TimeoutStopSec=${seconds:-(not set)}, and it may take $most seconds at most"
        bad=1
    fi
    score=$(sed -n 's/^OOMScoreAdjust=\(-\{0,1\}[0-9]*\)$/\1/p' "$unit")
    if [ -z "$score" ]; then
        echo "${unit##*/}: no OOMScoreAdjust"
        bad=1
    elif [ "${unit##*/}" != ox62-radio.service ] && [ "$score" -le -900 ]; then
        echo "${unit##*/}: OOMScoreAdjust=$score, and nothing stays longer than Radio"
        bad=1
    fi
done
[ "$units" -ge 6 ] || { echo "Only $units units found in $1"; bad=1; }
exit $bad
