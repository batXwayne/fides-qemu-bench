#!/usr/bin/env python3
"""compare_ptr.py RESULTDIR NAME...: byte-exact final-state comparison of every benchmark global, base vs
glob/full/elide, from FIDES-HEX dumps.

- Globals the optimiser split into pieces (x.0, x.1, ...) in one build are reassembled in order.
- A word that looks like a pointer into RAM (any 4-byte-aligned offset) in both builds is resolved, in each
  build's own image, to (object, offset); string literals without a symbol resolve to their contents.
  Two pointers are equal iff they resolve to the same target. Unresolvable pointers are reported.
Prints one table row per program."""
import os, re, struct, subprocess, sys

NM = os.path.join(os.environ.get('BIN', ''), 'llvm-nm')
RAM_LO, RAM_HI = 0x80000000, 0x90000000

class Image:
    def __init__(self, elf):
        self.syms = []
        for l in subprocess.run([NM, '-S', '-n', elf], capture_output=True, text=True).stdout.splitlines():
            p = l.split()
            if len(p) == 4 and p[2] in 'dDbBrRtT' and int(p[1], 16) > 0 and not p[3].startswith('.L'):
                self.syms.append((int(p[0], 16), int(p[1], 16), p[3]))   # data objects and functions
        d = open(elf, 'rb').read(); self.d = d
        shoff, = struct.unpack_from('<Q', d, 0x28); es, num, _ = struct.unpack_from('<HHH', d, 0x3a)
        self.secs = []
        for i in range(num):
            nm, ty, fl, ad, of, sz, *_ = struct.unpack_from('<IIQQQQIIQQ', d, shoff + i * es)
            if ty == 1 and ad: self.secs.append((ad, of, sz))
    def resolve(self, a, splits):
        """Set of (object, offset) meanings of address a; one-past-the-end of X is also (X, size)."""
        out = set()
        for v, s, n in self.syms:
            if v <= a <= v + s:
                m = re.match(r'^(.*)\.(\d+)$', n)
                if m and m.group(1) in splits:                     # piece of a split global
                    base, k = m.group(1), int(m.group(2))
                    out.add((base, sum(splits[base][j] for j in sorted(splits[base]) if j < k) + a - v))
                else: out.add((n, a - v))
        if out: return out
        for ad, of, sz in self.secs:                               # string literal: identify by contents
            if ad <= a < ad + sz:
                st = self.d[of + a - ad: of + a - ad + 256]
                return {('literal', st.split(b'\0')[0])}
        return None

def load(D, N, c):
    names = {l.split()[0].lstrip('0'): l.split()[1] for l in open(f'{D}/{N}.{c}.names')}
    raw = {names[h.lstrip('0')]: bytes.fromhex(x)
           for h, x in re.findall(r'^FIDES-HEX 0x([0-9a-f]+) ([0-9a-f]*)$', open(f'{D}/{N}.{c}.log').read(), re.M)}
    pieces, whole = {}, {}
    for k, v in raw.items():
        m = re.match(r'^(.*)\.(\d+)$', k)
        if m and m.group(1) not in raw: pieces.setdefault(m.group(1), {})[int(m.group(2))] = v
        else: whole[k] = v
    splits = {b: {i: len(p[i]) for i in p} for b, p in pieces.items()}
    for b, p in pieces.items(): whole[b] = b''.join(p[i] for i in sorted(p))
    return whole, splits, Image(f'{D}/build/{N}.{c}.elf') if False else Image(f'{D}/{N}.{c}.elf')

def is_ptr(w, tagged_ok):
    lo, hi = w & 0xffffffff, w >> 32
    return RAM_LO <= lo < RAM_HI and (hi == 0 or (tagged_ok and (hi >> 16) != 0))

def compare(base, bs, bi, oth, os_, oi):
    nbytes = nptr = bad = unres = 0; extra = sorted(set(oth) - set(base)); missing = sorted(set(base) - set(oth))
    for k in base:
        if k not in oth: continue
        a, b = base[k], oth[k]; nbytes += len(a)
        if len(a) != len(b): bad += 1; continue
        ok = [x == y for x, y in zip(a, b)]
        for i in range(0, len(a) - 7, 4):
            wa, = struct.unpack_from('<Q', a, i); wb, = struct.unpack_from('<Q', b, i)
            if wa != wb and is_ptr(wa, False) and is_ptr(wb, True):
                ra, rb = bi.resolve(wa & 0xffffffff, bs), oi.resolve(wb & 0xffffffff, os_)
                if ra is None or rb is None: unres += 1; continue
                if ra & rb:
                    nptr += 1
                    for j in range(i, i + 8): ok[j] = True
        if not all(ok): bad += 1; print(f'<!-- differs: {k} at bytes {[i for i, x in enumerate(ok) if not x][:6]} -->')
    return nbytes, nptr, bad, unres, extra, missing

D = sys.argv[1]
print('| benchmark | globals | bytes | pointers resolved equal | glob = base | full = base | elide = base | unresolved pointers | globals only in instrumented builds |')
print('|---|---|---|---|---|---|---|---|---|')
T = [0, 0, 0, 0]
for N in sys.argv[2:]:
    base, bs, bi = load(D, N, 'base'); res = []; ex = set(); un = 0; np = 0; nb = 0
    for c in ('glob', 'full', 'elide'):
        o, os_, oi = load(D, N, c)
        nb, nptr, bad, unres, extra, missing = compare(base, bs, bi, o, os_, oi)
        np = max(np, nptr); un += unres; ex.update(extra)
        res.append('yes' if bad == 0 and not missing else f'NO ({bad} differ, {len(missing)} missing)')
    T = [T[0] + len(base), T[1] + nb, T[2] + np, T[3] + un]
    print(f'| {N} | {len(base)} | {nb} | {np} | ' + ' | '.join(res) + f" | {un} | {', '.join(sorted(ex)) or '-'} |")
print(f'| **total** | {T[0]} | {T[1]} | {T[2]} | | | | {T[3]} | |')
