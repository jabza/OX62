#!/bin/bash
# Runs OX62 on this computer, on the pretend radio, with a D-Bus and a PipeWire of its own:
#
#   run-here.sh [OPTION]... [BUILD-FOLDER]... [-- COMMAND [ARGUMENT]...]
#
# It starts every OX62 program it finds in the build folders (build, when none is given) and waits until they answer.
# Then it runs COMMAND, or stays until Ctrl-C, and stops only what it started. It ends with COMMAND's answer, or with 1
# when a program crashed or something happened that must never happen on a real radio.
#
#   --logs FOLDER       keep the logs and what was on the air here, instead of throwing them away
#   --pictures FOLDER   save the screen as files instead of showing it in a window
#   --only "NAMES"      start only these, like "radio settings"
#   --radio "OPTIONS"   for the pretend radio: see tests/pretend/radio.py --help
#   --no-sound          without PipeWire
#
# What COMMAND can use: OX62_BUS, OX62_PRETEND (tests/whole/ox62.py finds both), OX62_ROOT and OX62_LOGS.
set -u
here=$(cd "$(dirname "$0")" && pwd)
builds=() command=() only= logs= radio_options= sound=1
while [ $# -gt 0 ]; do
    case $1 in
    --logs) logs=$2 && shift ;;
    --pictures) mkdir -p "$2" && OX62_PICTURES=$(cd "$2" && pwd) && export OX62_PICTURES && shift ;;
    --only) only=$2 && shift ;;
    --radio) radio_options=$2 && shift ;;
    --no-sound) sound= ;;
    --help) sed -n '2,/^set/{/^set/d;s/^# \{0,1\}//;p}' "$0" && exit ;;
    --) shift && command=("$@") && break ;;
    -*) echo "There is no option $1. Try --help" >&2 && exit 2 ;;
    *) builds+=("$1") ;;
    esac
    shift
