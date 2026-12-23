# FIDES on QEMU: evaluation platform

This repository reproduces the evaluation in Chapter 5 of the MTP Phase I report
*Enforcing Memory Safety for Mixed OCaml–C Programs with FIDES*. It runs Embench-IoT 1.0 and
TACLeBench on 64-bit RISC-V under QEMU, with a software model of the FIDES extension, in four
configurations (`base`, `glob`, `full`, `elide`), and writes every result table as Markdown.

## What is in here

| Path | What it is |
|---|---|
| `platform/fides_model.c`, `platform/trap.S` | Software model of the FIDES instructions (runs as the trap handler) |
| `platform/boot.c`, `start.S`, `stubs.c`, `extras.c` | Bare-metal boot, boot-time verification of the table, fault injection, final-state dumps |
| `platform/selftest.c` | Self-test of the model; run first by `run_all.sh` |
| `plugin/fidescount.c` | QEMU plugin that counts guest instructions, `fidesval` and memory accesses, excluding the model |
| `embench-board/` | Embench board-support files for this platform |
| `*.sh` | Build and run scripts; `run_all.sh` does everything |
| `*.py` | Result collection and table generation |

## Requirements

| Component | Version used for the report |
|---|---|
| FIDES LLVM 11 | [`mirage-shakti-iitm/llvm-project`](https://github.com/mirage-shakti-iitm/llvm-project), branch `fides-static-bounds`, commit `cc46538e5` |
| `ocaml-boot-riscv` | [`mirage-shakti-iitm/ocaml-boot-riscv`](https://github.com/mirage-shakti-iitm/ocaml-boot-riscv), commit `2d51628` |
| `ocaml-freestanding-riscv` | [`mirage-shakti-iitm/ocaml-freestanding-riscv`](https://github.com/mirage-shakti-iitm/ocaml-freestanding-riscv), commit `aba434f` |
| QEMU | 11.1.2, with plugin support and its `qemu-plugin.h` installed |
| Embench-IoT | [`embench/embench-iot`](https://github.com/embench/embench-iot), tag `embench-1.0`, commit `0466a18` |
| TACLeBench | [`tacle/tacle-bench`](https://github.com/tacle/tacle-bench), commit `c6a0d73` |
| Host | A C compiler, `pkg-config` and glib (for the plugin), Python 3, Perl, POSIX `sh` |

The report's numbers were produced on macOS (Apple Silicon). Linux should also work: the plugin is built
as a `.so` there (see `build_plugin.sh`).

## Setup

```sh
git clone <this repository> fides-qemu-bench && cd fides-qemu-bench

# Benchmark suites, at the revisions used in the report
mkdir -p suites
git clone https://github.com/embench/embench-iot suites/embench-iot
git -C suites/embench-iot checkout 0466a18
git clone https://github.com/tacle/tacle-bench suites/tacle-bench
git -C suites/tacle-bench checkout c6a0d73

# The two runtime repositories, in one directory named by REPO (default: ./repo)
mkdir -p repo
git clone https://github.com/mirage-shakti-iitm/ocaml-boot-riscv repo/ocaml-boot-riscv
git -C repo/ocaml-boot-riscv checkout 2d51628
git clone https://github.com/mirage-shakti-iitm/ocaml-freestanding-riscv repo/ocaml-freestanding-riscv
git -C repo/ocaml-freestanding-riscv checkout aba434f
```

Build the FIDES LLVM (commit `cc46538e5`) with the RISC-V target, then point the scripts at it:

```sh
export BIN=/path/to/llvm-build/bin                    # must contain clang-11, ld.lld, llvm-nm, llvm-objdump, llvm-ar
export QEMU=/path/to/qemu-system-riscv64              # optional if it is on PATH
export QEMU_INCLUDE=/path/to/dir/with/qemu-plugin.h   # optional; default is <QEMU prefix>/include
```

All settings live in `env.sh`; any of them can be overridden from the environment.

## Running

```sh
./run_all.sh
```

This builds the plugin and the platform, runs the model self-test, builds and runs every program in
all four configurations, runs the two fault injections and the final-state comparison, and writes the
tables. A full run took about 46 minutes on an Apple M-series laptop. It deletes and recreates
`results/`.

## Where each table of the report comes from

| Report | File(s) under `results/` |
|---|---|
| Table 5.3 (global-object protection) | `embench.tag.md`, `tacle.tag.md`, `embench.static.md`, `tacle.static.md` |
| Fault injection (§5.3.2) | `embench.inject.md`, `tacle.inject.md` |
| Final-state comparison (§5.3.1) | `embench.state.md`, `tacle.state.md` |
| Table 5.5 and Table 5.7 (elision) | `embench.elide.md`, `tacle.elide.md` |
| All of the above for one suite | `embench.md`, `tacle.md` |

Raw per-run output is kept next to them: `<suite>/<program>.<config>.log` (UART output, including
the `FIDES-KV` totals and the first violations) and `.cnt` (plugin counts).

## Smaller runs

```sh
./build_plugin.sh && ./build_lib.sh
./run_embench.sh out/embench base full        # one suite, chosen configurations
./tacle_build.sh full out/build sequential/epic && ./run1.sh out/build/sequential_epic.full.elf out/epic
```

## Notes

- Instruction counts in the report are taken over Embench's measured region (`roi_*` in the `.cnt`
  files) and around `main` for TACLeBench (`main_*`). These are identical from run to run. The
  `total_prog` line also counts boot and UART polling and varies by a few thousand instructions; no
  table uses it.
- The model records a failed check and lets the program continue, so one run counts every violation.
  See Chapter 5 of the report for what the model checks and how it differs from the hardware.
- `cubic` from Embench is excluded: it needs libm functions and 128-bit `long double`.
