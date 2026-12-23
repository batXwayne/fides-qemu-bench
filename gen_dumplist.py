#!/usr/bin/env python3
"""gen_dumplist.py ELF OUT.S LIBDIR: list every data object the benchmark defines (not platform/libc), for the state dump."""
import os, subprocess, sys, glob, hashlib
NM = os.path.join(os.environ.get('BIN', ''), 'llvm-nm')
elf, out, lib = sys.argv[1:4]
libsyms = set()
for f in glob.glob(lib + '/*.o') + [lib + '/libnolibc.a']:
    for l in subprocess.run([NM, f], capture_output=True, text=True).stdout.splitlines():
        p = l.split()
        if len(p) >= 2: libsyms.add(p[-1])
rows = []
for l in subprocess.run([NM, '-S', elf], capture_output=True, text=True).stdout.splitlines():
    p = l.split()
    if len(p) != 4 or p[2] not in 'dDbBrR': continue
    addr, size, name = int(p[0], 16), int(p[1], 16), p[3]
    if size == 0 or name in libsyms or name.startswith('__fides') or name.startswith('.'): continue
    rows.append((addr, size, name))
with open(out, 'w') as o:
    o.write('  .section .dumplist,"a"\n')
    for a, s, n in rows:
        h = int(hashlib.sha1(n.encode()).hexdigest()[:15], 16)
        o.write(f'  .quad {a:#x}, {s}, {h:#x}   # {n}\n')
with open(out + '.names', 'w') as o:
    for a, s, n in rows: o.write(f'{int(hashlib.sha1(n.encode()).hexdigest()[:15], 16):x} {n} {s}\n')
