"""The acceptance tests of several generator runs side by side (markdown): one row per test that fails in at least one run, one column per run.
Usage: python -I Tools/region/tests_table.py <label=run folder> [<label=run folder> ...] [--all]      e.g.  himachal=scratch/uk_out/him7 uttarakhand=scratch/uk_out/ukb_join
A run folder holds quality.tests.json (written by every `-Task=Generate ... -QualityOut=` run). FAIL values are in bold; --all also lists the tests that pass everywhere."""
import json, os, sys

args = [a for a in sys.argv[1:] if not a.startswith('--')]
runs = []
for a in args:
    label, _, folder = a.partition('=')
    q = json.load(open(os.path.join(folder, 'quality.tests.json'), encoding='utf-8'))
    runs.append((label, {t['id']: t for t in q['tests']}, q))
ids = []
for _, tests, _ in runs:
    for i in tests:
        if i not in ids: ids.append(i)
first = runs[0][1]
print('| id | test | ' + ' | '.join(l for l, _, _ in runs) + ' |')
print('|---|---|' + '---|' * len(runs))
for i in ids:
    if '--all' not in sys.argv and all(t.get(i, {}).get('pass', True) for _, t, _ in runs): continue
    name = next((t[i]['name'] for _, t, _ in runs if i in t), '')
    cells = []
    for _, t, _ in runs:
        x = t.get(i)
        if x is None: cells.append('-'); continue
        v = ('%.2f' % x['value']).rstrip('0').rstrip('.') if x['value'] != int(x['value']) else '%d' % x['value']
        cells.append(v + ' ' + x.get('unit', '') if x['pass'] else '**%s %s**' % (v, x.get('unit', '')))
    print('| %s | %s | %s |' % (i, name[:110], ' | '.join(cells)))
print()
print('; '.join('%s: %d tests, %d failed, %d critical' % (l, len(t), q['failed'], q['critical_failed']) for l, t, q in runs))
