#!/bin/sh
# Runs a program with a PipeWire of its own, set up as on the radio but with a pretend sound card:
#   private.sh PROGRAM [ARGUMENTS]
# That program can take PipeWire away and bring it back: private.sh --stop, private.sh --start
# It uses the PipeWire and WirePlumber on PATH. OX62_PIPEWIRE_LOG=FILE keeps what they say.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
log=${OX62_PIPEWIRE_LOG:-/dev/null}

start() {
    pipewire >>"$log" 2>&1 &
    echo $! >"$dir/pids"
    until [ -S "$dir/pipewire-0" ]; do sleep 0.02; done
    # Ubuntu's 0.4 has no profiles. The radio's 0.5 has.
    if [ -d "$XDG_CONFIG_HOME/wireplumber/wireplumber.conf.d" ]; then set -- -p main-embedded; else set --; fi
    wireplumber "$@" >>"$log" 2>&1 &
    echo $! >>"$dir/pids"
}

stop() {
    kill -9 $(cat "$dir/pids") 2>/dev/null || :
    rm -f "$dir"/pipewire-0*
}

if [ "$1" = --start ] || [ "$1" = --stop ]; then
    dir=$PIPEWIRE_RUNTIME_DIR
    "${1#--}"
    exit
fi

dir=$(mktemp -d)
trap 'stop; rm -rf "$dir"' EXIT
# Nothing of the person whose computer this is: not their settings, their sound cards or their D-Bus.
export HOME="$dir" XDG_CONFIG_HOME="$dir/config" XDG_STATE_HOME="$dir/state"
export XDG_RUNTIME_DIR="$dir" PIPEWIRE_RUNTIME_DIR="$dir"
export DBUS_SESSION_BUS_ADDRESS="${OX62_BUS:-disabled:}" DBUS_SYSTEM_BUS_ADDRESS="${OX62_BUS:-disabled:}"
unset PIPEWIRE_REMOTE

mkdir -p "$XDG_CONFIG_HOME/pipewire/pipewire.conf.d" "$XDG_CONFIG_HOME/wireplumber"
cp "$here/pipewire.conf" "$XDG_CONFIG_HOME/pipewire/"
cp "$here/pretend-card.conf" "$XDG_CONFIG_HOME/pipewire/pipewire.conf.d/card.conf"
case $(wireplumber --version) in
*" 0.4."*)
    mkdir "$XDG_CONFIG_HOME/wireplumber/main.lua.d" "$XDG_CONFIG_HOME/wireplumber/bluetooth.lua.d"
    printf '%s\n' 'alsa_monitor.enabled = false' \
        'default_access.properties["enable-flatpak-portal"] = false' \
        >"$XDG_CONFIG_HOME/wireplumber/main.lua.d/51-ox62.lua"
    echo 'bluez_monitor.enabled = false' >"$XDG_CONFIG_HOME/wireplumber/bluetooth.lua.d/51-ox62.lua"
    ;;
*) cp -r "$here/wireplumber.conf.d" "$XDG_CONFIG_HOME/wireplumber/" ;;
esac

start
"$@"
