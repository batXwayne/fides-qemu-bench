#!/bin/sh
# run_hex.sh RESULTDIR: every program of both suites, every config, with full byte dumps of all globals (boot_hex.o).
. "$(dirname "$0")/env.sh"
R=$1; mkdir -p $R/embench $R/tacle
for c in base glob full elide; do
  for b in $(ls $BENCH/suites/embench-iot/src); do
    [ $b = cubic ] && continue
    $BENCH/embench_build.sh $c $R/embench $b boot_hex.o > /dev/null 2>&1 && $BENCH/run1.sh $R/embench/$b.$c.elf $R/embench/$b.$c 1800 2>/dev/null
  done
  for gb in $(cd $BENCH/suites/tacle-bench/bench && ls -d kernel/* sequential/* app/* test/*); do
    n=$(echo $gb | tr / _)
    $BENCH/tacle_build.sh $c $R/tacle $gb boot_hex.o > /dev/null 2>&1 && $BENCH/run1.sh $R/tacle/$n.$c.elf $R/tacle/$n.$c 1800 2>/dev/null
  done
done
