#!/usr/bin/env python3
"""summarize.py RESULTDIR: per-benchmark tables for the report."""
import csv, sys
rows = list(csv.DictReader(open(sys.argv[1] + '/results.tsv'), delimiter='\t'))
R = {(r['bench'], r['config']): r for r in rows}
benches = sorted({r['bench'] for r in rows})
g = lambda b, c, k: int(R[(b, c)].get(k) or 0) if (b, c) in R else 0
def tbl(title, cols, fn):
    print(f'\n## {title}\n')
    print('| ' + ' | '.join(['benchmark'] + cols) + ' |'); print('|' + '---|' * (len(cols) + 1))
    tot = [0] * len(cols)
    for b in benches:
        v = fn(b); tot = [t + (x if isinstance(x, int) else (1 if x == 'pass' else 0)) for t, x in zip(tot, v)]
        print('| ' + ' | '.join([b] + [str(x) for x in v]) + ' |')
    n = len(benches)
    print('| **total** | ' + ' | '.join((f'{t}/{n} pass' if isinstance(fn(benches[0])[i], str) else str(t)) for i, t in enumerate(tot)) + ' |')
ok = lambda b, c: 'pass' if R.get((b, c), {}).get('complete') == '1' and g(b, c, 'main_rc') == 0 and g(b, c, 'fatal') == 0 else 'FAIL'
mode = sys.argv[2] if len(sys.argv) > 2 else 'all'
if mode in ('all', 'tag'):
    cfgs = [c for c in ('base', 'glob', 'full', 'elide') if any((b, c) in R for b in benches)]
    tbl('verification result per configuration', cfgs, lambda b: [ok(b, c) for c in cfgs])
    tbl('global tagging (glob): boot and run time', ['records', 'bad', 'bytes', 'relocs', 'bad', 'globals used tagged', 'tagged loads', 'tagged stores', 'shadow viol.'],
        lambda b: [g(b,'glob','records'), g(b,'glob','records_bad'), g(b,'glob','record_bytes'), g(b,'glob','relocs'), g(b,'glob','relocs_bad'),
                   g(b,'glob','globals_accessed_tagged'), g(b,'glob','ld_tagged'), g(b,'glob','st_tagged'),
                   g(b,'glob','shadow_bad_bounds') + g(b,'glob','shadow_bad_cookie')])
    tbl('full FIDES (full): checks executed', ['fidesval tagged ok', 'untagged', 'violations', 'tagged ld+st', 'shadow viol.', 'hash'],
        lambda b: [g(b,'full','val_ok'), g(b,'full','val_untagged'), g(b,'full','val_bad_bounds') + g(b,'full','val_bad_cookie'),
                   g(b,'full','ld_tagged') + g(b,'full','st_tagged'), g(b,'full','shadow_bad_bounds') + g(b,'full','shadow_bad_cookie'), g(b,'full','hash')])
