#!/usr/bin/env python3
"""compare_hex.py DIR NAME: byte-level comparison of every benchmark global, base vs each FIDES config.
Globals the optimiser split into pieces (x.0, x.1, ...) in one build are reassembled in order."""
import re, sys
D, N = sys.argv[1:3]
def load(c):
    names = {l.split()[0].lstrip('0'): l.split()[1] for l in open(f'{D}/{N}.{c}.names')}
    objs = {}
    for h, hexs in re.findall(r'^FIDES-HEX 0x([0-9a-f]+) ([0-9a-f]*)$', open(f'{D}/{N}.{c}.log').read(), re.M):
        objs[names[h.lstrip('0')]] = bytes.fromhex(hexs)
    whole = {}
    for k, v in objs.items():
        m = re.match(r'^(.*)\.(\d+)$', k)
        if m and m.group(1) not in objs: whole.setdefault(m.group(1), {})[int(m.group(2))] = v
        else: whole[k] = v
    return {k: (b''.join(v[i] for i in sorted(v)) if isinstance(v, dict) else v) for k, v in whole.items()}
base = load('base')
for c in ('glob', 'full', 'elide'):
    o = load(c)
    for k in sorted(set(base) | set(o)):
        a, b = base.get(k), o.get(k)
        if a is None or b is None: print(f'{N} {c}: {k} only in {"base" if b is None else c}'); continue
        if a != b:
            d = [i for i in range(min(len(a), len(b))) if a[i] != b[i]]
            print(f'{N} {c}: {k} differs in {len(d)} bytes, first at {d[:4]}')
    print(f'{N} {c}: compared {len(base)} globals')
