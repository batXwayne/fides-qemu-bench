#!/usr/bin/env python3
"""compare_state.py RESULTDIR: final state of every benchmark global, each FIDES config vs base."""
import os, re, sys
R = sys.argv[1]
def dump(b, c):
    p = f'{R}/{b}.{c}.log'
    if not os.path.exists(p): return None
    return {m[0]: (int(m[1]), m[2], int(m[3])) for m in re.findall(r'^FIDES-DUMP 0x([0-9a-f]+) (\d+) (0x[0-9a-f]+) (\d+)$', open(p).read(), re.M)}
benches = sorted({f.rsplit('.', 2)[0] for f in os.listdir(R) if f.endswith('.base.log')})
print('| benchmark | globals compared | bytes | pointer words masked | glob = base | full = base | elide = base | extra globals (instrumented only) |')
print('|---|---|---|---|---|---|---|---|')
T = [0, 0, 0]; bad = []
for b in benches:
    base = dump(b, 'base')
    names = {l.split()[0].lstrip('0'): l.split()[1] for l in open(f'{R}/build/{b}.base.names')}
    res = []; extra = set()
    for c in ('glob', 'full', 'elide'):
        d = dump(b, c)
        if d is None: res.append('missing'); continue
        diff = [k for k in base if k not in d or d[k][0] != base[k][0] or d[k][1] != base[k][1]]
        res.append('yes' if not diff else f'NO ({len(diff)})')
        for k in diff: bad.append(f'{b} {c}: {names.get(k.lstrip("0"), k)}')
        cn = {l.split()[0].lstrip('0'): l.split()[1] for l in open(f'{R}/build/{b}.{c}.names')}
        extra.update(cn.get(k.lstrip('0'), k) for k in d if k not in base)
    n = len(base); by = sum(v[0] for v in base.values()); mk = sum(v[2] for v in base.values())
    T = [T[0] + n, T[1] + by, T[2] + mk]
    print(f'| {b} | {n} | {by} | {mk} | ' + ' | '.join(res) + f" | {', '.join(sorted(extra)) or '-'} |")
print(f'| **total** | {T[0]} | {T[1]} | {T[2]} | | | | |')
for x in bad: print('<!-- differs:', x, '-->')
