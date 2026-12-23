#!/bin/sh -e
# Build the QEMU counting plugin; needs the QEMU plugin header (qemu-plugin.h) and glib via pkg-config.
. "$(dirname "$0")/env.sh"
CC=${HOST_CC:-cc}
QINC=${QEMU_INCLUDE:-$(dirname "$(dirname "$QEMU")")/include}   # where qemu-plugin.h is installed
case "$(uname -s)" in Darwin) LDF="-undefined dynamic_lookup" ;; *) LDF="" ;; esac
$CC -O2 -Wall -shared -fPIC $LDF -I"$QINC" $(pkg-config --cflags glib-2.0) \
    "$BENCH/plugin/fidescount.c" -o "$PLUGIN"
echo "plugin OK: $PLUGIN"
