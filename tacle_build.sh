#!/bin/sh
# tacle_build.sh CONFIG OUTDIR GROUP/NAME [BOOTOBJ]: build one TACLeBench program (all its .c files) on the platform.
. "$(dirname "$0")/env.sh"
CONFIG=$1; OUT=$2; GB=$3; BOOTOBJ=${4:-boot.o}
D=$BENCH/suites/tacle-bench/bench/$GB; NAME=$(echo $GB | tr / _)
mkdir -p $OUT
$BENCH/mkimage.sh $CONFIG $OUT $NAME $BOOTOBJ -- -I$D -- $(find $D -name '*.c' | sort)
