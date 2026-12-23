#!/bin/sh
# run1.sh ELF OUTPREFIX [TIMEOUT]: boot ELF on QEMU with the counting plugin; UART -> OUTPREFIX.log, counts -> OUTPREFIX.cnt
. "$(dirname "$0")/env.sh"
ELF=$1; OUTP=$2; T=${3:-900}
LO=$($BIN/llvm-nm $ELF | awk '$3=="__model_start"{print "0x"$1}'); HI=$($BIN/llvm-nm $ELF | awk '$3=="__model_end"{print "0x"$1}')
rm -f $OUTP.cnt
perl -e 'alarm shift @ARGV; exec @ARGV' $T $QEMU -machine virt -bios none -kernel $ELF -nographic -no-reboot -m 256M \
  -plugin file=$PLUGIN,lo=$LO,hi=$HI,out=$OUTP.cnt > $OUTP.log 2>&1 < /dev/null
grep -q "FIDES-KV-END" $OUTP.log || { echo "RUN DID NOT COMPLETE: $ELF"; exit 1; }
