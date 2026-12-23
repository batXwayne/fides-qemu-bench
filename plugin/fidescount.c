// QEMU TCG plugin: count instructions the guest program executes, as FIDES hardware would see them.
// Instructions inside [lo, hi) belong to the software FIDES model (trap handler) and are counted apart.
// Two marker NOPs (slti x0,x0,0x7a1 / 0x7a2) bracket the measured region (Embench start/stop_trigger).
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <qemu-plugin.h>

QEMU_PLUGIN_EXPORT int qemu_plugin_version = QEMU_PLUGIN_VERSION;

typedef struct { uint64_t prog, model, val, hash, mem; } Cnt;
static struct qemu_plugin_scoreboard *sb;
static qemu_plugin_u64 c_prog, c_model, c_val, c_hash, c_mem;
static uint64_t lo, hi;
static Cnt at_start, at_stop, at_mstart, at_mstop; static int seen_start, seen_stop, seen_mstart, seen_mstop;
static const char *out = "fidescount.txt";
/* prof=FILE: per translation-block execution counts (vaddr, insns, executions), for per-function profiles. */
static const char *prof;
typedef struct TBP { uint64_t va; uint64_t n; uint64_t count; struct TBP *next; } TBP;
static TBP *tbps;
static void on_tb(unsigned int vcpu, void *ud) { ((TBP *)ud)->count++; }

#define START_MARK 0x7a102013u
#define STOP_MARK  0x7a202013u
#define MAIN_START 0x7a302013u   /* boot: around main() */
#define MAIN_STOP  0x7a402013u

static Cnt snap(void) {
  Cnt c = { qemu_plugin_u64_sum(c_prog), qemu_plugin_u64_sum(c_model), qemu_plugin_u64_sum(c_val),
            qemu_plugin_u64_sum(c_hash), qemu_plugin_u64_sum(c_mem) };
  return c;
}
static void on_mark(unsigned int vcpu, void *ud) {
  switch ((uintptr_t)ud) {
  case 1: at_start = snap(); seen_start++; break;
  case 2: at_stop = snap(); seen_stop++; break;
  case 3: at_mstart = snap(); seen_mstart++; break;
  default: at_mstop = snap(); seen_mstop++; break;
  }
}
static int is_mem(uint32_t i) {            // RV64G loads/stores/FP loads/stores/AMO
  uint32_t op = i & 0x7f;
  return op == 0x03 || op == 0x23 || op == 0x07 || op == 0x27 || op == 0x2f;
}
static void tb_trans(struct qemu_plugin_tb *tb, void *ud) {
  size_t n = qemu_plugin_tb_n_insns(tb);
  if (prof) {
    TBP *t = calloc(1, sizeof *t); t->va = qemu_plugin_tb_vaddr(tb); t->n = n; t->next = tbps; tbps = t;
    qemu_plugin_register_vcpu_tb_exec_cb(tb, on_tb, QEMU_PLUGIN_CB_NO_REGS, t);
  }
  for (size_t k = 0; k < n; k++) {
    struct qemu_plugin_insn *in = qemu_plugin_tb_get_insn(tb, k);
    uint64_t pc = qemu_plugin_insn_vaddr(in);
    uint32_t w = 0; qemu_plugin_insn_data(in, &w, sizeof w);
    if (pc >= lo && pc < hi) { qemu_plugin_register_vcpu_insn_exec_inline_per_vcpu(in, QEMU_PLUGIN_INLINE_ADD_U64, c_model, 1); continue; }
    qemu_plugin_register_vcpu_insn_exec_inline_per_vcpu(in, QEMU_PLUGIN_INLINE_ADD_U64, c_prog, 1);
    if ((w & 0x707f) == 0x202b) qemu_plugin_register_vcpu_insn_exec_inline_per_vcpu(in, QEMU_PLUGIN_INLINE_ADD_U64, c_val, 1);
    if ((w & 0x707f) == 0x200b) qemu_plugin_register_vcpu_insn_exec_inline_per_vcpu(in, QEMU_PLUGIN_INLINE_ADD_U64, c_hash, 1);
    if (is_mem(w)) qemu_plugin_register_vcpu_insn_exec_inline_per_vcpu(in, QEMU_PLUGIN_INLINE_ADD_U64, c_mem, 1);
    if (w == START_MARK || w == STOP_MARK || w == MAIN_START || w == MAIN_STOP)
      qemu_plugin_register_vcpu_insn_exec_cb(in, on_mark, QEMU_PLUGIN_CB_NO_REGS,
        (void *)(uintptr_t)(w == START_MARK ? 1 : w == STOP_MARK ? 2 : w == MAIN_START ? 3 : 4));
  }
}
static void at_exit(void *p) {
  Cnt t = snap();
  FILE *f = fopen(out, "w"); if (!f) return;
  fprintf(f, "total_prog %" PRIu64 "\ntotal_model %" PRIu64 "\ntotal_fidesval %" PRIu64 "\ntotal_hash %" PRIu64 "\ntotal_mem %" PRIu64 "\n",
          t.prog, t.model, t.val, t.hash, t.mem);
  if (seen_start == 1 && seen_stop == 1)
    fprintf(f, "roi_prog %" PRIu64 "\nroi_fidesval %" PRIu64 "\nroi_mem %" PRIu64 "\nroi_model %" PRIu64 "\n",
            at_stop.prog - at_start.prog, at_stop.val - at_start.val, at_stop.mem - at_start.mem, at_stop.model - at_start.model);
  else fprintf(f, "roi_markers start=%d stop=%d\n", seen_start, seen_stop);
  if (seen_mstart == 1 && seen_mstop == 1)
    fprintf(f, "main_prog %" PRIu64 "\nmain_fidesval %" PRIu64 "\nmain_mem %" PRIu64 "\nmain_model %" PRIu64 "\n",
            at_mstop.prog - at_mstart.prog, at_mstop.val - at_mstart.val, at_mstop.mem - at_mstart.mem, at_mstop.model - at_mstart.model);
  fclose(f);
  if (prof && (f = fopen(prof, "w"))) {
    for (TBP *t = tbps; t; t = t->next) if (t->count) fprintf(f, "%" PRIx64 " %" PRIu64 " %" PRIu64 "\n", t->va, t->n, t->count);
    fclose(f);
  }
}
QEMU_PLUGIN_EXPORT int qemu_plugin_install(qemu_plugin_id_t id, const qemu_info_t *info, int argc, char **argv) {
  for (int i = 0; i < argc; i++) {
    if (!strncmp(argv[i], "lo=", 3)) lo = strtoull(argv[i] + 3, 0, 0);
    else if (!strncmp(argv[i], "hi=", 3)) hi = strtoull(argv[i] + 3, 0, 0);
    else if (!strncmp(argv[i], "out=", 4)) out = argv[i] + 4;
    else if (!strncmp(argv[i], "prof=", 5)) prof = argv[i] + 5;
  }
  sb = qemu_plugin_scoreboard_new(sizeof(Cnt));
  c_prog = qemu_plugin_scoreboard_u64_in_struct(sb, Cnt, prog);
  c_model = qemu_plugin_scoreboard_u64_in_struct(sb, Cnt, model);
  c_val = qemu_plugin_scoreboard_u64_in_struct(sb, Cnt, val);
  c_hash = qemu_plugin_scoreboard_u64_in_struct(sb, Cnt, hash);
  c_mem = qemu_plugin_scoreboard_u64_in_struct(sb, Cnt, mem);
  qemu_plugin_register_vcpu_tb_trans_cb(id, tb_trans, NULL);
  qemu_plugin_register_atexit_cb(id, at_exit, NULL);
  return 0;
}
