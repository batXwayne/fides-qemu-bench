/* Platform self-test: drives every instruction form the FIDES model handles and checks the result. */
#include <stdint.h>
extern uint64_t __fides_bounds_table[];
extern uint64_t __fides_alloc_index(void);
struct fides_model_stats {
	uint64_t csr_writes, hash, val_untagged, val_ok, val_bad_bounds, val_bad_cookie;
	uint64_t ld_tagged, st_tagged, shadow_bad_bounds, shadow_bad_cookie;
};
extern struct fides_model_stats fides_model;
static void pc(char c) { *(volatile uint8_t *)0x10000000UL = (uint8_t)c; }
static void ps(const char *s) { while (*s) pc(*s++); }
static int fails, checks;
static void ck(const char *w, int ok) { checks++; ps(ok ? "  ok    " : "  FAIL  "); ps(w); pc('\n'); if (!ok) fails++; }

static uint8_t buf[64] __attribute__((aligned(16)));
#define VAL(p) __asm__ volatile("fidesval x0, %0" :: "r"(p))

int main(int argc, char **argv)
{
	(void)argc; (void)argv;
	ps("\n== FIDES model self-test ==\n");
	uint64_t idx = __fides_alloc_index(), base = (uint64_t)buf;
	__fides_bounds_table[idx * 2] = (base << 32) | (base + 64);
	__fides_bounds_table[idx * 2 + 1] = 0;
	uint64_t p = (idx << 48) | base;                 /* tagged, cookie 0 (like a global) */
	struct fides_model_stats s0 = fides_model;

	uint64_t v; double d; float fl;
	__asm__ volatile("sd %1, 8(%0)" :: "r"(p), "r"(0x1122334455667788ULL) : "memory");
	ck("sd through tagged pointer lands at the raw address", *(uint64_t *)(buf + 8) == 0x1122334455667788ULL);
	__asm__ volatile("ld %0, 8(%1)" : "=r"(v) : "r"(p) : "memory");  ck("ld", v == 0x1122334455667788ULL);
	__asm__ volatile("sw %1, 16(%0)" :: "r"(p), "r"(0x80000001u) : "memory");
	__asm__ volatile("lw %0, 16(%1)" : "=r"(v) : "r"(p) : "memory");  ck("lw sign-extends", v == 0xffffffff80000001ULL);
	__asm__ volatile("lwu %0, 16(%1)" : "=r"(v) : "r"(p) : "memory"); ck("lwu zero-extends", v == 0x80000001ULL);
	__asm__ volatile("sh %1, 20(%0)" :: "r"(p), "r"(0x8002u) : "memory");
	__asm__ volatile("lh %0, 20(%1)" : "=r"(v) : "r"(p) : "memory");  ck("sh/lh sign-extends", v == 0xffffffffffff8002ULL);
	__asm__ volatile("lhu %0, 20(%1)" : "=r"(v) : "r"(p) : "memory"); ck("lhu", v == 0x8002ULL);
	__asm__ volatile("sb %1, 22(%0)" :: "r"(p), "r"(0x83u) : "memory");
	__asm__ volatile("lb %0, 22(%1)" : "=r"(v) : "r"(p) : "memory");  ck("sb/lb sign-extends", v == 0xffffffffffffff83ULL);
	__asm__ volatile("lbu %0, 22(%1)" : "=r"(v) : "r"(p) : "memory"); ck("lbu", v == 0x83ULL);
	__asm__ volatile("sd %1, -8(%0)" :: "r"(p + 32), "r"(0xabcdULL) : "memory");
	ck("negative immediate", *(uint64_t *)(buf + 24) == 0xabcdULL);
	d = 3.25; __asm__ volatile("fsd %1, 32(%0)" :: "r"(p), "f"(d) : "memory");
	d = 0;    __asm__ volatile("fld %0, 32(%1)" : "=f"(d) : "r"(p) : "memory"); ck("fsd/fld", d == 3.25);
	fl = -1.5f; __asm__ volatile("fsw %1, 40(%0)" :: "r"(p), "f"(fl) : "memory");
	fl = 0;     __asm__ volatile("flw %0, 40(%1)" : "=f"(fl) : "r"(p) : "memory"); ck("fsw/flw", fl == -1.5f);
	__asm__ volatile("sd %1, 1(%0)" :: "r"(p + 48), "r"(0x0102030405060708ULL) : "memory");
	__asm__ volatile("ld %0, 1(%1)" : "=r"(v) : "r"(p + 48) : "memory"); ck("misaligned ld/sd", v == 0x0102030405060708ULL);
	struct fides_model_stats s1 = fides_model;
	ck("all in-bounds accesses passed the shadow check", s1.shadow_bad_bounds == s0.shadow_bad_bounds && s1.shadow_bad_cookie == s0.shadow_bad_cookie);
	ck("accesses were emulated (ld+st counted)", s1.ld_tagged - s0.ld_tagged == 10 && s1.st_tagged - s0.st_tagged == 8);

	__asm__ volatile("ld %0, 60(%1)" : "=r"(v) : "r"(p) : "memory");   /* bytes 60..67: crosses the bound */
	ck("access crossing the bound -> shadow bounds violation", fides_model.shadow_bad_bounds == s1.shadow_bad_bounds + 1);
	__asm__ volatile("lb %0, 0(%1)" : "=r"(v) : "r"(p | (5ULL << 32)) : "memory");
	ck("access with wrong cookie -> shadow cookie violation", fides_model.shadow_bad_cookie == s1.shadow_bad_cookie + 1);

	struct fides_model_stats s2 = fides_model;
	VAL(p); VAL(p + 63);
	ck("fidesval at base and last byte -> ok", fides_model.val_ok == s2.val_ok + 2);
	VAL(p + 64); VAL(p - 1);
	ck("fidesval one past the end / before base -> bounds violation", fides_model.val_bad_bounds == s2.val_bad_bounds + 2);
	VAL(p | (7ULL << 32));
	ck("fidesval with wrong cookie -> cookie violation", fides_model.val_bad_cookie == s2.val_bad_cookie + 1);
	VAL(base);
	ck("fidesval on an untagged pointer -> counted as untagged", fides_model.val_untagged == s2.val_untagged + 1);

	uint64_t slot = 0, c;
	__asm__ volatile("hash %0, %1" : "=r"(c) : "r"(&slot) : "memory");
	ck("hash returns a cookie with non-zero low 16 bits and stores it", (c & 0xffff) != 0 && slot == c);

	/* undo the deliberate violations so the report's totals reflect only real ones */
	fides_model.shadow_bad_bounds -= 1; fides_model.shadow_bad_cookie -= 1;
	fides_model.val_bad_bounds -= 2; fides_model.val_bad_cookie -= 1;
	ps(fails ? "== SELFTEST: FAILURES ==\n" : "== SELFTEST: all checks passed ==\n");
	return fails;
}
