#!/usr/bin/env python3
"""profile.py ELF PROF [ELF2 PROF2]: executed instructions per function from the plugin's per-block profile."""
import os, subprocess, sys, bisect
def load(elf, prof):
    out = subprocess.run([os.path.join(os.environ.get('BIN', ''), 'llvm-nm'), '-n', elf], capture_output=True, text=True).stdout
    fs = [(int(p[0], 16), p[2]) for p in (l.split() for l in out.splitlines()) if len(p) == 3 and p[1] in 'tT' and not p[2].startswith('.L')]
    addrs = [a for a, _ in fs]; acc = {}
    for l in open(prof):
        va, n, c = l.split(); va = int(va, 16)
        i = bisect.bisect_right(addrs, va) - 1
        name = fs[i][1] if i >= 0 else '?'
        acc[name] = acc.get(name, 0) + int(n) * int(c)
    return acc
a = load(sys.argv[1], sys.argv[2])
if len(sys.argv) == 3:
    for k, v in sorted(a.items(), key=lambda x: -x[1])[:15]: print(f'{k:32s} {v}')
else:
    b = load(sys.argv[3], sys.argv[4])
    rows = sorted(set(a) | set(b), key=lambda k: -abs(b.get(k, 0) - a.get(k, 0)))
    print(f'| function | {sys.argv[1].split(".")[-2]} | {sys.argv[3].split(".")[-2]} | difference |'); print('|---|---|---|---|')
    for k in rows[:8]: print(f'| {k} | {a.get(k,0)} | {b.get(k,0)} | {b.get(k,0)-a.get(k,0):+d} |')
