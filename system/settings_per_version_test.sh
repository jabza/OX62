#!/bin/sh
# Lets one copy of the system start after the other, and looks at what became of the settings:
# settings_per_version_test.sh SOURCE_FOLDER
# As in folders_test.sh, this changes nothing on this computer.
set -eu
if [ -z "${OX62_INSIDE:-}" ]; then
	export OX62_INSIDE=1
	[ "$(id -u)" = 0 ] && exec unshare --mount "$0" "$@"
	exec unshare --mount --map-root-user --map-auto "$0" "$@"
fi
script=$1/os/board/x6200/overlay/usr/lib/ox62/settings-per-version
dir=$(mktemp -d)
trap 'umount /var/lib; umount "$dir"; rmdir "$dir"' EXIT
mount -t tmpfs -o mode=755 tmpfs "$dir"
mkdir -p "$dir/lib/ox62" "$dir/lib/system-copies" "$dir/bin"
mount --bind "$dir/lib" /var/lib
db=/var/lib/ox62/settings.db

# The user isn't on this computer, and which copy starts is said by the kernel's own line.
sed "s|/proc/cmdline|$dir/cmdline|; s|chown ox62-settings:ox62|true|" "$script" > "$dir/script"
start() { # COPY
	echo "quiet rauc.slot=$1 rw" > "$dir/cmdline"
	sh "$dir/script"
}
set_to() { # NAME VALUE
	sqlite3 $db "CREATE TABLE IF NOT EXISTS settings(name TEXT PRIMARY KEY, value TEXT NOT NULL) WITHOUT ROWID;
		INSERT OR REPLACE INTO settings VALUES('$1','$2')"
}
wrong=0
is() { # NAME VALUE WHEN
	now=$(sqlite3 $db "SELECT value FROM settings WHERE name='$1'")
	[ "$now" = "$2" ] || { echo "$3: $1 is '$now' and not '$2'" && wrong=1; }
}

set_to radio.volume 11
set_to transmit.rx_only false
start A
start B
is radio.volume 11 "A new version goes on with today's settings"
is transmit.rx_only false "A new version goes on with today's settings"

set_to radio.volume 22
set_to transmit.rx_only true
start A
is radio.volume 11 "Back to the older version"
is transmit.rx_only "" "RX only was on, and without a row it is on"

# Never changed since a reset: there's no row then, and it's on.
sqlite3 $db "DELETE FROM settings WHERE name='transmit.rx_only'"
start B
is radio.volume 22 "Forward again"
is transmit.rx_only "" "RX only was on"

# It was off, so the older version keeps what it had.
set_to transmit.rx_only false
start A
start B
is transmit.rx_only "" "The older version had it on"
set_to transmit.rx_only false
start A
set_to transmit.rx_only false
start B
is transmit.rx_only false "It was off in both"
exit $wrong
