#!/bin/sh
# Runs a test with a D-Bus of its own: with-bus.sh PROGRAM [ARGUMENTS]
set -eu
dir=$(mktemp -d)
trap 'kill "$bus" 2>/dev/null; rm -rf "$dir"' EXIT
dbus-daemon --session --nofork --address="unix:path=$dir/bus" &
bus=$!
until [ -S "$dir/bus" ]; do kill -0 "$bus"; sleep 0.02; done
OX62_BUS="unix:path=$dir/bus" OX62_ROOT="$dir/root" "$@"
