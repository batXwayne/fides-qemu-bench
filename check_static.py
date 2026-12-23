#!/usr/bin/env python3
"""check_static.py RESULTDIR SUITE BENCH...: static checks of global tagging for each program built in 'glob'.

Per translation unit:  eligible globals (front-end IR, the pass's input)  ==  globals the pass tagged (its log).
Per linked ELF:        every record names a slot __fides_slot_<X>; if X has a symbol, record base/size == symbol
                       value/size; every base lies in a data section; slots are distinct.
"""
import os, re, struct, subprocess, sys

ENV = os.path.expanduser('~/fides-test/bench/env.sh')

def sh(cmd):
    return subprocess.run(['/bin/sh', '-c', f'. {ENV}; {cmd}'], capture_output=True, text=True)

def eligible(ir):
    """Defined aggregate globals the pass should tag (its filter: not llvm./__fides, no section, aggregate)."""
    out = set()
    for line in ir.splitlines():
        m = re.match(r'^@("[^"]+"|[-\w.$]+) = (.*)$', line)
        if not m: continue
        name, rest = m.group(1).strip('"'), m.group(2)
        if name.startswith('llvm.') or name.startswith('__fides'): continue
        if re.search(r'\b(external|extern_weak)\b', rest.split(' global ')[0].split(' constant ')[0]): continue
        if ' section "' in rest: continue
        km = re.search(r'\b(global|constant) (.*)$', rest)
        if not km or ' alias ' in rest: continue
        ty = km.group(2)
        if ty.startswith('[') or ty.startswith('{') or ty.startswith('<{'): agg = True
        elif ty.startswith('%'): agg = not re.match(r'%[-\w.$"]+\*', ty)
        else: agg = False
        if agg: out.add(name)
    return out

def tagged_from_log(log):
    per, cur = {}, None
    for line in open(log, errors='replace'):
        if line.startswith('## '): cur = line[3:].strip(); per[cur] = set()
        m = re.match(r'FIDES global: (\S+) size=(\d+)', line)
        if m and cur: per[cur].add(m.group(1))
    return per

def elf(path):
    d = open(path, 'rb').read()
    shoff, = struct.unpack_from('<Q', d, 0x28); shentsize, shnum, shstrndx = struct.unpack_from('<HHH', d, 0x3a)
    secs = []
    for i in range(shnum):
        nm, ty, fl, ad, of, sz, ln, inf, al, es = struct.unpack_from('<IIQQQQIIQQ', d, shoff + i * shentsize)
        secs.append(dict(nm=nm, ty=ty, fl=fl, ad=ad, of=of, sz=sz, ln=ln))
    so = secs[shstrndx]['of']
    for s in secs: s['name'] = d[so + s['nm']:d.index(b'\0', so + s['nm'])].decode()
    syms = {}; allsyms = []
    for s in secs:
        if s['ty'] != 2: continue
        st = secs[s['ln']]['of']
        for k in range(s['sz'] // 24):
            nm, info, oth, shn, val, size = struct.unpack_from('<IBBHQQ', d, s['of'] + k * 24)
            n = d[st + nm:d.index(b'\0', st + nm)].decode()
            if n: syms.setdefault(n, (val, size)); allsyms.append((n, val, size))
    return d, secs, syms, allsyms

def check_elf(path):
    d, secs, syms, allsyms = elf(path)
    by_addr = {}
    for n, v, z in allsyms:
        if n.startswith('__fides_slot_') or v not in by_addr: by_addr[v] = n
    rec = next((s for s in secs if s['name'] in ('fides_globals', '.fides_globals')), None)
    res = dict(records=0, slot_named=0, base_sym=0, size_ok=0, in_data=0, slots_unique=1, problems=[])
    if not rec: return res
    data = [s for s in secs if s['name'] in ('.rodata', '.data', '.bss', '.sdata', '.sbss', '.srodata')]
    seen = set()
    for k in range(rec['sz'] // 24):
        slot, base, size = struct.unpack_from('<QQQ', d, rec['of'] + 24 * k)
        res['records'] += 1
        sname = by_addr.get(slot, '')
        if slot in seen: res['slots_unique'] = 0
        seen.add(slot)
        if sname.startswith('__fides_slot_'):
            res['slot_named'] += 1
            obj = sname[len('__fides_slot_'):]
            cands = [(v, z) for n, v, z in allsyms if n == obj]   # local names can repeat across TUs
            if cands:
                res['base_sym'] += 1
                if (base, size) in cands: res['size_ok'] += 1
                else: res['problems'].append(f'{obj}: record ({base:#x},{size}) symbols {cands}')
        else: res['problems'].append(f'record {k}: slot {slot:#x} has no __fides_slot_ symbol')
        if any(s['ad'] <= base and base + size <= s['ad'] + s['sz'] for s in data): res['in_data'] += 1
        else: res['problems'].append(f'record {k}: base {base:#x} size {size} outside data sections')
    return res

def main():
    R, suite, benches = sys.argv[1], sys.argv[2], sys.argv[3:]
    print('| benchmark | TUs | eligible | tagged by pass | missing | extra | ELF records | slot symbol | base symbol | size == symbol | in data section | slots unique |')
    print('|---|---|---|---|---|---|---|---|---|---|---|---|')
    T = [0] * 10
    for b in benches:
        per = tagged_from_log(f'{R}/build/{b}.glob.passlog')
        E = P = miss = extra = 0
        flags = open(f'{R}/build/{b}.glob.cflags').read().strip() if os.path.exists(f'{R}/build/{b}.glob.cflags') else ''
        for src, tagged in per.items():
            ir = sh(f'$BIN/clang-11 $CF {flags} -Xclang -disable-llvm-passes -S -emit-llvm {src} -o -').stdout
            el = eligible(ir)
            E += len(el); P += len(tagged); miss += len(el - tagged); extra += len(tagged - el)
            for n in sorted(el - tagged): print(f'<!-- {b}: {os.path.basename(src)}: eligible but not tagged: {n} -->')
            for n in sorted(tagged - el): print(f'<!-- {b}: {os.path.basename(src)}: tagged but not eligible: {n} -->')
        e = check_elf(f'{R}/build/{b}.glob.elf')
        for p in e['problems']: print(f'<!-- {b}: {p} -->')
        v = [len(per), E, P, miss, extra, e['records'], e['slot_named'], e['base_sym'], e['size_ok'], e['in_data']]
        T = [t + x for t, x in zip(T, v)]
        print(f'| {b} | ' + ' | '.join(map(str, v)) + f" | {'yes' if e['slots_unique'] else 'NO'} |")
    print('| **total** | ' + ' | '.join(map(str, T)) + ' | |')

main()
