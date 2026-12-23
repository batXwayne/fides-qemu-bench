#!/usr/bin/env python3
"""make_report.py OUT.md: fill report_template.md with the generated tables in results/."""
import os, re, sys
B = os.path.dirname(os.path.abspath(__file__)); R = B + '/results'
def table(name):
    lines = [l.rstrip('\n') for l in open(f'{R}/{name}.md') if not l.startswith('<!--')]
    return [l for l in lines]
def totals_only(lines):
    out = []
    for l in lines:
        if l.startswith('## '): out.append('') ; out.append('**' + l[3:] + '**'); out.append('')
        elif l.startswith('| benchmark') or l.startswith('|---') or l.startswith('| **total**'): out.append(l)
    return out
def strip_headings(lines):
    return ['' if l.startswith('## ') else l for l in lines]
def elide_top(lines):
    out = []
    for l in lines:
        c = [x.strip() for x in l.split('|')]
        if l.startswith('| benchmark') or l.startswith('|---') or l.startswith('| **total**'): out.append(l); continue
        if len(c) > 5 and '→' in c[4]:
            a, b = (int(x) for x in c[4].split('→'))
            if a > b: out.append(l)
    return out
sub = {}
for s in ('embench', 'tacle'):
    for t in ('static', 'tag', 'state', 'inject', 'elide'):
        if os.path.exists(f'{R}/{s}.{t}.md'):
            L = table(f'{s}.{t}')
            sub[f'{s}.{t}'] = '\n'.join(strip_headings(L) if t == 'tag' else L).strip()
            sub[f'{s}.{t}.total'] = '\n'.join(totals_only(L)).strip()
            sub[f'{s}.{t}.top'] = '\n'.join(elide_top(L)).strip()
txt = open(B + '/report_template.md').read()
for k, v in sub.items(): txt = txt.replace('{{' + k + '}}', v)
for s, key in (('embench', 'STATE_EMBENCH'), ('tacle', 'STATE_TACLE')):
    p = f'{R}/{s}.state.md'
    if os.path.exists(p):
        rows = [l for l in open(p) if l.startswith('| ') and not l.startswith('| benchmark') and not l.startswith('| **total**')]
        ok = sum(1 for l in rows if l.count('| yes |') + l.count('| yes ') >= 3)
        tot = [l for l in open(p) if l.startswith('| **total**')][0].split('|')
        txt = txt.replace(key, f'{ok} of {len(rows)} programs, all 3 configurations ({tot[2].strip()} globals, {tot[3].strip()} bytes)')
left = re.findall(r'\{\{[^}]+\}\}|STATE_[A-Z]+', txt)
open(sys.argv[1], 'w').write(txt)
print('written', sys.argv[1], 'unfilled:', left)
