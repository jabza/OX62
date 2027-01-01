#!/bin/sh
# Starts a small system of its own with the units, users and folders as the radio has them, and with limits_test.py in
# place of each service, which tries what it can reach: limits_test.sh SOURCE_FOLDER
# It needs root and systemd-nspawn, and is skipped without. Of this computer it uses only /usr, and changes nothing.
set -eu
[ "$(id -u)" = 0 ] && command -v systemd-nspawn > /dev/null || exit 77
source=$1
# Where it really is: /etc, which often says so, is empty in there.
python=$(realpath /usr/bin/python3)
dir=$(mktemp -d)
trap 'umount "$dir" && rmdir "$dir"' EXIT
mount -t tmpfs -o mode=755 tmpfs "$dir"
mkdir -p "$dir/ox62" "$dir/system" "$dir/out" "$dir/users/etc"
cp "$source/system/limits_test.py" "$source/system/ox62.tmpfiles" "$dir/ox62"

printf 'root:x:0:0::/:/bin/sh\npipewire:x:800:800::/:/bin/sh\n' > "$dir/users/etc/passwd"
printf 'root:x:0:\nusers:x:100:\npipewire:x:800:\nvideo:x:801:\nrender:x:802:\ninput:x:803:\n' > "$dir/users/etc/group"
systemd-sysusers --root="$dir/users" "$source/system/ox62.sysusers" 2> /dev/null

ours=$source/os/board/x6200/overlay/usr/lib/systemd/system
cp "$source"/src/*/ox62-*.service "$ours"/tunnel-*.service "$dir/system"
cp -r "$ours"/ox62-*.service.d "$ours"/tunnel-*.service.d "$dir/system"
# What systemd opens for them, for whom it is on the radio, but held by folders.service. The ports are left out.
sockets=
for unit in "$source"/src/*/ox62-*.socket; do
	grep -q '^ListenStream=/' "$unit" || continue
	name=$(basename "$unit")
	sockets="$sockets $name"
	sed 's/^\(PartOf\|Service\)=.*//; s/^\[Socket\]$/&\nService=folders.service/' "$unit" > "$dir/system/$name"
done
names=
for unit in "$dir"/system/ox62-*.service "$dir"/system/tunnel-*.service; do
	name=$(basename "$unit" .service)
	names="$names $name.service"
	mkdir -p "$unit.d"
	# Only what is about running and stopping is another. "z", so that it's read after the one that all have in common.
	cat > "$unit.d/z.conf" <<-END
	[Unit]
	Requires=folders.service
	After=folders.service
	OnFailure=
	[Service]
	Type=oneshot
	ExecStart=
	ExecStart=$python -I /ox62/limits_test.py $name
	ExecStopPost=
	Restart=no
	WatchdogSec=0
	StandardOutput=file:/out/$name
	StandardError=inherit
	END
	# Neither PipeWire, D-Bus nor the tunnel runs here.
	sed -i -E '/^(Wants|Requires|After|PartOf|Sockets)=/d' "$unit"
