#!/bin/sh
# Buildroot runs this when all the programs are in place, before they become a file system.
# With OX62_SIGNING_KEY set this is a release. Without it, a test build that signs with a key of its own.
set -eu
os=$BR2_EXTERNAL_OX62_PATH
version=$(sed -n 's/^project(.* VERSION \([0-9.]*\).*/\1/p' "$os/../CMakeLists.txt")
trusted=$TARGET_DIR/etc/rauc/keyring.pem

if [ -n "${OX62_SIGNING_KEY:-}" ]; then
	text=$version
	variant=
	cp "$os/keys/release.crt" "$trusted"
else
	text="$version (test build)"
	variant="VARIANT_ID=test"
	[ -e "$O/test-key.pem" ] || "$os/keys/make-key.sh" "$O/test-key.pem" "$O/test-key.crt"
	cp "$O/test-key.crt" "$trusted"
	# So that a radio with a test build can go back to a release.
	[ ! -e "$os/keys/release.crt" ] || cat "$os/keys/release.crt" >> "$trusted"
fi

cat > "$TARGET_DIR/usr/lib/os-release" <<END
NAME="OX62"
ID=ox62
ID_LIKE=buildroot
PRETTY_NAME="OX62 $text"
VERSION="$text"
VERSION_ID=$version
$variant
END

# Comes with the compiler, for a debugger that isn't in here.
rm -f "$TARGET_DIR"/usr/lib/libstdc++*-gdb.py
