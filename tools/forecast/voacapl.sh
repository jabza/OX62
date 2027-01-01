#!/bin/bash
# Fetches and builds the forecast for this computer: the same version as for the radio, checked. voacapl.sh FOLDER
# puts the program at FOLDER/voacapl and what it reads in FOLDER/tables.
# It needs CMake, Python and gfortran (FC=... for one with another name).
set -eu
here=$(realpath "$(dirname "$0")")
mkdir -p "$1" && cd "$1"
read -r _ sum file < <(grep -v '^#' "$here/voacapl/voacapl.hash")
version=${file#voacapl-}
version=${version%.tar.gz}

[ -f "$file" ] || curl -fsSL --max-time 600 -o "$file" "https://github.com/jawatson/voacapl/archive/$version.tar.gz"
echo "$sum  $file" | sha256sum -c --quiet
rm -rf voacapl-source voacapl-build
mkdir voacapl-source
tar -xzf "$file" -C voacapl-source --strip-components=1
python3 -I "$here/make_tables.py" voacapl-source tables
cp "$here/voacapl/CMakeLists.txt" voacapl-source/
cmake -S voacapl-source -B voacapl-build >voacapl.log
nice cmake --build voacapl-build -j "${JOBS:-2}" >>voacapl.log || { tail -n 30 voacapl.log; exit 1; }
cp voacapl-build/voacapl .
rm -rf voacapl-source voacapl-build
