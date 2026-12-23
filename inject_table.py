#!/usr/bin/env python3
"""inject_table.py RESULTDIR: fault injection vs clean 'full' run (counts must match exactly)."""
import csv, sys
R = sys.argv[1]
load = lambda p: {r['bench']: r for r in csv.DictReader(open(p), delimiter='\t') if r['config'] == 'full'}
C, I1, I2 = load(R + '/results.tsv'), load(R + '/inj1/results.tsv'), load(R + '/inj2/results.tsv')
g = lambda r, k: int(r.get(k) or 0)
print('| benchmark | checks on tagged pointers (clean) | cookie violations (inj. 1) | bounds violations (inj. 2) | tagged ld/st (clean) | shadow cookie viol. (inj. 1) | shadow bounds viol. (inj. 2) | match |')
print('|---|---|---|---|---|---|---|---|')
T = [0] * 6; allm = True
for b in sorted(C):
    c, a, z = C[b], I1.get(b, {}), I2.get(b, {})
    v = [g(c, 'val_ok') + g(c, 'val_bad_bounds') + g(c, 'val_bad_cookie'), g(a, 'val_bad_cookie'), g(z, 'val_bad_bounds'), g(c, 'ld_tagged') + g(c, 'st_tagged'), g(a, 'shadow_bad_cookie'), g(z, 'shadow_bad_bounds')]
    m = v[0] == v[1] == v[2] and v[3] == v[4] == v[5] and a.get('complete') == '1' and z.get('complete') == '1'
    allm &= m; T = [t + x for t, x in zip(T, v)]
    print(f'| {b} | ' + ' | '.join(map(str, v)) + f" | {'yes' if m else 'NO'} |")
print('| **total** | ' + ' | '.join(map(str, T)) + f" | {'all' if allm else 'NOT ALL'} |")
