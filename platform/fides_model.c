/* Software model of the FIDES ISA extension, run from QEMU's machine-mode trap handler.
   Stock QEMU traps on everything FIDES adds; this file gives each trap the FIDES meaning:
     - csrw 0x7fe (fidesmetadatasz): records the bounds-table base, as the hardware does.
     - hash rd, rs1: makes a fresh cookie (low 16 bits never 0), stores it at rs1, returns it in rd.
     - fidesval rs2, rs1: checks pointer rs1 against its table entry (cookie, then base <= addr < bound).
     - load/store through a tagged pointer (bits 63:32 set, so outside RAM -> access fault):
       checks the whole access [addr, addr+width) against the entry, then performs it untagged.
   Violations are counted and the first ones logged; execution continues so a run reports everything.
   Assumption (index 0 reserved, commit 9103c5d): an untagged pointer passes fidesval. */
#include <stdint.h>

#define UART0 0x10000000UL

struct fides_model_stats {
	uint64_t csr_writes, hash;
	uint64_t val_untagged, val_ok, val_bad_bounds, val_bad_cookie;
	uint64_t ld_tagged, st_tagged, shadow_bad_bounds, shadow_bad_cookie;
	uint64_t nlog;
	struct { uint64_t pc, ptr, entry, cookie, kind; } log[8];
	uint64_t nsites;
	struct { uint64_t pc, kind, count; } site[32];     /* distinct violating instructions */
};
struct fides_model_stats fides_model;
uint32_t fides_model_hits[64 * 1024];     /* tagged accesses + checks, per index */
uint64_t fides_model_table;                /* value written to CSR 0x7fe */
static uint64_t cookie_state = 0x5eed;

static void putc_(char c) { *(volatile uint8_t *)UART0 = (uint8_t)c; }
static void puts_(const char *s) { while (*s) putc_(*s++); }
static void putx_(uint64_t v) { puts_("0x"); for (int i = 60; i >= 0; i -= 4) { int n = (v >> i) & 15; putc_(n < 10 ? '0' + n : 'a' + n - 10); } }

static void fatal(const char *why, uint64_t mcause, uint64_t mepc, uint64_t mtval, uint32_t insn)
{
	puts_("\nFIDES-MODEL FATAL: "); puts_(why);
	puts_(" mcause="); putx_(mcause); puts_(" mepc="); putx_(mepc);
	puts_(" mtval="); putx_(mtval); puts_(" insn="); putx_(insn); putc_('\n');
	*(volatile uint32_t *)0x100000UL = 0x3333 | (0x7f << 16);
	for (;;) ;
}

/* 0 ok, 1 out of bounds, 2 cookie mismatch. */
static int check(uint64_t p, uint64_t w, uint64_t *e_out, uint64_t *c_out)
{
	uint64_t *t = (uint64_t *)fides_model_table;
	uint64_t idx = p >> 48, addr = p & 0xffffffffULL, tid = (p >> 32) & 0xffff;
	uint64_t e = t[idx * 2], ck = t[idx * 2 + 1] & 0xffff;
	*e_out = e; *c_out = ck;
	fides_model_hits[idx]++;
	if (ck != tid) return 2;
	if (addr < (e >> 32) || addr + w > (e & 0xffffffffULL)) return 1;
	return 0;
}

static void log_bad(uint64_t pc, uint64_t p, uint64_t e, uint64_t ck, uint64_t kind)
{
	uint64_t i;
	for (i = 0; i < fides_model.nsites; i++)
		if (fides_model.site[i].pc == pc && fides_model.site[i].kind == kind) { fides_model.site[i].count++; break; }
	if (i == fides_model.nsites && i < 32) {
		fides_model.site[i].pc = pc; fides_model.site[i].kind = kind; fides_model.site[i].count = 1; fides_model.nsites++;
	}
	if (fides_model.nlog < 8) {
		uint64_t n = fides_model.nlog++;
		fides_model.log[n].pc = pc; fides_model.log[n].ptr = p; fides_model.log[n].entry = e;
		fides_model.log[n].cookie = ck; fides_model.log[n].kind = kind;
	}
}

static uint64_t load_raw(uint64_t a, unsigned w)
{
	uint64_t v = 0;
	for (unsigned i = 0; i < w; i++) v |= (uint64_t)*(volatile uint8_t *)(a + i) << (8 * i);
	return v;
}
static void store_raw(uint64_t a, uint64_t v, unsigned w)
{
	for (unsigned i = 0; i < w; i++) *(volatile uint8_t *)(a + i) = (uint8_t)(v >> (8 * i));
}

