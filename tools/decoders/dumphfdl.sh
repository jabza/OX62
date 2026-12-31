#!/bin/bash
# Fetches and builds the reader of HFDL for this computer, as os/package/dumphfdl does for the radio: the same version, checked, with the
# same patches. dumphfdl.sh FOLDER puts it at FOLDER/dumphfdl.
# It needs CMake and the packages libglib2.0-dev, libfftw3-dev, libliquid-dev and libconfig++-dev, and takes a minute or two.
set -eu
packages=$(realpath "$(dirname "$0")/../../os/package")
mkdir -p "$1" && cd "$1"
folder=$PWD

# fetch NAME: checks it against the package's own list, puts it in NAME-source and patches it there
fetch() {
    local sum file version
    read -r _ sum file < <(grep -v '^#' "$packages/$1/$1.hash" | head -1)
    version=${file#"$1"-}
    version=${version%.tar.gz}
    [ -f "$file" ] || curl -fsSL --max-time 600 -o "$file" "https://github.com/szpajder/$1/archive/v$version/$file"
    echo "$sum  $file" | sha256sum -c --quiet
    rm -rf "$1-source" "$1-build"
    mkdir "$1-source"
    tar -xzf "$file" -C "$1-source" --strip-components=1
    for patch in "$packages/$1"/*.patch; do
        [ ! -f "$patch" ] || patch -s -p1 --fuzz=0 -d "$1-source" -i "$patch"
    done
}

# build NAME TARGET OPTION...
build() {
    local name=$1 target=$2
    shift 2
    {
        cmake -S "$name-source" -B "$name-build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5 "$@" &&
            nice cmake --build "$name-build" -j "${JOBS:-2}" --target "$target"
    } >"$name.log" 2>&1 || { tail -n 30 "$name.log"; exit 1; }
}

fetch libacars
build libacars install -DZLIB=OFF -DLIBXML2=OFF -DJANSSON=OFF -DCMAKE_INSTALL_PREFIX="$folder/libacars"
fetch dumphfdl
export PKG_CONFIG_PATH=$folder/libacars/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}
build dumphfdl dumphfdl -DSOAPYSDR=OFF -DETSY_STATSD=OFF -DSQLITE=OFF -DZMQ=OFF -DRDKAFKA=OFF \
    -DCMAKE_BUILD_RPATH="$folder/libacars/lib"
cp dumphfdl-build/src/dumphfdl .
rm -rf ./*-source ./*-build
