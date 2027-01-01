#!/bin/bash
# The last step: signs the update and writes the checksums. Usage: sign.sh FOLDER, which is output/images of the build.
#
#   OX62_SIGNING_KEY   the secret half of the release key, for a release. A test build has made a key of its own
#
# The secret is for this step alone. The build runs the scripts of some hundred programs from the internet, and a bad one among
# them could take it along. So sign a release on a computer that hasn't built it, with that one's own rauc, squashfs-tools and
# e2fsprogs.
set -euo pipefail
os=$(realpath "$(dirname "$0")")
cd "$1"
image=$(ls ox62-*.img.xz)
name=${image%.img.xz}

if [[ $name = *-test ]]; then
	public=../test-key.crt secret=../test-key.pem
else
	key=${OX62_SIGNING_KEY:?is missing, and this is a release}
	unset OX62_SIGNING_KEY
	# It never touches the disk.
	exec {secret_from}< <(printf '%s\n' "$key")
	public=$os/keys/release.crt secret=/dev/fd/$secret_from
fi
rm -f "$name.raucb"
rauc bundle --mksquashfs-args="-comp zstd -Xcompression-level 19" --cert="$public" --key="$secret" bundle "$name.raucb"

# An update that its own version would refuse must never get out.
trusted=$(mktemp)
trap 'rm "$trusted"' EXIT
debugfs -R "cat /etc/rauc/keyring.pem" bundle/rootfs.ext4 > "$trusted"
rauc info --keyring="$trusted" "$name.raucb" || { rm "$name.raucb"; exit 1; }

sha256sum "$image" "$name.raucb" > SHA256SUMS
rm -r bundle
