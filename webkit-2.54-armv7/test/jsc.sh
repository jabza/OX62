#!/bin/bash
# jsc.sh [jsc arguments]: runs the jsc built here on an emulated Cortex-A7 (QEMU's user mode).
#   NAME= the build (default a7), JSC= another jsc, QEMU= another qemu-arm, QEMU_MORE= more for QEMU
# Engine options also work as variables: JSC_useDFGJIT=0
. "$(dirname "$0")/env.sh"
exec "${QEMU:-qemu-arm}" -cpu cortex-a7 $QEMU_MORE -L /usr/arm-linux-gnueabihf \
  -E LD_LIBRARY_PATH="$ARMHF_SYSROOT/usr/lib/arm-linux-gnueabihf" "${JSC:-$WORK/b/${NAME:-a7}/bin/jsc}" "$@"
