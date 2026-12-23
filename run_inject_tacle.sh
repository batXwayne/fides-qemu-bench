#!/bin/sh
# run_inject_tacle.sh RESULTDIR: TACLeBench in 'full' with corrupted global metadata (1: wrong cookie, 2: zero size).
. "$(dirname "$0")/env.sh"
R=$1; LIST=$(cd $BENCH/suites/tacle-bench/bench && ls -d kernel/* sequential/* app/* test/*)
for inj in 1 2; do
  D=$R/inj$inj; mkdir -p $D
  for gb in $LIST; do
    n=$(echo $gb | tr / _)
    $BENCH/tacle_build.sh full $D/build $gb boot_inj$inj.o > $D/$n.full.build 2>&1 || { echo "BUILD FAILED $n"; continue; }
    $BENCH/run1.sh $D/build/$n.full.elf $D/$n.full 1800 2>/dev/null || true
  done
  python3 $BENCH/collect.py $D
done
