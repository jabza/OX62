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
# Seen by this test alone, and where every user can get to, unlike the folder for temporary files perhaps.
dir=/mnt
mount -t tmpfs -o mode=755 tmpfs "$dir"
mkdir -p "$dir/etc" "$dir/var/lib/home" "$dir/run"
printf 'root:x:0:0::/:/bin/sh\npipewire:x:800:800::/:/bin/sh\n' > "$dir/etc/passwd"
printf 'root:x:0:\nusers:x:100:\npipewire:x:800:\n' > "$dir/etc/group"
# The person at the Terminal, who is no service: os/board/x6200/users.
awk '{ print $1 ":x:" $2 ":" $4 "::" $6 ":" $7 }' "$source/os/board/x6200/users" >> "$dir/etc/passwd"
systemd-sysusers --root="$dir" "$source/system/ox62.sysusers"

wrong=0
for start in first second; do
	said=$(systemd-tmpfiles --root="$dir" --create "$source/system/ox62.tmpfiles" "$source"/os/board/x6200/overlay/usr/lib/tmpfiles.d/*.conf 2>&1) || wrong=1
	[ -z "$said" ] || { echo "At the $start start: $said" && wrong=1; }
done

can() { # USER TEST FOLDER
	numbers=$(sed -n "s/^$1:x:\([0-9]*\):\([0-9]*\):.*/--reuid=\1 --regid=\2/p" "$dir/etc/passwd")
	setpriv $numbers --clear-groups test "$2" "$dir$3"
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
[ "$tried" -gt 6 ] || { echo "Only $tried folders were found in the units" && wrong=1; }

must() { can "$@" || { echo "$1 has to pass test $2 $3" && wrong=1; }; }
never() { if can "$@"; then echo "$1 passes test $2 $3" && wrong=1; fi; }
own=/var/lib/ox62
everyone="ox62 $(sed -n 's/^\(ox62-[a-z]*\):.*/\1/p' "$dir/etc/passwd")"
[ "$(echo "$everyone" | wc -w)" -ge 14 ] || { echo "Only these users: $everyone" && wrong=1; }
for user in $everyone; do
	# What only System, or only the one it belongs to, may look at.
	for folder in $own/system $own/updates $own/firmware /var/lib/system-copies /var/lib/NetworkManager/system-connections; do
		never $user -r $folder
	done
	[ $user = ox62-settings ] || never $user -r $own/backup
	[ $user = ox62-sound ] || never $user -r $own/messages
	[ $user = ox62 ] || never $user -x /var/lib/home/ox62
	# For you to download on the web page. MCP hands what it reads to somebody else's computer.
	[ $user = ox62-web ] || { never $user -r $own/faults && never $user -r $own/backups; }
	[ $user = ox62-settings ] || never $user -w $own
	# Whatever is on the screen, on Logbook's lists and in the Terminal. Written by one alone.
	for one in recordings:sound screenshots:display pictures:digital; do
		must $user -r "$own/${one%:*}"
		[ $user = "ox62-${one#*:}" ] || never $user -w "$own/${one%:*}"
	done
	must $user -r $own/watch
	# What the web page brings is found by name alone.
	[ $user = ox62-web ] || { never $user -r /run/ox62/web && never $user -w /run/ox62/web; }
	for one in settings radio; do
		[ $user = ox62-$one ] || never $user -x /run/ox62/$one
	done
done
must ox62-web -r $own/faults
must ox62-web -r $own/backups
must ox62 -w /var/lib/home/ox62
# The spectrum is there for the ox62 command too.
must ox62 -x /run/ox62
never ox62 -w /run/ox62
exit $wrong
