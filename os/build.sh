#!/bin/bash
# Builds OX62: the image for the SD card and the update. Anything after the command goes to make, like BR2_JLEVEL=3.
#
#   OX62_OUT              where to build, 15 GB. Without it: os/build
#   OX62_RELEASE=1        makes a release, which sign.sh has to sign after this. Without it this makes a test build
#   OX62_STATION_INPUTS   what the station lists are made from (tools/stations). Without it they are fetched once
set -euo pipefail
if [ -n "${OX62_SIGNING_KEY:-}" ]; then
	echo "The release key isn't for the build, only for sign.sh, which says why." >&2
	exit 1
fi
os=$(realpath "$(dirname "$0")")
out=$(realpath -m "${OX62_OUT:-$os/build}")
buildroot=buildroot-2026.11
# From https://buildroot.org/downloads/buildroot-2026.11.tar.xz.sign
sha256=55ca95e9c864403ebd87e346110a68d8c079644e9922cd886872674e4797d616

export BR2_DL_DIR=${BR2_DL_DIR:-$out/downloads} BR2_CCACHE_DIR=${BR2_CCACHE_DIR:-$out/ccache}
mkdir -p "$out" "$BR2_DL_DIR"
if [ ! -d "$out/$buildroot" ]; then
	file=$BR2_DL_DIR/$buildroot.tar.xz
	curl -fL --retry 5 -C - -o "$file" "https://buildroot.org/downloads/$buildroot.tar.xz"
	echo "$sha256  $file" | sha256sum -c
	mkdir -p "$out/unpacking"
	tar -xf "$file" -C "$out/unpacking"
	mv "$out/unpacking/$buildroot" "$out/"
fi

export OX62_STATION_INPUTS=${OX62_STATION_INPUTS:-$out/stations}
if [ ! -d "$OX62_STATION_INPUTS" ]; then
	"$os/../tools/stations/fetch.sh" "$OX62_STATION_INPUTS.new"
	mv "$OX62_STATION_INPUTS.new" "$OX62_STATION_INPUTS"
fi

# These options change every program. Buildroot would only use them for what it builds from now on, and programs of both
# kinds in one image go wrong in ways that are hard to find. So then it starts over.
everywhere() {
	grep -sE '^BR2_(TIME_BITS|GCC_TARGET|OPTIMIZE|PIC|SSP|RELRO|FORTIFY|TOOLCHAIN_EXTERNAL_)' "$out/output/.config" || true
}
before=$(everywhere)
make -C "$out/$buildroot" O="$out/output" BR2_EXTERNAL="$os" x6200_defconfig
if [ -n "$before" ] && [ "$before" != "$(everywhere)" ]; then
	make -C "$out/output" clean
fi
# Buildroot doesn't notice either when our own files for Linux and the startup code have changed. What was built from
# others goes.
again() {
	local now made_from=$out/output/$1-made-from
	now=$(cd "$os" && find "${@:2}" -type f -exec sha256sum {} + | sort)
	if [ "$now" != "$(cat "$made_from" 2>/dev/null)" ]; then
		make -C "$out/output" "$1-dirclean"
		echo "$now" > "$made_from"
	fi
}
again linux board/x6200/{linux,dts} patches/linux
again uboot board/x6200/{u-boot,dts} patches/uboot
again x6200-spl package/x6200-spl
# Our own programs and files start from nothing each time, so that what has gone from the repository goes from the image too. Only
# what has changed is really compiled again: ccache has the rest.
overlay=$out/output/overlay-files
for ours in "$out/output/build/ox62-local/install_manifest.txt" "$overlay"; do
	if [ -f "$ours" ]; then
		sed "s|^|$out/output/target|" "$ours" | xargs -d '\n' rm -f
	fi
done
(cd "$os/board/x6200/overlay" && find . ! -type d | cut -c2-) > "$overlay"
make -C "$out/output" ox62-dirclean
make -C "$out/output" all "$@"
if [ -z "${OX62_RELEASE:-}" ]; then
	PATH=$out/output/host/bin:$out/output/host/sbin:$PATH "$os/sign.sh" "$out/output/images"
fi
ls -lh "$out"/output/images/ox62-*
