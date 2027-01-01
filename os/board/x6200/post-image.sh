#!/bin/bash
# Buildroot runs this last. It makes the two files that people download from the finished file system.
set -euo pipefail
os=$BR2_EXTERNAL_OX62_PATH
. "$TARGET_DIR/usr/lib/os-release"
name=ox62-$VERSION_ID${VARIANT_ID:+-$VARIANT_ID}

# Only as big as what is in it, so that an update doesn't spend minutes writing nothing.
e2fsck -fy "$BINARIES_DIR/rootfs.ext4" || [ $? = 1 ]
resize2fs -M "$BINARIES_DIR/rootfs.ext4"

support/scripts/genimage.sh -c "$os/board/x6200/genimage.cfg"

cd "$BINARIES_DIR"
rm -rf bundle ox62-* SHA256SUMS
mkdir bundle
ln -L rootfs.ext4 bundle/
cat > bundle/manifest.raucm <<END
[update]
compatible=ox62-x6200
version=$VERSION

[bundle]
format=verity

[image.system]
filename=rootfs.ext4
END

sign() { rauc bundle --mksquashfs-args="-comp zstd -Xcompression-level 19" --cert="$1" --key="$2" bundle "$name.raucb"; }
if [ -n "${OX62_SIGNING_KEY:-}" ]; then
	# The secret never touches the disk.
	sign "$os/keys/release.crt" <(printf '%s\n' "$OX62_SIGNING_KEY")
else
	sign "$O/test-key.crt" "$O/test-key.pem"
fi
# An update that its own version would refuse must never get out.
rauc info --keyring="$TARGET_DIR/etc/rauc/keyring.pem" "$name.raucb"

xz -T"$PARALLEL_JOBS" -c ox62.img > "$name.img.xz"
sha256sum "$name.img.xz" "$name.raucb" > SHA256SUMS
rm -rf bundle ox62.img
