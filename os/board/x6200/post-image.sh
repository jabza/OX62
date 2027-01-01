#!/bin/bash
# Buildroot runs this last. It makes the card image from the finished file system, and puts together what goes into the update.
# sign.sh makes the update of that.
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
version=$VERSION_ID

[bundle]
format=verity

[image.system]
filename=rootfs.ext4
END

xz -T"$PARALLEL_JOBS" -c ox62.img > "$name.img.xz"
rm ox62.img
