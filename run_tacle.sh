#!/bin/sh
# run_tacle.sh RESULTDIR CONFIG... : build and run every single-core TACLeBench program in each config.
. "$(dirname "$0")/env.sh"
R=$1; shift; mkdir -p $R
LIST=$(cd $BENCH/suites/tacle-bench/bench && ls -d kernel/* sequential/* app/* test/*)
for c in "$@"; do
  for gb in $LIST; do
    n=$(echo $gb | tr / _)
    if $BENCH/tacle_build.sh $c $R/build $gb > $R/$n.$c.build 2>&1; then
      $BENCH/run1.sh $R/build/$n.$c.elf $R/$n.$c 1800 2>/dev/null || true
      printf "%-32s %-6s %s\n" $n $c "$(grep -E 'main_rc|FATAL|DID NOT' $R/$n.$c.log | tr '\n' ' ')"
    else printf "%-32s %-6s BUILD FAILED\n" $n $c; fi
  done
done
python3 $BENCH/collect.py $R
