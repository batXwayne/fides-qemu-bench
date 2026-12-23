# Evaluation on QEMU: global-variable tagging and static check elision

This section reports how the two FIDES compiler features were tested without FIDES hardware:

1. **Global-variable tagging**: `-mllvm -enable-fides-globals` (`Fides.cpp`, `instrumentGlobals`), with
   the boot-time initialiser `fides_init_globals` and the shared index allocator `__fides_alloc_index`.
2. **Static check elision for globals**: `-mllvm -enable-fides-static-bounds` (`Fides.cpp`,
   `findStaticallySafe`).

Every number below comes from actual runs of two published benchmark suites, **Embench-IoT 1.0**
(18 programs) and **TACLeBench** (57 programs), compiled with the FIDES compiler and executed on
RISC-V under QEMU. No result was edited by hand. Section 8 lists the scripts that regenerate every table.

---

## 1. What QEMU can and cannot show

FIDES hardware was not available. Stock QEMU knows nothing about FIDES. It doesn't implement the
`hash` or `fidesval` instructions or the `fidesmetadatasz` CSR, and it can't dereference a tagged
pointer, whose bits 63:32 put it outside physical memory.

The test platform (section 2) closes this gap with a **software model of the FIDES extension** running
in QEMU's machine-mode trap handler. The model implements the documented semantics: `fidesval` checks
the cookie and the bounds; `hash` issues a cookie whose low 16 bits are non-zero; the CSR holds the
table base; a load or store through a tagged pointer is performed at the untagged address.

**What this shows:** that the compiler, the boot code and the runtime produce correct tagged pointers,
correct metadata and correct checks, and that programs behave exactly as they do without FIDES.

**What it can't show:** the hardware's own behaviour, timing or cycle counts. Instruction counts are
reported instead of time. The model *checks every tagged access* against its table entry; whether the
hardware does the same for plain loads and stores is an open question for the hardware team.

---

## 2. Test platform: FIDES on QEMU

All files are in `~/fides-test/bench/`.

### 2.1 Software model of the FIDES extension (`platform/fides_model.c`, `platform/trap.S`)

| QEMU trap | Model behaviour |
|---|---|
| illegal instruction `csrw 0x7fe` | Records the bounds-table base, as `startup_1.S` hands it to the hardware. |
| illegal instruction `hash rd, rs1` (opcode `0x0B`, funct3 2) | Generates a cookie (low 16 bits never 0), stores it at `rs1`, returns it in `rd`. |
| illegal instruction `fidesval rs2, rs1` (opcode `0x2B`, funct3 2) | Looks up the entry of pointer `rs1`. Passes if the cookie matches and `base ≤ addr < bound`; otherwise records a cookie or bounds violation. An untagged pointer (index 0) passes and is counted separately (index 0 reserved, commit `9103c5d`). |
| load/store access fault at a tagged address | **Shadow check:** verifies the whole access `[addr, addr+width)` against the entry (cookie and bounds), then performs it at the untagged address. Covers every RV64G integer and FP load/store width, sign/zero extension, negative offsets and misaligned addresses. |
| anything else (AMO on a tagged address, a fault on an *untagged* address, compressed instructions) | Fatal error, reported. |

A violation never stops the run. It is counted and its instruction is recorded, so a single run reports
everything.

### 2.2 Code under test (unmodified project code)

| Component | Source |
|---|---|
| Compiler | `clang-11`/`ld.lld` built from `llvm-project`, branch `fides-static-bounds`, commit `cc46538e5` |
| Boot initialiser | `fides_init_globals` and the record/relocation structures, extracted verbatim from `ocaml-boot-riscv/src/startup_2_org.c` |
| Index allocator and heap wrappers | `ocaml-freestanding-riscv/nolibc/fides_wrappers.c`, compiled with its real `-Werror` flags |
| libc | nolibc string/ctype functions and dlmalloc (`sysdeps_riscv.c`), uninstrumented, as in the real system |
| Linker-script section block | `fides_globals` / `fides_global_relocs`, extracted from `ocaml-boot-riscv/.../linker.x` |

Only three small pieces were written for the platform:
- stubs for the three stack-runtime functions, which don't exist yet (stack objects therefore stay untagged);
- `isxdigit`/`tolower`, missing from nolibc and needed by one benchmark;
- a minimal `math.h` that maps `sqrt`/`fabs` to the RV64G instructions.

### 2.3 What boot checks before the benchmark runs (`platform/boot.c`)

After `fides_init_globals`, boot verifies its output against the compiler's records:

