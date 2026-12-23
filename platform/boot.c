/* Boot harness for the FIDES-on-QEMU platform. Not instrumented.
   Plays the role of startup_2.c: owns the bounds table, runs the REAL fides_init_globals
   (extracted verbatim from ocaml-boot-riscv), then checks what boot produced, runs the
   benchmark's main(), and prints a machine-readable report. */
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>

#define NUM_ENTRIES (64 * 1024)
#define UART0 0x10000000UL
#define FINISHER 0x100000UL

uint64_t __fides_bounds_table[NUM_ENTRIES * 2] __attribute__((aligned(4096)));
uint64_t max_index = 0;

static void pc(char c) { *(volatile uint8_t *)UART0 = (uint8_t)c; }
static void ps(const char *s) { while (*s) pc(*s++); }
static void pu(uint64_t v) { char b[24]; int n = 0; do { b[n++] = '0' + v % 10; v /= 10; } while (v); while (n) pc(b[--n]); }
static void px(uint64_t v) { ps("0x"); for (int i = 60; i >= 0; i -= 4) { int n = (v >> i) & 15; pc(n < 10 ? '0' + n : 'a' + n - 10); } }
static void kv(const char *k, uint64_t v) { ps("FIDES-KV "); ps(k); pc(' '); pu(v); pc('\n'); }

/* Minimal printf for the extracted boot code (%lu, %s only). */
static void boot_printf(const char *fmt, ...)
{
	va_list ap; va_start(ap, fmt);
	for (; *fmt; fmt++) {
		if (*fmt != '%') { pc(*fmt); continue; }
		fmt++;
		if (*fmt == 'l') fmt++;
		if (*fmt == 'u') pu(va_arg(ap, uint64_t));
		else if (*fmt == 's') ps(va_arg(ap, const char *));
	}
	va_end(ap);
}

#include "_init_globals.inc"

extern void _nolibc_init(uintptr_t heap_start, size_t heap_size);
extern char _heap_start[], _heap_end[];
extern int main(int argc, char **argv);
struct dump_ent { uint64_t addr, size, name; };
extern struct dump_ent __dumplist_start[], __dumplist_end[];

struct fides_model_stats {
	uint64_t csr_writes, hash;
	uint64_t val_untagged, val_ok, val_bad_bounds, val_bad_cookie;
	uint64_t ld_tagged, st_tagged, shadow_bad_bounds, shadow_bad_cookie;
	uint64_t nlog;
	struct { uint64_t pc, ptr, entry, cookie, kind; } log[8];
	uint64_t nsites;
	struct { uint64_t pc, kind, count; } site[32];
};
extern struct fides_model_stats fides_model;
extern uint32_t fides_model_hits[];
extern uint64_t fides_model_table;

/* FIDES_INJECT: 0 none, 1 corrupt every global's cookie, 2 shrink every global to zero size. */
#ifndef FIDES_INJECT
#define FIDES_INJECT 0
#endif

static uint8_t seen_idx[NUM_ENTRIES / 8];

/* Check boot's work against the records the compiler emitted. */
static void verify_boot(uint64_t *n_rec, uint64_t *bad_rec, uint64_t *n_rel, uint64_t *bad_rel, uint64_t *bytes)
{
	*n_rec = *bad_rec = *n_rel = *bad_rel = *bytes = 0;
	for (struct fides_global_record *r = __start_fides_globals; r < __stop_fides_globals; r++) {
		uint64_t s = *(uint64_t *)r->slot, idx = s >> 48;
		int ok = (s & 0xffffffffULL) == r->base && ((s >> 32) & 0xffff) == 0 && idx >= 1 && idx < NUM_ENTRIES
		      && !(seen_idx[idx / 8] & (1 << (idx % 8)))
		      && __fides_bounds_table[idx * 2] == ((r->base << 32) | (r->base + r->size))
		      && __fides_bounds_table[idx * 2 + 1] == 0;
		if (idx < NUM_ENTRIES) seen_idx[idx / 8] |= 1 << (idx % 8);
		if (!ok) { (*bad_rec)++; ps("BAD RECORD slot="); px(r->slot); ps(" value="); px(s); ps(" base="); px(r->base); pc('\n'); }
		(*n_rec)++; *bytes += r->size;
	}
	for (struct fides_global_reloc *k = __start_fides_global_relocs; k < __stop_fides_global_relocs; k++) {
		if (*(uint64_t *)k->target != *(uint64_t *)k->slot + k->addend) { (*bad_rel)++; ps("BAD RELOC target="); px(k->target); pc('\n'); }
		(*n_rel)++;
	}
}

