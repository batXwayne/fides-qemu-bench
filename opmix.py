#!/usr/bin/env python3
"""opmix.py FUNC ELF PROF [ELF PROF]: executed-instruction mix of one function, from the per-block profile."""
import os, subprocess, re, sys
def mix(func, elf, prof):
    nm = subprocess.run([os.path.join(os.environ.get('BIN', ''), 'llvm-nm'), '-S', elf], capture_output=True, text=True).stdout
    lo = hi = 0
    for l in nm.splitlines():
        p = l.split()
        if len(p) == 4 and p[3] == func: lo = int(p[0], 16); hi = lo + int(p[1], 16)
    d = subprocess.run([os.path.join(os.environ.get('BIN', ''), 'llvm-objdump'), '-d', '--no-show-raw-insn', f'--start-address={lo}', f'--stop-address={hi}', elf], capture_output=True, text=True).stdout
    op = {}
    for l in d.splitlines():
        m = re.match(r'^\s*([0-9a-f]+):\s+(\S+)', l)
        if m: op[int(m.group(1), 16)] = m.group(2)
    h = {}
    for l in open(prof):
        va, n, c = l.split(); va, n, c = int(va, 16), int(n), int(c)
        for k in range(n):
            a = va + 4 * k
            if a in op: h[op[a]] = h.get(op[a], 0) + c
    return h
f = sys.argv[1]; a = mix(f, sys.argv[2], sys.argv[3]); b = mix(f, sys.argv[4], sys.argv[5])
print(f'| instruction | full | elide | difference |'); print('|---|---|---|---|')
for k in sorted(set(a) | set(b), key=lambda k: -abs(b.get(k, 0) - a.get(k, 0)))[:10]:
    print(f'| {k} | {a.get(k,0)} | {b.get(k,0)} | {b.get(k,0)-a.get(k,0):+d} |')
print(f'| **total** | {sum(a.values())} | {sum(b.values())} | {sum(b.values())-sum(a.values()):+d} |')
