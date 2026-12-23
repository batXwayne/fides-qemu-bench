#!/usr/bin/env python3
"""collect.py RESULTDIR: turn every <bench>.<config>.log/.cnt pair into results.tsv."""
import os, re, sys
d = sys.argv[1]; rows = []
for f in sorted(os.listdir(d)):
    m = re.match(r'(.+)\.([a-z0-9]+)\.log$', f)
    if not m: continue
    b, c = m.groups(); r = {'bench': b, 'config': c}
    txt = open(os.path.join(d, f), errors='replace').read()
    for k, v in re.findall(r'^FIDES-KV (\S+) (\d+)$', txt, re.M): r[k] = int(v)
    r['fatal'] = 1 if 'FIDES-MODEL FATAL' in txt else 0
    r['complete'] = 1 if 'FIDES-KV-END' in txt else 0
    cnt = os.path.join(d, f'{b}.{c}.cnt')
    if os.path.exists(cnt):
        for line in open(cnt):
            k, *v = line.split()
            if v and v[0].isdigit(): r[k] = int(v[0])
    rows.append(r)
keys = ['bench', 'config', 'complete', 'fatal', 'main_rc']
for r in rows:
    for k in r:
        if k not in keys: keys.append(k)
with open(os.path.join(d, 'results.tsv'), 'w') as o:
    o.write('\t'.join(keys) + '\n')
    for r in rows: o.write('\t'.join(str(r.get(k, '')) for k in keys) + '\n')
print(f'{len(rows)} runs -> {d}/results.tsv')