void boot_main(void)
{
	_nolibc_init((uintptr_t)_heap_start, (size_t)(_heap_end - _heap_start));
	fides_init_globals();
	pc('\n');

	uint64_t n_rec, bad_rec, n_rel, bad_rel, bytes;
	verify_boot(&n_rec, &bad_rec, &n_rel, &bad_rel, &bytes);

	if (FIDES_INJECT)
		for (struct fides_global_record *r = __start_fides_globals; r < __stop_fides_globals; r++) {
			uint64_t idx = *(uint64_t *)r->slot >> 48;
			if (FIDES_INJECT == 1) __fides_bounds_table[idx * 2 + 1] = 0xbeef;
			else __fides_bounds_table[idx * 2] = (r->base << 32) | r->base;
		}

	__asm__ volatile(".word 0x7a302013" ::: "memory");
	int rc = main(0, 0);
	__asm__ volatile(".word 0x7a402013" ::: "memory");

	uint64_t used = 0;
	for (struct fides_global_record *r = __start_fides_globals; r < __stop_fides_globals; r++)
		if (fides_model_hits[*(uint64_t *)r->slot >> 48]) used++;

	ps("FIDES-KV-BEGIN\n");
	kv("main_rc", (uint64_t)rc);
	kv("table_csr_ok", fides_model_table == (uint64_t)__fides_bounds_table);
	kv("records", n_rec); kv("records_bad", bad_rec); kv("record_bytes", bytes);
	kv("relocs", n_rel); kv("relocs_bad", bad_rel);
	kv("globals_accessed_tagged", used);
	kv("hash", fides_model.hash);
	kv("val_untagged", fides_model.val_untagged); kv("val_ok", fides_model.val_ok);
	kv("val_bad_bounds", fides_model.val_bad_bounds); kv("val_bad_cookie", fides_model.val_bad_cookie);
	kv("ld_tagged", fides_model.ld_tagged); kv("st_tagged", fides_model.st_tagged);
	kv("shadow_bad_bounds", fides_model.shadow_bad_bounds); kv("shadow_bad_cookie", fides_model.shadow_bad_cookie);
	for (uint64_t i = 0; i < fides_model.nlog; i++) {
		ps("FIDES-VIOLATION kind="); pu(fides_model.log[i].kind); ps(" pc="); px(fides_model.log[i].pc);
		ps(" ptr="); px(fides_model.log[i].ptr); ps(" entry="); px(fides_model.log[i].entry);
		ps(" cookie="); px(fides_model.log[i].cookie); pc('\n');
	}
	for (uint64_t i = 0; i < fides_model.nsites; i++) {
		ps("FIDES-SITE kind="); pu(fides_model.site[i].kind); ps(" pc="); px(fides_model.site[i].pc);
		ps(" count="); pu(fides_model.site[i].count); pc('\n');
	}
	for (struct fides_global_record *r = __start_fides_globals; r < __stop_fides_globals; r++)
		if (!fides_model_hits[*(uint64_t *)r->slot >> 48]) { ps("FIDES-UNUSED base="); px(r->base); ps(" size="); pu(r->size); pc('\n'); }
	/* Final state of every benchmark global, pointer-like words masked (addresses differ between builds). */
	for (struct dump_ent *d = __dumplist_start; d < __dumplist_end; d++) {
		uint64_t h = 1469598103934665603ULL, masked = 0;
		for (uint64_t i = 0; i < d->size; ) {
			uint64_t a = d->addr + i;
			if ((i & 7) == 0 && i + 8 <= d->size) {   /* windows relative to the object: placement-independent */
				uint64_t w = 0;
				for (int k = 0; k < 8; k++) w |= (uint64_t)*(volatile uint8_t *)(a + k) << (8 * k);
				uint64_t lo = w & 0xffffffffULL, hi = w >> 32;
				if (lo >= 0x80000000ULL && lo < 0x90000000ULL && (hi == 0 || (hi >> 16) != 0)) { w = 0x5054525054525054ULL; masked++; }
				for (int k = 0; k < 8; k++) { h ^= (w >> (8 * k)) & 0xff; h *= 1099511628211ULL; }
				i += 8;
			} else { h ^= *(volatile uint8_t *)a; h *= 1099511628211ULL; i++; }
		}
#ifdef FIDES_DUMP_HEX
		ps("FIDES-HEX "); px(d->name); pc(' ');
		for (uint64_t i = 0; i < d->size; i++) { uint8_t v = *(volatile uint8_t *)(d->addr + i); pc("0123456789abcdef"[v >> 4]); pc("0123456789abcdef"[v & 15]); }
		pc('\n');
#endif
		ps("FIDES-DUMP "); px(d->name); pc(' '); pu(d->size); pc(' '); px(h); pc(' '); pu(masked); pc('\n');
	}
	ps("FIDES-KV-END\n");
	*(volatile uint32_t *)FINISHER = 0x5555;
	for (;;) ;
}

/* libc odds and ends a benchmark may reference. */
void abort(void) { ps("\nabort()\n"); *(volatile uint32_t *)FINISHER = 0x3333 | (0x7e << 16); for (;;) ; }
void exit(int c) { (void)c; abort(); }
/* dlmalloc's diagnostics paths (never taken here). */
int errno;
void *stderr;
int fprintf(void *f, const char *fmt, ...) { (void)f; (void)fmt; return 0; }
