"""Summary of a plugin run: acceptance table, defects by stage / kind / severity, the worst 200 m x 200 m squares.
usage: python -X utf8 -I uk_report.py <uk_out/tag> [top=12]"""
import json, sys, os, collections

d = sys.argv[1]
top = int(sys.argv[2]) if len(sys.argv) > 2 else 12
q = json.load(open(os.path.join(d, 'quality.json'), encoding='utf-8'))
print('HEADER:', q['header'][:1500])
defs = q['defects']
print('\n%d defects' % len(defs))
bysk = collections.Counter((x['stage'], x['kind'], x['sev']) for x in defs)
print('%-10s %-14s %-4s %7s' % ('stage', 'kind', 'sev', 'count'))
for (st, k, s), n in sorted(bysk.items(), key=lambda kv: (-kv[0][2], -kv[1])):
    print('%-10s %-14s %-4d %7d' % (st, k, s, n))
broken = [x for x in defs if x['sev'] >= 2 and not x['repaired']]
cell = collections.defaultdict(list)
for x in broken:
    cell[(int(x['x'] // 200), int(x['y'] // 200))].append(x)
print('\nworst squares (sev>=2, not repaired): %d entries in %d squares' % (len(broken), len(cell)))
for (cx, cy), lst in sorted(cell.items(), key=lambda kv: -len(kv[1]))[:top]:
    kinds = collections.Counter(x['kind'] for x in lst)
    ex = lst[0]
    print('  square (%5d, %5d) %3d  %s   e.g. %s' % (cx * 200, cy * 200, len(lst), dict(kinds), ex.get('reason', '')[:110]))
tp = os.path.join(d, 'quality.tests.json')
if os.path.exists(tp):
    t = json.load(open(tp, encoding='utf-8'))
    items = t if isinstance(t, list) else t.get('tests', t.get('results', []))
    print('\nacceptance:')
    for it in items:
        if isinstance(it, dict):
            st = it.get('status') or it.get('result') or ('PASS' if it.get('pass') else 'FAIL')
            print('  %-6s %-5s %s' % (it.get('id', ''), st, str(it.get('detail', it.get('what', '')))[:140]))
