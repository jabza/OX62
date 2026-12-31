#!/bin/sh
# Starts a small system of its own with the units as the radio has them, and lets terminal_test try there what the user
# ox62 can reach, and what is left running afterwards:
# units_test.sh TEST SHELL
# It needs root and systemd-nspawn, and is skipped without. Of this computer it uses only /usr, and changes nothing.
set -eu
[ "$(id -u)" = 0 ] && command -v systemd-nspawn > /dev/null || exit 77
if [ -z "${OX62_INSIDE:-}" ]; then
	export OX62_INSIDE=1
	exec unshare --mount "$0" "$@"
fi
units=$(dirname "$(realpath "$0")")
dir=/mnt
mount -t tmpfs -o mode=755 tmpfs "$dir"
mkdir "$dir/ox62" "$dir/system" "$dir/out"
cp "$1" "$dir/ox62/test"
cp "$2" "$dir/ox62/terminal-shell"
chmod 755 "$dir/ox62/"*
cp "$units/profile.sh" "$dir/ox62/profile"
echo 'unset PROMPT_COMMAND HISTFILE' >> "$dir/ox62/profile"
printf 'root:x:0:0::/:/bin/sh\nox62-display:x:903:900::/:/bin/sh\nox62:x:1000:100::/data/home/ox62:/bin/bash\n' > "$dir/passwd"
printf 'root:x:0:\nox62:x:900:\nusers:x:100:\nsystemd-journal:x:190:ox62\n' > "$dir/group"
cp "$units/terminal.socket" "$units/terminal.slice" "$dir/system"
# /usr is this computer's own, so the program is somewhere else here.
sed 's|/usr/lib/ox62/|/ox62/|' "$units/terminal@.service" > "$dir/system/terminal@.service"
cat > "$dir/system/folders.service" <<'END'
[Unit]
Before=terminal.socket
[Service]
Type=oneshot
RemainAfterExit=yes
# As on the radio: anybody may look into /run/ox62, and nothing in /var can be run.
ExecStart=/bin/sh -ec 'install -d -m 1775 -g 900 /run/ox62; install -d -m 700 -o 1000 -g 100 /var/lib/home/ox62; \
	install -m 644 /ox62/profile /var/lib/home/ox62/.bash_profile; ln -s var/lib /data; \
	mount --bind /var /var; mount -o remount,bind,nosuid,nodev,noexec /var'
END
# The test in Display's place, held down as Display is: it has to get through to the command line from there, and see
# what runs in it.
cp "$units/../display/ox62-display.service" "$dir/system"
cp -r "$units/../../os/board/x6200/overlay/usr/lib/systemd/system/ox62-"*service.d "$dir/system"
mkdir -p "$dir/system/ox62-display.service.d"
cat > "$dir/system/ox62-display.service.d/zz-test.conf" <<'END'
[Unit]
Requires=folders.service terminal.socket
After=folders.service terminal.socket
[Service]
Type=simple
WatchdogSec=0
Restart=no
RuntimeMaxSec=60
SupplementaryGroups=
ReadWritePaths=
Environment=ASAN_OPTIONS=detect_leaks=0
ExecStart=
ExecStart=/ox62/test
StandardOutput=file:/out/display
StandardError=inherit
END
# When Display has stopped, nothing of the user's may be left. The last thing the test does is to start a shell that
# doesn't listen to the hang-up.
cat > "$dir/system/after.service" <<'END'
[Unit]
Requires=ox62-display.service
After=ox62-display.service
SuccessAction=exit
FailureAction=exit
[Service]
ExecStart=/bin/sh -c 'while systemctl -q is-active ox62-display; do sleep 0.2; done; systemctl -q is-failed ox62-display && exit 1; \
	sleep 4; pgrep -u 1000 -a && exit 1; echo nothing left'
StandardOutput=file:/out/after
StandardError=inherit
END
systemd-nspawn --quiet --hostname=x6200 --register=no --keep-unit --directory=/ --volatile=yes --private-network --console=pipe \
	--bind-ro="$dir/ox62:/ox62" --bind-ro="$dir/system:/etc/systemd/system" --bind="$dir/out:/out" \
	--bind-ro="$dir/passwd:/etc/passwd" --bind-ro="$dir/group:/etc/group" \
	--boot -- --unit=after.service --log-target=console --log-level=warning --show-status=no > "$dir/log" 2>&1 < /dev/null || true
cat "$dir/out/"* 2> /dev/null || true
grep -q '^nothing left$' "$dir/out/after" 2> /dev/null || { cat "$dir/log" && exit 1; }