void fides_trap(uint64_t *x)
{
	uint64_t *f = x + 32;
	uint64_t mcause, mepc, mtval;
	__asm__ volatile("csrr %0, mcause" : "=r"(mcause));
	__asm__ volatile("csrr %0, mepc" : "=r"(mepc));
	__asm__ volatile("csrr %0, mtval" : "=r"(mtval));
	uint32_t insn = *(volatile uint32_t *)mepc;
	if ((insn & 3) != 3) fatal("compressed instruction (build with -march=rv64g)", mcause, mepc, mtval, insn);

	uint32_t op = insn & 0x7f, f3 = (insn >> 12) & 7;
	uint32_t rd = (insn >> 7) & 31, rs1 = (insn >> 15) & 31, rs2 = (insn >> 20) & 31;

	if (mcause == 2) {                                         /* illegal instruction */
		if (op == 0x0b && f3 == 2) {                           /* hash */
			uint64_t c;
			do { cookie_state = cookie_state * 6364136223846793005ULL + 1442695040888963407ULL; c = (cookie_state >> 33) & 0xffffffffULL; }
			while ((c & 0xffff) == 0);
			*(volatile uint64_t *)(x[rs1] & 0xffffffffULL) = c;
			if (rd) x[rd] = c;
			fides_model.hash++;
		} else if (op == 0x2b && f3 == 2) {                    /* fidesval rs2(mode), rs1(pointer) */
			uint64_t p = x[rs1], e, ck;
			if ((p >> 48) == 0) fides_model.val_untagged++;
			else {
				int r = check(p, 1, &e, &ck);
				if (r == 0) fides_model.val_ok++;
				else { if (r == 1) fides_model.val_bad_bounds++; else fides_model.val_bad_cookie++; log_bad(mepc, p, e, ck, r); }
			}
		} else if (op == 0x73 && (insn >> 20) == 0x7fe && (f3 == 1 || f3 == 2)) {   /* csrrw / csrrs 0x7fe */
			uint64_t old = fides_model_table;
			if (f3 == 1) fides_model_table = x[rs1];
			else if (rs1) fides_model_table |= x[rs1];
			if (rd) x[rd] = old;
			fides_model.csr_writes++;
		} else fatal("unexpected illegal instruction", mcause, mepc, mtval, insn);
	} else if (mcause == 5 || mcause == 7) {                   /* load / store access fault */
		int64_t imm; unsigned w; int is_store = (op == 0x23 || op == 0x27);
		if (op == 0x03 || op == 0x07) imm = (int32_t)insn >> 20;
		else if (is_store) imm = ((int32_t)(insn & 0xfe000000) >> 20) | (int32_t)((insn >> 7) & 31);
		else fatal("access fault on non load/store (AMO?)", mcause, mepc, mtval, insn);
		uint64_t a = x[rs1] + imm;
		if (op == 0x03) { static const unsigned W[8] = {1, 2, 4, 8, 1, 2, 4, 0}; w = W[f3]; }
		else if (op == 0x23) w = 1u << f3;
		else w = (f3 == 2) ? 4 : (f3 == 3) ? 8 : 0;
		if (w == 0) fatal("unsupported load/store width", mcause, mepc, mtval, insn);
		if ((a >> 32) == 0) fatal("access fault on an untagged address (real wild access)", mcause, mepc, mtval, insn);
		if (mtval && mtval != a) fatal("decoded address differs from mtval", mcause, mepc, mtval, insn);

		uint64_t e, ck; int r = check(a, w, &e, &ck);
		if (r) { if (r == 1) fides_model.shadow_bad_bounds++; else fides_model.shadow_bad_cookie++; log_bad(mepc, a, e, ck, 2 + r); }
		uint64_t raw = a & 0xffffffffULL;
		if (op == 0x03) {
			uint64_t v = load_raw(raw, w);
			if (f3 < 4 && w < 8) { unsigned s = 64 - 8 * w; v = (uint64_t)((int64_t)(v << s) >> s); }
			if (rd) x[rd] = v;
			fides_model.ld_tagged++;
		} else if (op == 0x07) {
			uint64_t v = load_raw(raw, w);
			f[rd] = (w == 4) ? (0xffffffff00000000ULL | v) : v;
			fides_model.ld_tagged++;
		} else if (op == 0x23) { store_raw(raw, x[rs2], w); fides_model.st_tagged++; }
		else { store_raw(raw, f[rs2], w); fides_model.st_tagged++; }
	} else fatal("unexpected trap", mcause, mepc, mtval, insn);

	mepc += 4;
	__asm__ volatile("csrw mepc, %0" :: "r"(mepc));
}
