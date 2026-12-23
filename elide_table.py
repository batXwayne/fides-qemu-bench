#!/usr/bin/env python3
"""elide_table.py RESULTDIR [roi|main]: static and dynamic effect of -enable-fides-static-bounds (full vs elide)."""
import csv, os, re, subprocess, sys
R = sys.argv[1]; W = sys.argv[2] if len(sys.argv) > 2 else 'roi'
rows = list(csv.DictReader(open(R + '/results.tsv'), delimiter='\t'))
D = {(r['bench'], r['config']): r for r in rows}
g = lambda b, c, k: int(D[(b, c)].get(k) or 0) if (b, c) in D else 0
OD = os.path.join(os.environ.get('BIN', ''), 'llvm-objdump')
def static(b, c):
    out = subprocess.run([OD, '-d', f'{R}/build/{b}.{c}.elf'], capture_output=True, text=True).stdout
    return len(re.findall(r'\tfidesval\t', out)), len(re.findall(r'__fides_slot_', out))
def safe(b):
    t = 0
    for l in open(f'{R}/build/{b}.elide.passlog', errors='replace'):
        m = re.match(r'FIDES statically safe accesses = (\d+)', l)
        if m: t += int(m.group(1))
    return t
benches = sorted({r['bench'] for r in rows})
print(f'| benchmark | proved safe (IR) | fidesval static full→elide | fidesval executed full→elide | executed removed | instr. base | instr. full | instr. elide | overhead full | overhead elide | same result |')
print('|---|---|---|---|---|---|---|---|---|---|---|')
T = [0] * 8
for b in benches:
    sf, _ = static(b, 'full'); se, _ = static(b, 'elide')
    df, de = g(b, 'full', W + '_fidesval'), g(b, 'elide', W + '_fidesval')
    ib, i_f, ie = g(b, 'base', W + '_prog'), g(b, 'full', W + '_prog'), g(b, 'elide', W + '_prog')
    same = all(g(b, c, 'main_rc') == 0 and D.get((b, c), {}).get('complete') == '1' for c in ('base', 'full', 'elide'))
    ov = lambda x: f'{100.0 * (x - ib) / ib:+.1f}%' if ib else '-'
    rem = f'{100.0 * (df - de) / df:.1f}%' if df else '-'
    s = safe(b)
    print(f'| {b} | {s} | {sf} → {se} | {df} → {de} | {rem} | {ib} | {i_f} | {ie} | {ov(i_f)} | {ov(ie)} | {"yes" if same else "NO"} |')
    T = [t + x for t, x in zip(T, [s, sf, se, df, de, ib, i_f, ie])]
s, sf, se, df, de, ib, i_f, ie = T
print(f'| **total** | {s} | {sf} → {se} | {df} → {de} | {100.0*(df-de)/df:.1f}% | {ib} | {i_f} | {ie} | {100.0*(i_f-ib)/ib:+.1f}% | {100.0*(ie-ib)/ib:+.1f}% | |')
