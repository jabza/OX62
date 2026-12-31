#!/bin/sh
# Lets terminal_test open command lines as Display's user, with a shell as the user ox62: terminal_test.sh TEST SHELL
# The users only exist in a namespace of its own, as in system/policy_test.sh. In systemd's place there is the small
# program it has for trying out a socket, which starts SHELL in the same way.
set -eu
if [ -z "${OX62_INSIDE:-}" ]; then
	export OX62_INSIDE=1
	[ "$(id -u)" = 0 ] && exec unshare --mount "$0" "$@"
	exec unshare --mount --map-root-user --map-auto "$0" "$@"
fi
# Only in this namespace, too, and gone with it.
dir=/mnt
mount -t tmpfs -o mode=755 tmpfs "$dir"
trap 'kill "$sockets" 2>/dev/null || true' EXIT
mkdir -p "$dir/run/ox62"
mkdir -m 777 "$dir/real"
ln -s real "$dir/home"
cp "$1" "$dir/test"
cp "$2" "$dir/shell"
chmod 755 "$dir/test" "$dir/shell"
chown 1000:100 "$dir/run/ox62"
# The radio has BusyBox's shell. Of what a computer has, Bash is the nearest: it completes with Tab, too.
printf 'root:x:0:0::/:/bin/sh\nox62-display:x:903:900::/:/bin/sh\nox62:x:1000:100::%s:/bin/bash\n' "$dir/home" > "$dir/passwd"
printf 'root:x:0:\nox62:x:900:\nusers:x:100:\n' > "$dir/group"
sed 's/\\h/x6200/' "$(dirname "$0")/profile.sh" > "$dir/home/.bash_profile"
echo 'unset PROMPT_COMMAND HISTFILE' >> "$dir/home/.bash_profile"
mount --bind "$dir/passwd" /etc/passwd
mount --bind "$dir/group" /etc/group

as() { # USER GROUP COMMAND...
	user=$1 group=$2
	shift 2
	exec setpriv --reuid="$user" --regid="$group" --clear-groups "$@"
}
(cd / && as 1000 100 systemd-socket-activate --accept --inetd -l "$dir/run/ox62/terminal" "$dir/shell" 2> "$dir/log") &
sockets=$!
until [ -S "$dir/run/ox62/terminal" ]; do kill -0 "$sockets"; sleep 0.02; done
chmod 666 "$dir/run/ox62/terminal"
# With the checks for memory mistakes on, what was given back isn't kept for long, as the test measures its memory.
(as 903 900 env OX62_ROOT="$dir" ASAN_OPTIONS=quarantine_size_mb=1 "$dir/test" "$dir/home" "$dir/shell")
