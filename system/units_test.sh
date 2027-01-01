#!/bin/sh
# Whether every service is shut in as it should be, as far as its unit says so, and whether the right one gives way when
# memory runs out: units_test.sh SOURCE_FOLDER
# A new service fails here until it's in the table in docs/services.md, has a user of its own, and says what it needs.
set -eu
source=$1
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
wrong=0
bad() { echo "$1" && wrong=1; }

# The units as they are on the radio, with what comes from other packages left out.
units=$dir/usr/lib/systemd/system
mkdir -p "$units" "$dir/usr/bin" "$dir/etc"
cp "$source"/src/*/*.service "$source"/src/*/*.socket "$source"/src/*/*.slice "$units/" 2>/dev/null || :
cp "$source"/system/*.target "$units/" 2>/dev/null || :
cp -r "$source"/os/board/x6200/overlay/usr/lib/systemd/system/. "$units/"

for unit in "$units"/ox62-*.service; do
	name=$(basename "$unit" .service)
	said() { sed -n "s/^$1=//p" "$unit"; }
	has() { grep -qx "$1" "$unit"; }

	user=$(said User)
	[ "$user" = root ] && [ "$name" != ox62-system ] && bad "$name runs as root"
	grep -q "^| \`$name\` | .* | \`$user\` |" "$source/docs/services.md" ||
		bad "$name, as $user, isn't in the table of services in docs/services.md"
	[ "$user" = root ] || grep -q "^u $user " "$source/system/ox62.sysusers" || bad "$user is no user in ox62.sysusers"

	# Who gives way when memory runs out, and that the radio is off soon after POWER, whatever hangs.
	way=$(sed -n "s/^| \`$name\` |.* | \(-\{0,1\}[0-9]*\) |\$/\1/p" "$source/docs/services.md")
	[ -n "$way" ] && has "OOMScoreAdjust=$way" || bad "$name doesn't give way as docs/services.md says: ${way:-nothing there}"
	has 'TimeoutStopSec=[1-5]' || bad "$name may take too long to stop"
	has 'Type=notify' && has 'WatchdogSec=\(10\|30\)' || bad "nobody notices when $name hangs"

	# Who has a network at all, and that nobody has all of it.
	case $name in
	ox62-stations | ox62-online | ox62-system) # out to the internet, and nothing at home
		has 'IPAddressDeny=.*192\.168\.0\.0/16.*link-local localhost.*' || bad "$name can reach your home network" ;;
	*) # nothing, and names on the internet would be a way out all the same
		has 'PrivateNetwork=yes' || bad "$name has a network"
		has 'InaccessiblePaths=.*-/run/systemd/resolve\( .*\)\?' || bad "$name can ask for names on the internet" ;;
	esac
	# Settings has its files right there.
	[ "$name" = ox62-settings ] || ! grep -q '^ReadWritePaths=.*/data/ox62\( \|$\)' "$unit" ||
		bad "$name can write in the folders of all the others"
	[ "$name" = ox62-system ] || ! grep -q '^\(Ambient\)\?Capabilit' "$unit" || bad "$name has a right of root's"
	# systemd looks at the start which devices there are of a kind. One whose driver is only loaded later is forbidden
	# from then on, so the driver has to be asked for.
	for kind in $(sed -n 's/^DeviceAllow=\(char\|block\)-\([^ ]*\).*/\2/p' "$unit"); do
		case $kind in
		drm) driver=drm ;;
		ttyUSB) driver=usbserial ;;
		ttyACM) driver=cdc_acm ;;
		gpiochip | input | rtc) continue ;; # part of Linux itself on the X6200
		sd) continue ;; # the X6200 has no driver for USB sticks yet. It has to become part of Linux itself
		*) bad "$name: is $kind part of Linux itself, or loaded?" && continue ;;
		esac
		grep -q "^Wants=.*modprobe@$driver\.service" "$unit" && grep -q "^After=.*modprobe@$driver\.service" "$unit" ||
			bad "$name can't use $kind before modprobe@$driver.service"
	done

	# systemd's own judgement, from 0 (shut in) to 10 (as if it were root). Under 5 it says OK.
	systemd-analyze security --offline=true --root="$dir" --threshold=50 --no-pager "$name.service" > "$dir/said" 2>&1 ||
		{ bad "$name isn't shut in enough:" && tail -n 1 "$dir/said"; }
	[ -z "${OX62_SHOW:-}" ] || tail -n 1 "$dir/said"
done

# The sockets that systemd opens for them. A port is only for home, and none of them starts a service that was stopped.
for unit in "$units"/ox62-*.socket; do
	name=$(basename "$unit")
	! grep -q '^ListenStream=[0-9]' "$unit" || grep -qx 'IPAddressDeny=any' "$unit" ||
		bad "$name can be reached from the internet"
	! grep -q '^ListenStream=/' "$unit" || grep -qx 'SocketMode=06[06]0' "$unit" || bad "$name is open to everybody"
	service=$(sed -n 's/^Service=//p' "$unit")
	grep -qx "PartOf=$service" "$unit" || bad "$name goes on when $service is stopped"
	grep -q "^Sockets=.*$name" "$units/$service" || bad "$service doesn't get $name"
done

# A word systemd doesn't know is only a line in the log there, and the limit isn't there either.
for program in $(sed -n 's/^Exec[A-Za-z]*=[-@:+!]*\([^ ]*\).*/\1/p' "$units"/*.service | sort -u); do
	mkdir -p "$dir$(dirname "$program")" && printf '#!/bin/sh\n' > "$dir$program" && chmod +x "$dir$program"
done
for unit in "$units"/ox62-*.service "$units"/ox62-*.socket "$units"/tunnel*.service "$units"/tunnel*.socket "$units"/terminal*; do
	systemd-analyze verify --root="$dir" --recursive-errors=no --man=no "$unit" 2>&1 |
		grep -E "^[^ ]*(/$(basename "$unit")|\.d/[^/]*\.conf):[0-9]+:" > "$dir/said" || continue
	bad "systemd doesn't understand all of this:" && cat "$dir/said"
done

# What isn't the radio goes before all of it.
for unit in "$units"/tunnel.service "$units"/tunnel-.service.d/*.conf; do
	grep -qx OOMScoreAdjust=900 "$unit" || bad "$(basename "$unit") doesn't give way first"
done

# systemd refuses this in every service (RestrictSUIDSGID), so on the radio it would only be an error.
if grep -rnE '(chmod|mkdir|perms|open)\(.*\b0[2467][0-7]{3}\b' "$source/src" --include='*.[ch]pp'; then
	bad "these files ask for a right that no service can give"
fi

# The person is no service. The Terminal app and SSH share one small part of the radio, and there is no way up from it.
for unit in terminal@ dropbear; do
	for limit in NoNewPrivileges=yes Slice=terminal.slice OOMScoreAdjust=1000 OOMPolicy=continue; do
		grep -qx "$limit" "$units/$unit.service" || bad "$unit.service lacks $limit"
	done
done
for limit in MemoryMax TasksMax CPUWeight; do
	grep -q "^$limit=" "$units/terminal.slice" || bad "terminal.slice lacks $limit"
done
exit $wrong