done
# The folders, a file in each, somebody who answers at home and on the internet, and the sockets of PipeWire and of the
# one that knows names on the internet.
cat > "$dir/system/folders.service" <<END
[Service]
Type=notify
Sockets=$sockets
ExecStartPre=/bin/ln -sfn var/lib /data
# As in /etc/fstab on the radio.
ExecStartPre=/bin/mount --bind /var /var
ExecStartPre=/bin/mount -o remount,bind,nosuid,nodev,noexec /var
ExecStartPre=/bin/mkdir -p /run/dbus
ExecStartPre=/usr/bin/systemd-tmpfiles --create /ox62/ox62.tmpfiles
ExecStart=$python -I /ox62/limits_test.py
END
# May go nowhere. If it gets somewhere all the same, this computer can't tell addresses apart.
cat > "$dir/system/nowhere.service" <<END
[Unit]
Requires=folders.service
After=folders.service
[Service]
Type=oneshot
IPAddressDeny=any
ExecStart=$python -I /ox62/limits_test.py ox62-system
StandardOutput=file:/out/nowhere
END
names="$names nowhere.service"
cat > "$dir/system/after.service" <<END
[Unit]
Wants=$names
After=$names
SuccessAction=exit
FailureAction=exit
[Service]
Type=oneshot
ExecStart=/bin/true
END
SYSTEMD_NSPAWN_UNIFIED_HIERARCHY=1 systemd-nspawn --quiet --register=no --keep-unit --directory=/ --volatile=yes \
	--private-network --console=pipe --capability=CAP_BPF --system-call-filter=bpf \
	--bind-ro="$dir/ox62:/ox62" --bind-ro="$dir/system:/etc/systemd/system" --bind="$dir/out:/out" \
	--bind-ro="$dir/users/etc/passwd:/etc/passwd" --bind-ro="$dir/users/etc/group:/etc/group" \
	--boot -- --unit=after.service --log-target=console --log-level=warning --show-status=no > "$dir/log" 2>&1 < /dev/null || true

# What each may, and nothing else. Folders are those in /data/ox62, and "run" is /run/ox62. What it can open: "sound" is
# PipeWire, "names" the one that knows names on the internet, and the others are sockets in /run/ox62.
cat > "$dir/right" <<'END'
ox62-antenna   writes -                             also reads pictures recordings screenshots watch                        reaches -        opens -
ox62-digital   writes pictures run                  also reads recordings screenshots watch                                 reaches -        opens sound
ox62-display   writes run screenshots               also reads pictures recordings watch                                    reaches -        opens -
ox62-mcp       writes mcp                           also reads pictures recordings watch                                    reaches -        opens -
ox62-morse     writes -                             also reads pictures recordings screenshots watch                        reaches -        opens sound
ox62-online    writes online run/online             also reads -                                                            reaches internet opens names
ox62-radio     writes run run/radio                 also reads pictures recordings screenshots watch                        reaches -        opens -
ox62-scanner   writes watch                         also reads pictures recordings screenshots                              reaches -        opens -
ox62-settings  writes . backup run run/settings     also reads -                                                            reaches -        opens -
ox62-sound     writes messages recordings run watch also reads pictures screenshots                                         reaches -        opens sound
ox62-stations  writes stations                      also reads -                                                            reaches internet opens names
ox62-system    writes everything                    also reads -                                                            reaches internet opens everything
ox62-usb       writes -                             also reads pictures recordings screenshots watch                        reaches -        opens -
ox62-web       writes run/web web                   also reads backups faults pictures recordings screenshots watch         reaches -        opens sound video
tunnel-edge1   writes -                             also reads -                                                            reaches internet opens names
tunnel-edge2   writes -                             also reads -                                                            reaches internet opens names
tunnel-mcp     writes -                             also reads -                                                            reaches -        opens mcp-away names web-away
tunnel-web     writes -                             also reads -                                                            reaches -        opens mcp-away names web-away
END
places='s/^//'
if grep -q " reaches home" "$dir/out/nowhere"; then
	places='s/reaches \(home internet\|home\|internet\) /reaches something /'
	echo "Not tried: whether it is home or the internet. This computer doesn't let systemd tell them apart."
fi
wrong=0
for unit in "$dir"/system/*.service; do
	name=$(basename "$unit" .service)
	case $name in folders | nowhere | after) continue ;; esac
	said=$(sort -u "$dir/out/$name" 2> /dev/null | tr -s ' ' | sed "$places")
	right=$(grep "^$name " "$dir/right" | tr -s ' ' | sed "$places")
	[ "$said" = "$right" ] || { printf 'is:        %s\nshould be: %s\n' "$said" "$right" && wrong=1; }
	[ -z "${OX62_SHOW:-}" ] || echo "$said"
done
[ $wrong = 0 ] || grep -v '^$' "$dir/log" | head -n 40
exit $wrong