- every slot holds `(index << 48) | base`, with temporal id 0;
- indices are ≥ 1 and unique;
- every table entry equals `(base << 32) | (base + size)` with cookie 0;
- every initialiser word listed in `fides_global_relocs` holds the slot's tagged pointer plus its addend;
- the CSR received the table address.

After `main` returns, boot reports the model's counters and a hash of the **final contents of every
global variable the benchmark defines** (section 2.6).

### 2.4 Instruction counting (`plugin/fidescount.c`)

The plugin is a QEMU TCG plugin, built against QEMU's plugin API v7. It counts the instructions the
program executes, **excluding the model's trap-handler code**. The result is the instruction count the
program would have on FIDES hardware, where each FIDES instruction or tagged access is one instruction.
It also counts executed `fidesval` instructions exactly, by encoding.

Embench is measured between its own `start_trigger`/`stop_trigger`, the region Embench defines;
TACLeBench is measured around `main()`. A per-block profile mode is used for the analysis in §6.3. Runs
are deterministic: repeated runs give identical counts.

### 2.5 Configurations

| Name | FIDES flags |
|---|---|
| `base` | none |
| `glob` | `-mllvm -enable-fides-globals` |
| `full` | `-mllvm -enable-fides-bounds-check -mllvm -enable-fides-globals` |
| `elide` | `full` + `-mllvm -enable-fides-static-bounds` |

Fault-injection runs use `full` with a boot that corrupts the metadata of every tagged global after
verifying it: **injection 1** gives it a wrong cookie (`0xbeef`), **injection 2** shrinks it to zero size.

### 2.6 Oracles (how "correct" is decided)

| Oracle | What it shows |
|---|---|
| The benchmark's own self-check (`main` returns 0) | Program output is correct. |
| Final state of every global equals `base`, global by global | Instrumentation did not change any computed data. Pointer-like words (low 32 bits inside RAM) are masked in every configuration, because object addresses differ between builds; the number masked is reported. |
| Static: eligible globals in the front-end IR == globals the pass tagged; ELF records match the symbol table | The pass tags exactly the globals it should, with the right address and size. |
| Boot verification (§2.3) | The real boot code fills every slot, entry and relocation correctly. |
| Shadow check of every tagged load/store | Every access through a tagged pointer stays inside its object. |
| Every executed `fidesval` passes | No false positives. |
| Fault injection | Every executed check and tagged access uses the global's metadata, and fires when that metadata is wrong. |

### 2.7 Validation of the platform itself

Before any benchmark, a self-test (`platform/selftest.c`) checks 21 known answers. It covers every
load/store width (signed and unsigned, integer and FP), misaligned accesses, negative offsets, `hash`,
and `fidesval` on in-bounds, out-of-bounds, wrong-cookie and untagged pointers. It uses the compiler's
own `fidesval`/`hash` mnemonics, so the backend encoding is checked against the model too. **All 21
pass.**

The self-test found one real bug in the model (sign handling of store offsets), which was fixed before
any benchmark ran. The plugin's `fidesval`/`hash` counts matched the self-test exactly (6 and 1).

---

## 3. Environment and toolchain

| Item | Version |
|---|---|
| Host | Apple M1, macOS 27.0.1 (arm64) |
| Emulator | QEMU 11.1.2 (Homebrew), `qemu-system-riscv64 -machine virt -bios none -m 256M`, machine mode, no paging |
| Target ISA / ABI | RV64G (`-march=rv64g -mabi=lp64d`), no compressed instructions, `-mcmodel=medany` |
| Compiler | clang 11.1.0 + LLD 11.1.0, `llvm-project` branch `fides-static-bounds` @ `cc46538e5` (the pass object was built from this exact source: `Fides.cpp` unchanged since the build, `git status` clean) |
| Compile flags (all code) | `-O2 -fno-common -ffreestanding -nostdinc`, linker relaxation off (LLD 11 has no RISC-V relaxation) |
| Runtime repos | `ocaml-freestanding-riscv` `fides-globals` @ `aba434f`; `ocaml-boot-riscv` `fides-globals` @ `2d51628` |
| Benchmark suites | Embench-IoT tag `embench-1.0` (commit `0466a18`, GPL-3.0); TACLeBench `master` (commit `c6a0d73`) |
| Host tools | Apple clang 21.0.0 (plugin), Python 3.14.2, Perl 5.34.1 (timeouts) |
| Memory layout | image at `0x80000000`, bounds table 64 K entries (1 MiB) in `.bss`, 16 MiB heap, 1 MiB stack |

---

## 4. Benchmark suites

