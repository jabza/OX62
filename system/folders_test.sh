#!/bin/sh
# Makes the radio's users and folders in an empty place, twice as at a second start, and lets each service try the ones
# that its unit asks for: folders_test.sh SOURCE_FOLDER
# As in policy_test.sh, this changes nothing on this computer.
set -eu
if [ -z "${OX62_INSIDE:-}" ]; then
	export OX62_INSIDE=1
	[ "$(id -u)" = 0 ] && exec unshare --mount "$0" "$@"
	exec unshare --mount --map-root-user --map-auto "$0" "$@"
fi
source=$1
dir=$(mktemp -d)
trap 'umount "$dir"; rmdir "$dir"' EXIT
mount -t tmpfs -o mode=755 tmpfs "$dir"
mkdir -p "$dir/etc" "$dir/var/lib" "$dir/run"
printf 'root:x:0:0::/:/bin/sh\npipewire:x:800:800::/:/bin/sh\n' > "$dir/etc/passwd"
printf 'root:x:0:\npipewire:x:800:\n' > "$dir/etc/group"
systemd-sysusers --root="$dir" "$source/system/ox62.sysusers"

wrong=0
for start in first second; do
	said=$(systemd-tmpfiles --root="$dir" --create "$source/system/ox62.tmpfiles" 2>&1) || wrong=1
	[ -z "$said" ] || { echo "At the $start start: $said" && wrong=1; }
done

can() { # USER TEST FOLDER
	setpriv --reuid="$(sed -n "s/^$1:x:\([0-9]*\):.*/\1/p" "$dir/etc/passwd")" --regid=900 --clear-groups test "$2" "$dir$3"
}
tried=0
for unit in "$source"/src/*/*.service; do
	user=$(sed -n 's/^User=//p' "$unit")
	for folder in $(sed -n 's/^ReadWritePaths=//p' "$unit"); do
		folder=$(echo "$folder" | sed 's|^/data|/var/lib|')
		case $folder in /var/lib/ox62* | /run/ox62*) ;; *) continue ;; esac
		tried=$((tried + 1))
		can "${user:-root}" -w "$folder" || { echo "$(basename "$unit") can't write in $folder" && wrong=1; }
	done
done
[ "$tried" -gt 4 ] || { echo "Only $tried folders were found in the units" && wrong=1; }

# What nobody else may look at, MCP least of all.
can ox62-settings -w /run/ox62/settings || { echo "Settings can't write in its own folder" && wrong=1; }
for folder in /run/ox62/settings /var/lib/ox62/backup /var/lib/ox62/system /var/lib/system-copies /var/lib/NetworkManager/system-connections; do
	for user in ox62-mcp ox62-web ox62-radio; do
		if can $user -r "$folder" || can $user -w "$folder"; then echo "$user gets into $folder" && wrong=1; fi
	done
done
if can ox62-mcp -w /var/lib/ox62; then echo "ox62-mcp can write in /var/lib/ox62" && wrong=1; fi
exit $wrong
