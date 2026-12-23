# Shared settings for the FIDES-on-QEMU benchmark platform; override any of these from the environment.
BENCH=${BENCH:-$(cd "$(dirname "$0")" && pwd)}
REPO=${REPO:-$BENCH/repo}   # holds the ocaml-boot-riscv and ocaml-freestanding-riscv clones
BIN=${BIN:-$(dirname "$(command -v clang-11 2>/dev/null || echo /missing/clang-11)")}   # FIDES LLVM build
QEMU=${QEMU:-$(command -v qemu-system-riscv64 2>/dev/null || echo qemu-system-riscv64)}
[ -x "$BIN/clang-11" ] || { echo "env.sh: set BIN to the bin/ directory of the FIDES LLVM build" >&2; exit 2; }
export BIN   # the Python scripts call llvm-nm and llvm-objdump from here
case "$(uname -s)" in Darwin) PLUGIN=$BENCH/plugin/libfidescount.dylib ;; *) PLUGIN=$BENCH/plugin/libfidescount.so ;; esac
NL="$REPO/ocaml-freestanding-riscv/nolibc"
BOOT="$REPO/ocaml-boot-riscv"
RES=$($BIN/clang-11 -print-resource-dir)
# Every C file, instrumented or not, is built the same way; only FIDES flags differ.
CF="--target=riscv64-unknown-elf -march=rv64g -mabi=lp64d -mcmodel=medany -O2 -fno-common -ffreestanding -nostdinc -isystem $RES/include -isystem $BENCH/platform/include -isystem $NL/include -Xclang -target-feature -Xclang -relax"
cfg_flags() {
  case "$1" in
    base)  echo "" ;;
    glob)  echo "-mllvm -enable-fides-globals" ;;
    full)  echo "-mllvm -enable-fides-bounds-check -mllvm -enable-fides-globals" ;;
    elide) echo "-mllvm -enable-fides-bounds-check -mllvm -enable-fides-globals -mllvm -enable-fides-static-bounds" ;;
    *) echo "unknown config $1" >&2; exit 2 ;;
  esac
}
