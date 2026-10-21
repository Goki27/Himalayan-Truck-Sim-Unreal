"""win_eval.py [cx cy r] : numbers of a finalize window run (kumaon_roads_pre_win.json): roads and length per class within r of the centre, components of the main roads (class <= 2) and of all roads
(arms + ends within 3.5 m), and the biggest component's share."""
import json, math, sys, collections
cx, cy, r0 = (float(v) for v in sys.argv[1:4]) if len(sys.argv) >= 4 else (1160.0, 4300.0, 200.0)
d = json.load(open('D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Generated/uttarakhand/kumaon_roads_pre_win.json'))
roads = d['roads']
CLS = ['NH', 'SH', 'MDR', 'ODR', 'VIL', 'TRK']
def L(p): return sum(math.hypot(p[i + 1][0] - p[i][0], p[i + 1][1] - p[i][1]) for i in range(len(p) - 1))
cnt = collections.Counter(); ln = collections.Counter()
for r in roads:
    p = r['pts']
    mid = p[len(p) // 2]
    if math.hypot(mid[0] - cx, mid[1] - cy) <= r0:
        cnt[r['cls']] += 1; ln[r['cls']] += L(p)
print('within %.0f m of (%.0f,%.0f): %s' % (r0, cx, cy, ', '.join('%s %d roads %.0f m' % (CLS[c], cnt[c], ln[c]) for c in sorted(cnt))))
def comps(maxcls):
    rs = [r for r in roads if r['cls'] <= maxcls and len(r['pts']) >= 2]
    byuid = {r['uid']: i for i, r in enumerate(rs)}
    par = list(range(len(rs)))
    def find(a):
        while par[a] != a:
            par[a] = par[par[a]]; a = par[a]
        return a
    def union(a, b):
        a, b = find(a), find(b)
        if a != b: par[a] = b
    for j in d['junctions']:
        prev = None
        for a in j['arms']:
            i = byuid.get(a[0])
            if i is None: continue
            if prev is not None: union(prev, i)
            prev = i
    G = 4.0
    grid = collections.defaultdict(list)
    for i, r in enumerate(rs):
        for e in (r['pts'][0], r['pts'][-1]): grid[(int(e[0] // G), int(e[1] // G))].append((i, e))
    for (gx, gy), lst in list(grid.items()):
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for (i, e) in lst:
                    for (k, f) in grid.get((gx + dx, gy + dy), ()):
                        if i != k and math.hypot(e[0] - f[0], e[1] - f[1]) <= 3.5: union(i, k)
    length = collections.Counter()
    for i, r in enumerate(rs): length[find(i)] += L(r['pts'])
    tot = sum(length.values())
    big = length.most_common(1)[0][1] if length else 0
    return len(rs), len(length), tot, big
for mc in (2, 4):
    n, c, tot, big = comps(mc)
    print('classes <= %d: %d roads, %.2f km, %d components, biggest %.2f km (%.0f %%)' % (mc, n, tot / 1000, c, big / 1000, 100 * big / max(tot, 1)))
