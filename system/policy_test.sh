#!/bin/sh
# Starts a D-Bus with the radio's real rules and the radio's real users, and lets policy_test try every door as every
# one of them: policy_test.sh PROGRAM SOURCE_FOLDER
# The users only exist inside a namespace of its own, so nothing on this computer changes.
set -eu
if [ -z "${OX62_INSIDE:-}" ]; then
	export OX62_INSIDE=1
	# As an ordinary user this needs a range of numbers in /etc/subuid, which Ubuntu gives everyone.
	[ "$(id -u)" = 0 ] && exec unshare --mount "$0" "$@"
	exec unshare --mount --map-root-user --map-auto "$0" "$@"
fi
program=$1 source=$2
# Seen by this test alone, and where every user can get to, unlike the folder for temporary files perhaps.
dir=/mnt
trap 'kill "$bus" 2>/dev/null || true; wait' EXIT
mount -t tmpfs -o mode=755 tmpfs "$dir"
mkdir -p "$dir/root/etc" "$dir/rules"

printf 'root:x:0:0::/:/bin/sh\nnobody:x:65534:65534::/:/bin/sh\npipewire:x:800:800::/:/bin/sh\n' > "$dir/root/etc/passwd"
printf 'root:x:0:\nusers:x:100:\nsystemd-journal:x:190:\nnogroup:x:65534:\npipewire:x:800:\n' > "$dir/root/etc/group"
# The person at the Terminal, who is no service: os/board/x6200/users.
awk '{ print $1 ":x:" $2 ":" $4 "::" $6 ":" $7 }' "$source/os/board/x6200/users" >> "$dir/root/etc/passwd"
systemd-sysusers --root="$dir/root" "$source/system/ox62.sysusers"
mount --bind "$dir/root/etc/passwd" /etc/passwd
mount --bind "$dir/root/etc/group" /etc/group

# D-Bus's own file for a whole system, with only our rules added to it and another place to listen.
cp "$source/system/org.ox62.conf" "$dir/rules/"
# Other people's programs come with rules of their own. These are the most generous they can be: anyone may ask anything.
for name in org.freedesktop.NetworkManager fi.w1.wpa_supplicant1 org.bluez de.pengutronix.rauc org.freedesktop.systemd1 org.freedesktop.resolve1; do
	echo "<busconfig><policy user='root'><allow own='$name'/></policy>
	<policy context='default'><allow send_destination='$name'/></policy></busconfig>" > "$dir/rules/$name.conf"
done
sed -e "s|<listen>.*</listen>|<listen>unix:path=$dir/bus</listen>|" -e "s|<includedir>system.d</includedir>|<includedir>$dir/rules</includedir>|" \
	-e '/<user>/d; /<fork\/>/d; /<pidfile>/d; /<syslog\/>/d; /<standard_system_servicedirs\/>/d; /<includedir>\/etc/d; /<include /d' \
	/usr/share/dbus-1/system.conf > "$dir/bus.conf"
dbus-daemon --config-file="$dir/bus.conf" --nofork --nopidfile 2>"$dir/log" &
bus=$!
until [ -S "$dir/bus" ]; do kill -0 "$bus"; sleep 0.02; done
OX62_BUS="unix:path=$dir/bus" "$program" "$source/docs/services.md"