**Embench-IoT 1.0.** This is the standard RISC-V embedded benchmark suite. Each program verifies its own
result. It ran bare-metal with `CPU_MHZ = 1` (Embench's reference setting) through a board file whose
start/stop triggers emit the plugin's marker instructions. **18 of 19 programs ran.** `cubic` was left
out: it needs `acos`, `atan`, `cos`, `pow` and 128-bit `long double`, and nolibc has no libm. Writing
transcendental functions for the test could have changed its results.

**TACLeBench.** This is a WCET benchmark collection that keeps its data in global variables by design and
needs no libc. Pass criterion as in its own `checkBenchmark.sh`: `main` returns 0. **All 57 single-core
programs ran** (kernel 29, sequential 23, app 2, test 3). The 3 programs in `parallel/` are multi-core
and were not run.

No benchmark source was modified.

---

## 5. Part 1: global-variable tagging

### 5.1 Summary

| Check | Embench-IoT (18 programs) | TACLeBench (57 programs) |
|---|---|---|
| Self-check passes in `base` / `glob` / `full` / `elide` | 18 / 18 / 18 / 18 | 57 / 57 / 57 / 57 |
| Eligible globals in the IR = globals tagged by the pass | 108 = 108 (0 missing, 0 extra) | 3007 = 3007 (0 missing, 0 extra) |
| ELF records with correct slot symbol / in a data section | 108 / 108 | 3007 / 3007 |
| Records whose named symbol matches address and size exactly | 93 / 93 (the other 15 are string literals with no symbol) | 333 / 333 (the other 2674 are string literals) |
| Boot: incorrect slots or table entries | 0 of 108 | 0 of 3007 |
| Boot: incorrect relocated initialiser words | 0 of 7 | 0 of 2969 |
| Tagged globals actually accessed through their tag | 105 of 108 | 2974 of 3007 |
| Tagged loads + stores executed (`glob`) | 7,207,019 | 84,259,810 |
| Final state of every global identical to `base` | STATE_EMBENCH | STATE_TACLE |
| Fault injection: violations = checks / accesses of the clean run | exact, all 18 | exact, all 57 |
| Shadow-check violations | 555, all from nolibc `strlen` (§5.4) | 102, all real out-of-bounds accesses in the benchmarks (§5.4) |

### 5.2 Static check: the pass tags exactly the right globals

For every translation unit, the globals the pass should tag were computed independently from the
front-end IR, which is the pass's input. They are compared with the globals the pass reported tagging.
Each record in the linked ELF is then checked against the symbol table: its slot must be a
`__fides_slot_<name>` symbol, and its base address and size must equal those of the symbol `<name>`.
Script: `check_static.py`.

Embench-IoT:

{{embench.static}}

TACLeBench (per-program rows in Appendix A):

{{tacle.static.total}}

### 5.3 Run-time results

Embench-IoT, verification per configuration, boot checks and tagged accesses:

{{embench.tag}}

In `full`, *untagged* checks are checks on stack objects (untagged until the stack runtime exists) and
on libc-owned data; they pass through index 0.

TACLeBench totals (per-program rows in Appendix A):

{{tacle.tag.total}}

**Final state of every global.** For each program, the final bytes of every global variable it defines
are compared between `base` and each FIDES configuration (script: `compare_ptr.py`).
- Globals that LLVM's GlobalOpt split into pieces in one build (e.g. `pm_log_coeff.0`…`.15`) are
  reassembled in order before comparing.
- A word holding a pointer (at any 4-byte-aligned offset) differs between builds by design. Each such
  pointer is resolved to *(object, offset)* in its own image, and two pointers are equal only if they
  resolve to the same target. String literals have no symbol and are identified by their contents. Code
  pointers resolve to their function. An address at the end of an object may mean the end of that object
  or the start of the next, and either counts as a match.

Embench-IoT:

{{embench.state}}

TACLeBench totals (per-program rows in Appendix A):

{{tacle.state.total}}

"Globals only in instrumented builds" are static pointers whose initial value points at a tagged
global. In `base` the optimiser deletes them as never written. With tagging, their relocation record
takes their address and keeps them alive. They add a global; they don't change any data.

**Fault injection.** In `full`, boot corrupts the metadata of every tagged global after verifying it.
If the checks really guard the accesses to tagged globals, every check executed on a tagged pointer
must now fail, and so must every tagged access.

Embench-IoT:

{{embench.inject}}

TACLeBench totals (per-program rows in Appendix A):

{{tacle.inject.total}}

The match is exact for all 75 programs. Every executed check and every tagged access used the tagged
global's metadata, and each fires when that metadata is wrong. Every program ran to completion.

### 5.4 Findings

**1. nolibc's `strlen` reads past the end of strings (Embench `slre`, 555 violations).** All 555 come
from one instruction, `strlen+0x70` (`ld a4, 8(a1)`). nolibc's `strlen` reads 8-byte words and so reads
up to 7 bytes past the end of string objects. The table sizes are right: for example, the entry for
`text` covers exactly its 46 bytes, as in the symbol table. On hardware that checks only at `fidesval`
this is harmless. If the hardware checks every tagged load over its full width, the libc's word-at-a-time
string routines will trap.

**2. Genuine out-of-bounds accesses in TACLeBench, detected by the checks.**

| Program | Access | Cause | Detected by |
|---|---|---|---|
| `epic` | `epic_reflect1` reads and writes `epic_filtertemp[15]` and `[16]` of a 15-element array, 40 times per run | The reflection index `abs(y_base - abs(y_edge)) + abs(x_base - abs(x_edge))` exceeds the filter size at some image edges | `fidesval` (40 bounds violations in `full`/`elide`), shadow check on load and store |
| `rijndael_enc` | `*(unsigned long *)r = …` writes 8 bytes into `static char r[4]`; `word_in(in_key + 28)` reads 8 bytes from a 32-byte key | `typedef unsigned long word; /* must be a 32-bit storage unit */`, but `long` is 64-bit on RV64 (LP64) | shadow check |
| `rijndael_dec` | `word_in(in_key + 28)` reads 4 bytes past `rijndael_dec_key[32]` | same | shadow check |

The `epic` bug is present on any target; the `rijndael` ones are 64-bit portability bugs in a suite
written for 32-bit processors. All the programs still "pass": their checksums don't cover the
corrupted bytes, and the model performs the access and continues.

**3. Tagged globals never accessed.** 3 of 108 (Embench) and 33 of 3007 (TACLeBench) tagged globals are
never touched at run time.
- **Embench:** `qrduino`'s `vpat` is read only for QR versions ≥ 7. In `slre`, the `metacharacters`
  string is read only after a backslash, and none of the benchmark's four regexes contains one. In
  `nettle-sha256`, `"sha256"` is a hash-descriptor name the benchmark never reads.
- **TACLeBench:** 20 of the 33 are referenced by code on paths the inputs don't take (maths-library
  constant tables such as `npio2_hw`/`atanhi`, `rijndael_enc_im_tab`, ADPCM tables for other code
  sizes, unused `powerwindow` input channels). The other 13 have no remaining code reference after
  optimisation.

