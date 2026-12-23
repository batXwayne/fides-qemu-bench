#!/bin/sh -e
# Reproduce the whole FIDES-on-QEMU evaluation: platform self-test, Embench-IoT 1.0 and TACLeBench,
# four configurations each, fault injection, static checks, and all result tables (results/*.md).
cd "$(dirname "$0")"; . ./env.sh
./build_plugin.sh
./build_lib.sh
rm -rf results; mkdir -p results/selftest
./mkimage.sh base results/selftest selftest -- -- platform/selftest.c
./run1.sh results/selftest/selftest.base.elf results/selftest/selftest 120
grep -q "SELFTEST: all checks passed" results/selftest/selftest.log
./run_embench.sh results/embench base glob full elide
./run_inject.sh results/embench
./run_tacle.sh results/tacle base glob full elide
./run_inject_tacle.sh results/tacle
./run_hex.sh results/hex
for s in embench tacle; do
  W=roi; [ $s = tacle ] && W=main
  B=$(cd results/$s && ls *.base.log | sed 's/\.base\.log$//')
  { python3 summarize.py results/$s tag; echo; python3 check_static.py results/$s $s $B; echo
    python3 compare_ptr.py results/hex/$s $B; echo; python3 inject_table.py results/$s; echo
    python3 elide_table.py results/$s $W; } > results/$s.md
done
for s in embench tacle; do
  W=roi; [ $s = tacle ] && W=main
  B=$(cd results/$s && ls *.base.log | sed 's/\.base\.log$//')
  python3 summarize.py results/$s tag > results/$s.tag.md
  python3 check_static.py results/$s $s $B > results/$s.static.md
  python3 compare_ptr.py results/hex/$s $B > results/$s.state.md
  python3 inject_table.py results/$s > results/$s.inject.md
  python3 elide_table.py results/$s $W > results/$s.elide.md
done
python3 make_report.py results/FIDES_QEMU_EVALUATION.md
echo "done: results/FIDES_QEMU_EVALUATION.md"
