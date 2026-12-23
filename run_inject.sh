#!/bin/sh
# run_inject.sh RESULTDIR: Embench in 'full' with corrupted global metadata (1: wrong cookie, 2: zero size).
. "$(dirname "$0")/env.sh"
R=$1
for inj in 1 2; do
  D=$R/inj$inj; mkdir -p $D
  for b in $(ls $BENCH/suites/embench-iot/src); do
    [ $b = cubic ] && continue
    $BENCH/embench_build.sh full $D/build $b boot_inj$inj.o > $D/$b.full.build 2>&1 || { echo "BUILD FAILED $b"; continue; }
    $BENCH/run1.sh $D/build/$b.full.elf $D/$b.full 1800 2>/dev/null || true
  done
  python3 $BENCH/collect.py $D
done