**4. `aha-mont64` and some TACLeBench kernels define no aggregate globals.** Their IR has no eligible
global, so nothing is tagged. This is correct.

### 5.5 Problems found and fixed during testing

None of these involved the FIDES implementation; all were in the test infrastructure, and each was
fixed and the affected runs repeated before any result was recorded.

| Problem | How it showed up | Fix |
|---|---|---|
| Model decoded negative store offsets as large positive ones (`int32`/`uint32` mix) | Platform self-test | Cast fixed; self-test passes |
| State hash depended on each object's absolute alignment | `qrduino`'s `g0exp` "differed" though its bytes were identical | Hash windows taken relative to the object start |
| Pointers stored at 4-byte offsets (TACLeBench simulated heaps) were not masked | `anagram`/`audiobeam` heaps "differed" only in pointer bytes | Replaced masking with pointer resolution (`compare_ptr.py`) |
| Resolver knew only data symbols, and treated one-past-the-end pointers as unresolvable | `nettle-sha256`/`picojpeg` function pointers and `huffbench`'s `heap_end` "differed" | Functions added; an end-of-object address may resolve to the end of X or the start of the next object |
| Static checker keyed symbols by name; local names repeat across files | 2 records "without slot symbol", 1 size "mismatch" (`bitcount_bits`, two `static` arrays) | Symbols indexed by address and by all same-named entries |
| Fault-injection table counted only passing checks | `epic` off by exactly its 40 genuine violations | Compare all checks on tagged pointers |


---

## 6. Part 2: static check elision for globals

### 6.1 Correctness

`elide` was run on all 75 programs alongside `full`, with the same oracles:
- the self-checks pass (18/18 and 57/57);
- the final state of every global equals `base`;
- no `fidesval` fails apart from the genuine `epic` bug, which `elide` still detects at the same
  instruction, the same 40 times;
- the shadow violations are identical to `full`.

In `full`, every access goes through a tagged pointer and is shadow-checked, including the accesses
`elide` later leaves unchecked. None of the shadow violations in `full` is at an access whose check
`elide` removes:
- the `epic` access is still checked in `elide`;
- the `rijndael` accesses go through a function argument, or are an 8-byte store into a 4-byte array,
  and the proof rejects both.

### 6.2 Effect

