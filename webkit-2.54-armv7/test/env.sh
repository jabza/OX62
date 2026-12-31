# Read by the scripts here. Set these first, or accept the defaults:
#   WEBKIT_SRC    the WebKit checkout with the patches on it   (default: ./webkit beside this folder)
#   ARMHF_SYSROOT folder that holds usr/ with ICU for armhf     (default: work/sysroot, see make-sysroot.sh)
#   WORK          where builds and logs go                      (default: ./work beside this folder)
H=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
export WORK=${WORK:-$H/../work} WEBKIT_SRC=${WEBKIT_SRC:-$H/../webkit}
export ARMHF_SYSROOT=${ARMHF_SYSROOT:-$WORK/sysroot}
mkdir -p "$WORK/log" "$WORK/tmp" "$WORK/b"
export TMPDIR=$WORK/tmp WK_USE_CCACHE=NO
