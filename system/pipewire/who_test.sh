#!/bin/sh
# Only programs that may send get into PipeWire, because whoever is in can play to ox62.send:
#   who_test.sh SOURCE_FOLDER
set -eu
source=$1
bad=0

# Who is in the group that owns the socket. A user listed in another way isn't found, so "pipewire" may not be
# written anywhere else about our users either.
for unit in "$source"/src/*/ox62-*.service; do
    user=$(sed -n 's/^User=//p' "$unit")
    grep -q '^SupplementaryGroups=.*pipewire' "$unit" || continue
    case $user in
    ox62-web | ox62-digital | ox62-morse | ox62-sound) ;;
    *) echo "$unit lets $user into PipeWire" && bad=1 ;;
    esac
done
if grep -n 'pipewire' "$source/system/ox62.sysusers"; then bad=1; fi

# What that means, tried as another user. Only root can become one.
[ "$(id -u)" = 0 ] || exit $bad
dir=$PIPEWIRE_RUNTIME_DIR
chmod 755 "$dir"
chgrp 800 "$dir/pipewire-0"
chmod 660 "$dir/pipewire-0"
# At /mnt, seen by this alone: not every user can get to the folder for temporary files.
as() {
    HOME=/ PIPEWIRE_RUNTIME_DIR=/mnt unshare --mount sh -c 'mount --bind "$1" /mnt && shift && exec setpriv "$@"' - "$dir" \
        --reuid "$1" --regid 900 --groups "$2" timeout 5 pw-cli ls Node 2>/dev/null | grep -c 'ox62.send"' || :
}
[ "$(as 912 800)" = 1 ] || { echo "Sound's user can't get in" && bad=1; }
[ "$(as 911 900)" = 0 ] || { echo "MCP's user got in" && bad=1; }
exit $bad
