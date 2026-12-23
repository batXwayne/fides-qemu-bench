#!/bin/sh
# run_embench.sh RESULTDIR CONFIG... : build and run every usable Embench-IoT 1.0 program in each config.
. "$(dirname "$0")/env.sh"
R=$1; shift; mkdir -p $R
EXCLUDE="cubic"   # needs acos/atan/cos/pow and 128-bit long double; nolibc has no libm
for c in "$@"; do
  for b in $(ls $BENCH/suites/embench-iot/src); do
    case " $EXCLUDE " in *" $b "*) continue ;; esac
    if $BENCH/embench_build.sh $c $R/build $b > $R/$b.$c.build 2>&1; then
      $BENCH/run1.sh $R/build/$b.$c.elf $R/$b.$c 1800 2>/dev/null || true
      printf "%-16s %-6s %s\n" $b $c "$(grep -E 'main_rc|FATAL' $R/$b.$c.log | tr '\n' ' ')"
    else printf "%-16s %-6s BUILD FAILED\n" $b $c; fi
  done
done
python3 $BENCH/collect.py $R
