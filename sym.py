#!/usr/bin/env python3
"""sym.py ELF ADDR...: name the symbol containing each address (function or object)."""
import os, subprocess, sys
out = subprocess.run([os.path.join(os.environ.get('BIN', ''), 'llvm-nm'), '-S', '-n', sys.argv[1]], capture_output=True, text=True).stdout
syms = []
for l in out.splitlines():
    p = l.split()
    if len(p) == 4 and not p[3].startswith('.L'): syms.append((int(p[0], 16), int(p[1], 16), p[3]))
    elif len(p) == 3 and not p[2].startswith('.L'): syms.append((int(p[0], 16), 0, p[2]))
for a in sys.argv[2:]:
    x = int(a, 16); best = None
    for v, s, n in syms:
        if v <= x and (best is None or v >= best[0]): best = (v, s, n)
    print(f'{a} -> {best[2]}+{x - best[0]:#x} (size {best[1]})' if best else f'{a} -> ?')