Columns:
- **Proved safe (IR):** accesses the pass proved, counted on the unoptimised IR. This includes accesses
  to scalar globals and accesses later removed by the optimiser.
- **`fidesval` static:** `fidesval` instructions in the final binary.
- **`fidesval` executed** and **instructions:** counted by the plugin in the measured region. Overhead
  is relative to `base`.

Embench-IoT (region between `start_trigger` and `stop_trigger`):

{{embench.elide}}

TACLeBench (region around `main`), programs where elision removed at least one executed check, plus
the total (all rows in Appendix A):

{{tacle.elide.top}}

**Summary.**

| | Embench-IoT | TACLeBench |
|---|---|---|
| `fidesval` in binaries | 6251 → 5054 (−19.1%) | 14730 → 14202 (−3.6%) |
| `fidesval` executed | 11,694,676 → 10,608,091 (−9.3%) | 125,061,832 → 124,881,327 (−0.14%) |
| Instruction overhead vs `base` | +80.6% → +78.2% | +66.3% → +66.3% |
| Best program | `statemate`: all executed checks removed, overhead +24.8% → +1.4%; `nsichneu`: all removed, +45.8% → +14.8% | `statemate`: 98.4% removed, +33.5% → +10.3%; `cjpeg_wrbmp` 40%; `isqrt` 33% |

The elision is decisive in programs that work on **fixed fields of global state**: the two
state-machine programs (`statemate`, `nsichneu`), and code that addresses global buffers at constant
offsets. It does almost nothing where hot accesses **index** global arrays with variables (`crc32`'s
table, `matmult`'s matrices, `dijkstra`, `mpeg2`), because those offsets aren't compile-time constants.

### 6.3 Regression analysis: the raw-address path

Two programs execute *more* instructions with elision: Embench `picojpeg` (+84,078, +1.1%) and
TACLeBench `powerwindow` (+3). A per-block execution profile of `picojpeg` (plugin `prof=` mode,
`profile.py`, `opmix.py`, run on the same binaries as the tables) attributes the increase to one
function. The profile covers the whole run (boot, Embench's warm-up and the measured region):

| function | executed, `full` | executed, `elide` | difference |
|---|---|---|---|
| `decodeNextMCU` | 9,643,277 | 9,793,245 | +149,968 |
| every other function | | | ≤ 0 |

Executed instruction mix in `decodeNextMCU`: `addi` +156,744; `mv` −2,912; `sd` −2,520; `fidesval` −2,352.

In this function the slot is still loaded for the non-provable accesses. The provable accesses switch to
the global's raw address, which the compiler recomputes with `addi` in hot paths; in `full` the same
accesses reuse the register holding the tagged pointer, with the offset folded into the load or store.
**The raw-address path pays off only when it removes the function's slot load entirely.**

A refinement follows directly, and is left as future work: use the raw address only if every use of the
global in the function is provable; otherwise keep the tagged pointer and drop only the check.


---

## 7. Limitations

- **Not hardware.** The model follows the documented semantics of `hash`, `fidesval` and the CSR; it
  doesn't reproduce hardware timing. Results are instruction counts, not cycles.
- **Shadow checks are stricter than what is known about the hardware.** The model checks every tagged
  load/store over its full width. If the hardware checks only at `fidesval`, the `strlen` finding
  (§5.4) has no effect on hardware.
- **Stack objects are untagged.** The stack runtime doesn't exist; its three functions are stubs that
  return the raw pointer. Checks on stack pointers therefore go through index 0, and are counted as
  "untagged".
- **Index 0 passes `fidesval`.** This follows the temporary reservation in commit `9103c5d`.
- **Coverage is limited by the inputs.** Each benchmark exercises one input. Three tagged globals are
  never touched by the Embench inputs, and §5.4 explains each.
- **Excluded programs:** Embench `cubic` (needs libm) and TACLeBench `parallel/*` (multi-core).

---

## 8. Reproducing

```bash
~/fides-test/bench/run_all.sh
```

This rebuilds the plugin and the platform, runs the self-test, both suites in all four configurations,
the fault injection and the full byte dumps. It then regenerates every table and this document
(`results/FIDES_QEMU_EVALUATION.md`, from `report_template.md` via `make_report.py`). It takes about
45 minutes on an M1. Measurements are deterministic: a rerun from scratch reproduces every number.

---

## Appendix A. Per-program results, TACLeBench

### A.1 Static check

{{tacle.static}}

### A.2 Verification, boot and tagged accesses

{{tacle.tag}}

### A.3 Final state

{{tacle.state}}

### A.4 Fault injection

{{tacle.inject}}

### A.5 Check elision

{{tacle.elide}}
