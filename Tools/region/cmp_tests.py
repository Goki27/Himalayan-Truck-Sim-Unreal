"""cmp_tests.py <tag> <tag> ... : the acceptance tests of several generate runs side by side (reads uk_out/<tag>/quality.tests.json, falls back to the log)"""
import json, re, sys, os
S = 'D:/HimalayanTruckSim_UE/scratch/uk_out/'
tags = sys.argv[1:]
rows = {}
order = []
for t in tags:
    p = S + t + '/log.txt'
    for ln in open(p, encoding='utf-8', errors='replace'):
        m = re.search(r'LogHtsWorldGen: (PASS|FAIL)  ([A-Z]\d\d)  (\w+)\s+(.*?)\s{2,}([\d.]+) (\S.*?)\(limit ([\d.]+)\)', ln)
        if not m: continue
        st, tid, grp, what, val, unit, lim = m.groups()
        if tid not in rows:
            rows[tid] = {'what': what[:60], 'lim': lim}
            order.append(tid)
        rows[tid][t] = (st, val)
print('%-4s %-62s %7s ' % ('id', 'test', 'limit') + ' '.join('%12s' % t for t in tags))
for tid in sorted(order):
    r = rows[tid]
    cells = []
    for t in tags:
        v = r.get(t)
        cells.append('%12s' % ('-' if not v else ('%s%s' % ('' if v[0] == 'PASS' else '!', v[1]))))
    flag = ''
    vals = [r.get(t, ('', ''))[1] for t in tags]
    if len(set(vals)) > 1: flag = '  <'
    print('%-4s %-62s %7s ' % (tid, r['what'], r['lim']) + ' '.join(cells) + flag)
