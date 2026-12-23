#!/bin/sh
# embench_build.sh CONFIG OUTDIR BENCH [BOOTOBJ]: build one Embench-IoT 1.0 program on the platform.
. "$(dirname "$0")/env.sh"
E=$BENCH/suites/embench-iot; B=$BENCH/embench-board
CONFIG=$1; OUT=$2; NAME=$3; BOOTOBJ=${4:-boot.o}
mkdir -p $OUT
$BENCH/mkimage.sh $CONFIG $OUT $NAME $BOOTOBJ -- -I$E/support -I$B -DHAVE_BOARDSUPPORT_H -DHAVE_CHIPSUPPORT_H -- \
  $E/src/$NAME/*.c $E/support/main.c $E/support/beebsc.c $B/boardsupport.c
