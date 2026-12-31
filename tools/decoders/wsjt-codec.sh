#!/bin/bash
# Fetches and builds the reader of FT8, FT4, FT2 and WSPR for this computer, as os/package/wsjt-codec does for the radio:
# the same version, checked, with the same patches. wsjt-codec.sh FOLDER puts it at FOLDER/wsjt-codec.
# It needs CMake, FFTW in single precision and gfortran (FC=... for one with another name), and takes some minutes.
set -eu
package=$(realpath "$(dirname "$0")/../../os/package/wsjt-codec")
mkdir -p "$1" && cd "$1"
read -r _ sum file < <(grep -v '^#' "$package/wsjt-codec.hash" | head -1)
version=${file#wsjt-codec-}
version=${version%.tar.gz}

[ -f "$file" ] || curl -fsSL --max-time 600 -o "$file" "https://github.com/WSJTX/wsjtx/archive/$version.tar.gz"
echo "$sum  $file" | sha256sum -c --quiet
rm -rf wsjt-codec-source
mkdir wsjt-codec-source
tar -xzf "$file" -C wsjt-codec-source --strip-components=1
for patch in "$package"/*.patch; do patch -s -p1 --fuzz=0 -d wsjt-codec-source -i "$patch"; done
cp "$package/CMakeLists.txt" "$package/f77fftw.c" wsjt-codec-source/
cmake -S wsjt-codec-source -B wsjt-codec-build >wsjt-codec.log
nice cmake --build wsjt-codec-build -j "${JOBS:-2}" >>wsjt-codec.log || { tail -n 30 wsjt-codec.log; exit 1; }
cp wsjt-codec-build/wsjt-codec .
rm -rf wsjt-codec-source wsjt-codec-build