done
[ ${#builds[@]} -gt 0 ] || builds=("$here/../build")

dir=$(mktemp -d "${TMPDIR:-/tmp}/ox62.XXXXXX") || exit 1
mkdir -p "$dir"/{pipes,sound,config} "$dir"/root/{data,run,usr/share}/ox62 "$dir"/root/run/ox62/web
[ -n "$logs" ] && keep_logs=1 || { logs=$dir/logs && keep_logs=; }
mkdir -p "$logs" && logs=$(cd "$logs" && pwd)
rm -f "$logs"/*.log "$logs"/*crashed

ours=() services=() # process numbers, in the order they were started
stop() {            # stops one of ours, and waits until it's gone
    kill "$1" 2>/dev/null || return 0
    for _ in $(seq 100); do kill -0 "$1" 2>/dev/null || break; sleep 0.05; done
    kill -9 "$1" 2>/dev/null
    return 0
}
finish() {
    trap - EXIT INT TERM
    local status=$1 i
    [ -z "${running:-}" ] || stop "$running"
    for ((i = ${#services[@]} - 1; i >= 0; i--)); do stop "${services[i]}"; done
    [ -z "${radio:-}" ] || { stop "$radio" && wait "$radio"; } || {
        grep -h BREACH "$logs/pretend-radio.log" || tail -n 20 "$logs/pretend-radio.log"
        [ "$status" != 0 ] || status=1
    } >&2
    for ((i = ${#ours[@]} - 1; i >= 0; i--)); do stop "${ours[i]}"; done
    busy=$(grep -c "too busy" "$logs/pretend-radio.log" 2>/dev/null)
    [ "$status" = 0 ] || [ "${busy:-0}" = 0 ] ||
        echo "This computer was too busy for the pretend radio $busy times, which can be the reason" >&2
    if [ -e "$logs/crashed" ]; then
        cat "$logs/crashed" >&2
        [ "$status" != 0 ] || status=1
    fi
    [ -n "$keep_logs" ] && echo "The logs are in $logs"
    rm -rf "$dir"
    exit "$status"
}
fail() {
    echo "$1" >&2
    [ -z "${2:-}" ] || tail -n 40 "$logs/$2.log" >&2
    finish 1
}
trap 'finish 130' INT TERM
trap 'finish 1' EXIT

# Until a file or socket is there, or the one that makes it has ended.
until_there() {
    for _ in $(seq 1200); do
        [ -e "$1" ] && return
        kill -0 "$2" 2>/dev/null || break
        sleep 0.025
    done
    fail "$3 didn't start:" "$3"
}

# Everything goes to these, also what a program would normally ask the computer's own D-Bus.
export OX62_ROOT=$dir/root OX62_LOGS=$logs OX62_BUS=unix:path=$dir/bus OX62_PRETEND=$dir/control
export OX62_CHIP=unix:$dir/chip OX62_STREAM=$dir/stream PIPEWIRE_RUNTIME_DIR=$dir/sound
export DBUS_SYSTEM_BUS_ADDRESS=$OX62_BUS DBUS_SESSION_BUS_ADDRESS=$OX62_BUS PYTHONDONTWRITEBYTECODE=1
unset PIPEWIRE_REMOTE PIPEWIRE_CONFIG_DIR WIREPLUMBER_CONFIG_DIR
export UBSAN_OPTIONS=${UBSAN_OPTIONS:-print_stacktrace=1}
export -p | grep -E ' (OX62_|PIPEWIRE_|DBUS_)' >"$logs/environment"

dbus-daemon --session --nofork --address="$OX62_BUS" >"$logs/d-bus.log" 2>&1 &
ours+=($!)
until_there "$dir/bus" $! d-bus

pipes=()
if [ -n "$sound" ]; then
    # The radio's own settings, with the pretend radio in place of the sound card. Everything is in a folder of its
    # own, so nothing of the person's is read or changed.
    config=$dir/config
    mkdir -p "$config/pipewire/pipewire.conf.d"
    ln -s "$here/../system/pipewire/pipewire.conf" "$config/pipewire/"
    sed "s|PIPES|$dir/pipes|" "$here/pretend/card.conf" >"$config/pipewire/pipewire.conf.d/card.conf"
    case $(wireplumber --version) in # Ubuntu has 0.4, which reads another kind of settings than the radio's 0.5
    *" 0.4."*) ln -s "$here/pretend/wireplumber" "$config/wireplumber" && profile=() ;;
    *) ln -s "$here/../system/pipewire" "$config/wireplumber" && profile=(-p main-embedded) ;;
    esac
    own=(env HOME="$config" XDG_CONFIG_HOME="$config" XDG_STATE_HOME="$config" XDG_RUNTIME_DIR="$dir/sound")
    "${own[@]}" pipewire >"$logs/pipewire.log" 2>&1 &
    ours+=($!)
    until_there "$dir/sound/pipewire-0" $! pipewire
    until_there "$dir/pipes/card" $! pipewire
    "${own[@]}" wireplumber "${profile[@]}" >"$logs/wireplumber.log" 2>&1 &
    ours+=($!)
    pipes=(--pipes "$dir/pipes")
fi

# shellcheck disable=SC2086  # the options are words
"$here/pretend/radio.py" --chip "$dir/chip" --stream "$dir/stream" --control "$OX62_PRETEND" --folder "$logs" \
    "${pipes[@]}" $radio_options >"$logs/pretend-radio.log" 2>&1 &
radio=$!
until_there "$dir/stream" $radio pretend-radio

for file in "$here"/../data/*; do ln -s "$(realpath "$file")" "$OX62_ROOT/usr/share/ox62/"; done
for build in "${builds[@]}"; do
    for file in "$build"/data/*; do [ ! -e "$file" ] || ln -sf "$(realpath "$file")" "$OX62_ROOT/usr/share/ox62/"; done
done

# What to say about a crash: the whole of it once, and where it was when the memory check found it.
crashed() {
    echo "$1 crashed with $2."
    [ -e "$logs/$1.crashed" ] && return
    touch "$logs/$1.crashed"
    if grep -q '^==.*ERROR: .*Sanitizer' "$logs/$1.log"; then
        grep -m 1 -A 12 '^==.*ERROR: .*Sanitizer' "$logs/$1.log" | cut -c 1-300
    else
        tail -n 30 "$logs/$1.log" | cut -c 1-300
    fi
}

# As systemd does on the radio: starts it again when it ends, after what its unit does when it stops.
keep_running() {
    local name=$1 program=$2 after status child= stopping= killer=
    after=$(sed -n "s|^ExecStopPost=.*/$name *||p" "$here/../src/${name#ox62-}/$name.service" 2>/dev/null)
    trap 'stopping=1; kill $child; (sleep 4; kill -9 $child) 2>/dev/null & killer=$!' TERM
    while [ -z "$stopping" ]; do
        "$program" &
        child=$!
        wait $child
        status=$?
        while kill -0 $child 2>/dev/null; do wait $child && status=0 || status=$?; done # wait stops at a signal too
        case $status$stopping in
        0* | 143* | 137) ;; # 137 is a test that kills it
        1371) echo "$name didn't stop when it was asked to" >>"$logs/crashed" ;;
        *) crashed "$name" "$status" >>"$logs/crashed" ;;
        esac
        # shellcheck disable=SC2086
        [ -z "$after" ] || "$program" $after
        [ -n "$stopping" ] || sleep 1
    done
    kill "$killer" 2>/dev/null
}

names=() missing=()
while read -r program name; do
    [ -z "$only" ] || [[ " $only " == *" ${program#ox62-} "* ]] || continue
    path=$(find "${builds[@]}" -name "$program" -type f -perm -u+x -print -quit 2>/dev/null)
    if [ -z "$path" ]; then
        missing+=("$program")
        continue
    fi
    keep_running "$program" "$(realpath "$path")" >"$logs/$program.log" 2>&1 &
    services+=($!)
    names+=("$name")
done < <(sed -n 's/^| `\(ox62-[a-z]*\)` | \([A-Za-z]*\).*/\1 \2/p' "$here/../docs/services.md")
[ ${#missing[@]} -eq 0 ] || echo "Not built yet: ${missing[*]}"
[ ${#names[@]} -gt 0 ] || fail "There is no OX62 program in ${builds[*]}"
"$here/whole/ox62.py" ready "${names[@]}" || fail "Not everything started."
echo "Running on the pretend radio: ${names[*]}"

if [ ${#command[@]} -gt 0 ]; then
    "${command[@]}" <&0 & # beside this, so that a signal is answered at once
    running=$!
    wait $running
    finish $?
fi
echo "Ctrl-C stops it. To talk to it from another window: . $logs/environment; $here/whole/ox62.py"
wait "${ours[0]}"
