#!/bin/sh -e
# mkimage.sh CONFIG OUTDIR NAME [BOOTOBJ] -- [cflags...] -- src.c...
# Builds the benchmark sources with the FIDES flags of CONFIG and links them on the platform.
. "$(dirname "$0")/env.sh"
CONFIG=$1; OUT=$2; NAME=$3; shift 3
BOOTOBJ=boot.o; if [ "$1" != "--" ]; then BOOTOBJ=$1; shift; fi
shift   # --
EXTRA=""; while [ "$1" != "--" ]; do EXTRA="$EXTRA $1"; shift; done; shift
L=$BENCH/lib; O=$OUT/obj.$NAME.$CONFIG; rm -rf $O; mkdir -p $O
FL=$(cfg_flags $CONFIG); LOG=$OUT/$NAME.$CONFIG.passlog; : > $LOG; echo "$EXTRA" > $OUT/$NAME.$CONFIG.cflags
i=0; OBJS=""
for s in "$@"; do
  i=$((i+1)); o=$O/$i.$(basename $s .c).o
  echo "## $s" >> $LOG
  $BIN/clang-11 $CF $FL $EXTRA -c $s -o $o 2>> $LOG || { echo "COMPILE FAILED: $s ($CONFIG)"; exit 1; }
  OBJS="$OBJS $o"
done
LINK="$BIN/ld.lld -T $L/link.x $L/start.o $L/fides_trap.o $L/fides_model.o $L/$BOOTOBJ $L/stubs.o $OBJS $L/fides_wrappers.o $L/dl.o $L/libnolibc.a"
# Link once, list the benchmark's globals for the end-of-run state dump, relink with the list appended at the end.
$LINK -o $O/stage1.elf
python3 $BENCH/gen_dumplist.py $O/stage1.elf $O/dumplist.S $L
$BIN/clang-11 --target=riscv64-unknown-elf -march=rv64g -mabi=lp64d -c $O/dumplist.S -o $O/dumplist.o
$LINK $O/dumplist.o -o $OUT/$NAME.$CONFIG.elf
cp $O/dumplist.S.names $OUT/$NAME.$CONFIG.names
$BIN/llvm-nm $O/stage1.elf | grep -v __dumplist > $O/nm1; $BIN/llvm-nm $OUT/$NAME.$CONFIG.elf | grep -v __dumplist > $O/nm2
cmp -s $O/nm1 $O/nm2 || { echo "DUMPLIST MOVED SYMBOLS: $NAME $CONFIG"; exit 1; }
